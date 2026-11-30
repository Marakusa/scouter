#pragma once

#include <QAbstractItemView>
#include <QApplication>
#include <QColumnView>
#include <QDrag>
#include <QDragMoveEvent>
#include <QListView>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <QTreeView>

#include <type_traits>

#include <KCategorizedView>

#include "fileitemdelegate.h"
#include <KFileItem>

class QDropEvent;

// What a view needs from its owning ViewContainer for drag and drop.
class ViewHost
{
public:
    virtual ~ViewHost() = default;
    virtual QUrl currentDirUrl() const = 0;
    virtual KFileItem itemForIndex(const QModelIndex &index) const = 0;
    virtual void springLoad(const QUrl &url) = 0;
    virtual void dropUrls(QDropEvent *event, const QUrl &dest) = 0;
    virtual QPixmap dragPixmap(const QModelIndexList &indexes, QAbstractItemView *view) const = 0;
    // A slow second click on the name of the selected item: rename it.
    virtual void renameRequested(QAbstractItemView *) { }
};

namespace DndUtil
{
bool isSameDirDrop(const QMimeData *mime, const QUrl &dest);
}

// Drag and drop + "content scrolls under the toolbar" for any item view.
// The top inset is implemented by extending the vertical scroll range into negative
// offsets, so at the top the first row sits below the glass toolbar while the viewport
// still extends beneath it.
template<class Base>
class DndView : public Base
{
public:
    template<typename... Args>
    explicit DndView(ViewHost *host, Args &&...args)
        : Base(std::forward<Args>(args)...)
        , m_host(host)
    {
        enableDragAndDrop();
        this->setSelectionMode(QAbstractItemView::ExtendedSelection);
        this->setEditTriggers(QAbstractItemView::NoEditTriggers);
        this->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        this->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        this->setMouseTracking(true);
        this->viewport()->setAttribute(Qt::WA_Hover);
        this->setFrameShape(QFrame::NoFrame);
        this->setObjectName(QStringLiteral("ScouterView"));
        m_spring.setSingleShot(true);
        m_spring.setInterval(750);
        QObject::connect(&m_spring, &QTimer::timeout, this, [this]() {
            if (!m_springUrl.isEmpty()) {
                m_host->springLoad(m_springUrl);
            }
        });
        // Slow double click: a second click on the name of the (only) selected item that
        // isn't followed by another click within the double-click interval renames it.
        m_renameTimer.setSingleShot(true);
        QObject::connect(&m_renameTimer, &QTimer::timeout, this, [this]() {
            const QModelIndex idx = m_renameCandidate;
            m_renameCandidate = QPersistentModelIndex();
            if (idx.isValid() && this->isVisible() && this->selectionModel() && isOnlySelection(idx)) {
                m_host->renameRequested(this);
            }
        });
    }

    // QListView::setMovement()/setViewMode() switch drag and drop off again (Static
    // movement means "not movable" to Qt), and QColumnView columns copy the column
    // view's settings: call this after configuring the view.
    void enableDragAndDrop()
    {
        this->setDragEnabled(true);
        this->setAcceptDrops(true);
        this->viewport()->setAcceptDrops(true);
        this->setDropIndicatorShown(false);
        this->setDragDropMode(QAbstractItemView::DragDrop);
        this->setDefaultDropAction(Qt::CopyAction);
    }

    // QListView's ListMode layout can't handle negative offsets; such views reserve the
    // inset as a plain viewport margin instead of scrolling under the toolbar.
    void setInsetAsMargin(bool on) { m_insetAsMargin = on; }

    void setTopInset(int inset)
    {
        if (m_insetAsMargin) {
            m_inset = 0;
            m_marginInset = inset;
            this->setViewportMargins(0, inset, 0, 0);
            this->updateGeometries();
            return;
        }
        if (m_inset == inset) {
            return;
        }
        const bool atTop = this->verticalScrollBar()->value() <= this->verticalScrollBar()->minimum();
        m_inset = inset;
        this->updateGeometries();
        if (atTop) {
            scrollToTopInset();
        }
    }
    int topInset() const { return m_inset; }

    void scrollToTopInset()
    {
        this->verticalScrollBar()->setValue(-m_inset);
    }

    QModelIndex dropTargetIndex() const { return m_dropIndex; }

protected:
    int contentHeight() const
    {
        QScrollBar *sb = this->verticalScrollBar();
        if (sb->maximum() > 0) {
            return sb->maximum() + this->viewport()->height();
        }
        // Content fits: measure the last item.
        QAbstractItemModel *m = this->model();
        if (!m) {
            return 0;
        }
        const QModelIndex root = this->rootIndex();
        const int rows = m->rowCount(root);
        if (rows == 0) {
            return 0;
        }
        int bottom = 0;
        if constexpr (std::is_base_of_v<QTreeView, Base>) {
            bottom = this->viewportSizeHint().height();
        } else {
            for (int r = std::max(0, rows - 12); r < rows; ++r) {
                const QRect vr = this->visualRect(m->index(r, 0, root));
                bottom = std::max(bottom, vr.bottom() + 1 + this->verticalOffset());
            }
        }
        return bottom + 8;
    }

    void updateGeometries() override
    {
        QScrollBar *sb = this->verticalScrollBar();
        const int oldValue = sb->value();
        const bool atTop = oldValue <= sb->minimum();
        Base::updateGeometries();
        if (m_inset <= 0) {
            return;
        }
        const int c = contentHeight();
        const int max = std::max(-m_inset, c - this->viewport()->height());
        sb->setRange(-m_inset, max);
        sb->setValue(atTop ? -m_inset : std::clamp(oldValue, -m_inset, max));
    }

    void scrollTo(const QModelIndex &index, QAbstractItemView::ScrollHint hint = QAbstractItemView::EnsureVisible) override
    {
        // List views (incl. Columns view columns) share one selection model; the current
        // index may live under a different parent than this view's root, which QListView
        // can't handle.
        if constexpr (!std::is_base_of_v<QTreeView, Base>) {
            if (index.isValid() && index.parent() != this->rootIndex()) {
                return;
            }
        }
        Base::scrollTo(index, hint);
        if (m_inset > 0 && index.isValid()) {
            const QRect r = this->visualRect(index);
            if (r.top() < m_inset && r.bottom() >= 0 - r.height()) {
                QScrollBar *sb = this->verticalScrollBar();
                sb->setValue(sb->value() - (m_inset - r.top()) - 4);
            }
        }
    }

    // Drag initiation is handled here rather than by QAbstractItemView: KCategorizedView
    // never gets past Qt's DraggingState, so pressing on a file and moving would turn
    // into a rubber band. Press on a (selected) item + move = drag; press on empty
    // space = rubber band.
    void mousePressEvent(QMouseEvent *e) override
    {
        m_dragCandidate = QPersistentModelIndex();
        m_dragDone = false;
        cancelRename();
        {
            // Decided before Qt changes the selection: was this name already selected?
            const QModelIndex idx = this->indexAt(e->position().toPoint());
            if (e->button() == Qt::LeftButton && e->modifiers() == Qt::NoModifier && idx.isValid() && idx.column() == 0
                && this->selectionModel() && isOnlySelection(idx)) {
                auto *d = qobject_cast<FileItemDelegate *>(this->itemDelegateForIndex(idx));
                if (d && d->isOnName(this->visualRect(idx), e->position().toPoint())) {
                    m_renameCandidate = idx;
                }
            }
        }
        Base::mousePressEvent(e);
        if (e->button() == Qt::LeftButton && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
            const QModelIndex idx = this->indexAt(e->position().toPoint());
            if (idx.isValid() && this->selectionModel() && this->selectionModel()->isSelected(idx)
                && (this->model()->flags(idx) & Qt::ItemIsDragEnabled)) {
                m_dragCandidate = idx;
                m_pressPos = e->position().toPoint();
            }
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_dragCandidate.isValid() && (e->buttons() & Qt::LeftButton)) {
            if ((e->position().toPoint() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
                cancelRename();
                m_dragCandidate = QPersistentModelIndex();
                m_dragDone = true;
                startDrag(this->model()->supportedDragActions());
                this->setState(QAbstractItemView::NoState);
            }
            return;
        }
        if (m_dragDone && (e->buttons() & Qt::LeftButton)) {
            return; // this press already produced its drag
        }
        Base::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        const bool dragged = m_dragDone;
        m_dragCandidate = QPersistentModelIndex();
        m_dragDone = false;
        Base::mouseReleaseEvent(e);
        if (m_afterDoubleClick) {
            m_afterDoubleClick = false; // the release that ends a double click
            cancelRename();
        } else if (m_renameCandidate.isValid() && !dragged && this->indexAt(e->position().toPoint()) == m_renameCandidate) {
            m_renameTimer.start(QApplication::doubleClickInterval() + 50);
        } else {
            cancelRename();
        }
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        cancelRename();
        m_afterDoubleClick = true;
        Base::mouseDoubleClickEvent(e);
    }

    void keyPressEvent(QKeyEvent *e) override
    {
        cancelRename();
        Base::keyPressEvent(e);
    }

    void wheelEvent(QWheelEvent *e) override
    {
        cancelRename();
        Base::wheelEvent(e);
    }

    void cancelRename()
    {
        m_renameTimer.stop();
        m_renameCandidate = QPersistentModelIndex();
    }

    bool isOnlySelection(const QModelIndex &idx) const
    {
        const QModelIndexList sel = this->selectionModel()->selectedIndexes();
        for (const QModelIndex &i : sel) {
            if (i.row() != idx.row() || i.parent() != idx.parent()) {
                return false;
            }
        }
        return !sel.isEmpty();
    }

    void startDrag(Qt::DropActions) override
    {
        const QModelIndexList indexes = this->selectionModel()->selectedIndexes();
        QModelIndexList firstCol;
        for (const QModelIndex &i : indexes) {
            if (i.column() == 0) {
                firstCol.append(i);
            }
        }
        if (firstCol.isEmpty()) {
            return;
        }
        QMimeData *mime = this->model()->mimeData(firstCol);
        if (!mime) {
            return;
        }
        auto *drag = new QDrag(this);
        drag->setMimeData(mime);
        const QPixmap pm = m_host->dragPixmap(firstCol, this);
        if (!pm.isNull()) {
            drag->setPixmap(pm);
            drag->setHotSpot(QPoint(int(pm.deviceIndependentSize().width() / 2), int(pm.deviceIndependentSize().height() / 2)));
        }
        drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::CopyAction);
    }

    QUrl dirUrlAt(const QPoint &pos, QModelIndex *hit)
    {
        const QModelIndex idx = this->indexAt(pos);
        *hit = QModelIndex();
        if (idx.isValid()) {
            const KFileItem item = m_host->itemForIndex(idx);
            if (!item.isNull() && (item.isDir() || item.isDesktopFile() || (item.isLocalFile() && item.isExecutable() && !item.isDir()))) {
                *hit = idx.siblingAtColumn(0);
                return item.url();
            }
        }
        return m_host->currentDirUrl();
    }

    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (e->mimeData()->hasUrls()) {
            e->acceptProposedAction();
        } else {
            e->ignore();
        }
    }

    void dragMoveEvent(QDragMoveEvent *e) override
    {
        if (!e->mimeData()->hasUrls()) {
            e->ignore();
            return;
        }
        QModelIndex hit;
        const QUrl dest = dirUrlAt(e->position().toPoint(), &hit);
        if (hit != m_dropIndex) {
            const QModelIndex old = m_dropIndex;
            m_dropIndex = hit;
            if (old.isValid()) this->update(old);
            if (hit.isValid()) this->update(hit);
            m_spring.stop();
            m_springUrl.clear();
            const KFileItem it = hit.isValid() ? m_host->itemForIndex(hit) : KFileItem();
            if (!it.isNull() && it.isDir()) {
                m_springUrl = dest;
                m_spring.start();
            }
        }
        if (!hit.isValid() && DndUtil::isSameDirDrop(e->mimeData(), dest)) {
            e->ignore();
            return;
        }
        e->acceptProposedAction();
        // Auto-scroll near edges.
        const int y = e->position().toPoint().y();
        QScrollBar *sb = this->verticalScrollBar();
        if (y < m_inset + 24) sb->setValue(sb->value() - 12);
        else if (y > this->viewport()->height() - 24) sb->setValue(sb->value() + 12);
    }

    void dragLeaveEvent(QDragLeaveEvent *e) override
    {
        clearDrop();
        Base::dragLeaveEvent(e);
    }

    void dropEvent(QDropEvent *e) override
    {
        QModelIndex hit;
        const QUrl dest = dirUrlAt(e->position().toPoint(), &hit);
        clearDrop();
        if (!hit.isValid() && DndUtil::isSameDirDrop(e->mimeData(), dest)) {
            e->ignore();
            return;
        }
        m_host->dropUrls(e, dest);
        e->acceptProposedAction();
    }

    void paintEvent(QPaintEvent *e) override
    {
        Base::paintEvent(e);
        if (m_dropIndex.isValid()) {
            QPainter p(this->viewport());
            p.setRenderHint(QPainter::Antialiasing);
            QColor c = this->palette().color(QPalette::Highlight);
            p.setPen(QPen(c, 2));
            c.setAlpha(40);
            p.setBrush(c);
            p.drawRoundedRect(QRectF(this->visualRect(m_dropIndex)).adjusted(2, 2, -2, -2), 8, 8);
        }
    }

    void clearDrop()
    {
        m_spring.stop();
        m_springUrl.clear();
        if (m_dropIndex.isValid()) {
            const QModelIndex old = m_dropIndex;
            m_dropIndex = QModelIndex();
            this->update(old);
        }
    }

    ViewHost *m_host;
    int m_inset = 0;
    bool m_insetAsMargin = false;
    int m_marginInset = 0;
    QPersistentModelIndex m_dropIndex;
    QPersistentModelIndex m_dragCandidate;
    QPoint m_pressPos;
    bool m_dragDone = false;
    QTimer m_spring;
    QUrl m_springUrl;
    QPersistentModelIndex m_renameCandidate;
    QTimer m_renameTimer;
    bool m_afterDoubleClick = false;
};

class IconView : public DndView<KCategorizedView>
{
    Q_OBJECT
public:
    explicit IconView(ViewHost *host, QWidget *parent = nullptr);
    void setCellSize(const QSize &size);

protected:
    void keyPressEvent(QKeyEvent *e) override;
};

class DetailsView : public DndView<QTreeView>
{
    Q_OBJECT
public:
    explicit DetailsView(ViewHost *host, QWidget *parent = nullptr);

protected:
    void updateGeometries() override;
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void keyPressEvent(QKeyEvent *e) override;
};

class ColumnListView : public DndView<QListView>
{
    Q_OBJECT
public:
    explicit ColumnListView(ViewHost *host, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *e) override;
};

class ColumnsView : public QColumnView
{
    Q_OBJECT
public:
    explicit ColumnsView(ViewHost *host, QWidget *parent = nullptr);
    void setTopInset(int inset);
    void setColumnDelegate(QAbstractItemDelegate *delegate) { m_delegate = delegate; }

protected:
    QAbstractItemView *createColumn(const QModelIndex &rootIndex) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    ViewHost *m_host;
    int m_inset = 0;
    bool m_insetAsMargin = false;
    int m_marginInset = 0;
    QAbstractItemDelegate *m_delegate = nullptr;
};

class StripView : public DndView<QListView>
{
    Q_OBJECT
public:
    explicit StripView(ViewHost *host, QWidget *parent = nullptr);
};
