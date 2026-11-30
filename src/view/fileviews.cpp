#include "fileviews.h"
#include "theme/theme.h"

#include <KCategoryDrawer>
#include <KCategorizedSortFilterProxyModel>
#include <KUrlMimeData>

#include <QHeaderView>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>

bool DndUtil::isSameDirDrop(const QMimeData *mime, const QUrl &dest)
{
    const QList<QUrl> urls = KUrlMimeData::urlsFromMimeData(mime);
    if (urls.isEmpty()) {
        return false;
    }
    const QUrl d = dest.adjusted(QUrl::StripTrailingSlash);
    for (const QUrl &u : urls) {
        if (u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) != d) {
            return false;
        }
    }
    return true;
}

namespace
{
// Finder-ish group header: bold title, hairline below.
class FinderCategoryDrawer : public KCategoryDrawer
{
public:
    using KCategoryDrawer::KCategoryDrawer;

    void drawCategory(const QModelIndex &index, int, const QStyleOption &option, QPainter *painter) const override
    {
        const Theme *t = Theme::self();
        painter->save();
        QFont f = painter->font();
        f.setBold(true);
        painter->setFont(f);
        painter->setPen(t->text());
        const QRect r = option.rect.adjusted(14, 0, -14, -6);
        const QString title = index.data(KCategorizedSortFilterProxyModel::CategoryDisplayRole).toString();
        painter->drawText(r, Qt::AlignLeft | Qt::AlignBottom, title);
        painter->setPen(t->separator());
        painter->drawLine(r.left(), option.rect.bottom() - 2, r.right(), option.rect.bottom() - 2);
        painter->restore();
    }

    int categoryHeight(const QModelIndex &, const QStyleOption &option) const override
    {
        return option.fontMetrics.height() + 22;
    }
    int leftMargin() const override { return 8; }
    int rightMargin() const override { return 8; }
};
}

// ---------------------------------------------------------------- IconView

IconView::IconView(ViewHost *host, QWidget *parent)
    : DndView<KCategorizedView>(host, parent)
{
    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setUniformItemSizes(true);
    setWordWrap(true);
    setSpacing(6);
    setLayoutMode(QListView::SinglePass);
    setCategoryDrawer(new FinderCategoryDrawer(this));
    setCategorySpacing(8);
    enableDragAndDrop();
}

void IconView::setCellSize(const QSize &size)
{
    setGridSize(size);
}

void IconView::keyPressEvent(QKeyEvent *e)
{
    DndView<KCategorizedView>::keyPressEvent(e);
}

// ---------------------------------------------------------------- DetailsView

DetailsView::DetailsView(ViewHost *host, QWidget *parent)
    : DndView<QTreeView>(host, parent)
{
    setRootIsDecorated(true);
    setUniformRowHeights(true);
    setAllColumnsShowFocus(true);
    setSortingEnabled(true);
    setItemsExpandable(true);
    setExpandsOnDoubleClick(false);
    setIndentation(16);
    setInsetAsMargin(true);
    header()->setObjectName(QStringLiteral("ScouterHeader"));
    header()->setStretchLastSection(false);
    header()->setSectionsMovable(true);
    header()->setHighlightSections(false);
    header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
}

void DetailsView::updateGeometries()
{
    // QTreeView reserves the header height as the top viewport margin; push both the
    // header and the rows down below the toolbar.
    DndView<QTreeView>::updateGeometries();
    const int hh = header()->isHidden() ? 0 : header()->sizeHint().height();
    const QMargins wanted(0, m_marginInset + hh, 0, 0);
    if (viewportMargins() != wanted) {
        setViewportMargins(wanted);
    }
    const QRect vg = viewport()->geometry();
    header()->setGeometry(vg.left(), vg.top() - hh, vg.width(), hh);
}

void DetailsView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Theme *t = Theme::self();
    const bool selected = selectionModel() && selectionModel()->isSelected(index);
    const QRect r(0, option.rect.y(), viewport()->width(), option.rect.height());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    if (selected) {
        painter->setBrush(hasFocus() ? t->selection() : t->selectionInactive());
        painter->drawRoundedRect(QRectF(r).adjusted(6, 0.5, -6, -0.5), 5, 5);
    } else {
        // Alternating stripes like Finder's list view (by visual row).
        const int visualRow = (option.rect.y() + verticalOffset()) / std::max(1, option.rect.height());
        if (visualRow % 2 == 1) {
            painter->setBrush(t->isDark() ? QColor(255, 255, 255, 8) : QColor(0, 0, 0, 9));
            painter->drawRoundedRect(QRectF(r).adjusted(6, 0, -6, 0), 5, 5);
        }
        if (option.state & QStyle::State_MouseOver) {
            painter->setBrush(t->hover());
            painter->drawRoundedRect(QRectF(r).adjusted(6, 0.5, -6, -0.5), 5, 5);
        }
    }
    painter->restore();
    QStyleOptionViewItem opt = option;
    opt.state &= ~QStyle::State_MouseOver;
    DndView<QTreeView>::drawRow(painter, opt, index);
}

void DetailsView::keyPressEvent(QKeyEvent *e)
{
    // Finder: Cmd/Ctrl+Right expands, Ctrl+Left collapses; Right/Left also work on folders.
    DndView<QTreeView>::keyPressEvent(e);
}

// ---------------------------------------------------------------- ColumnsView

ColumnListView::ColumnListView(ViewHost *host, QWidget *parent)
    : DndView<QListView>(host, parent)
{
    setInsetAsMargin(true);
    setUniformItemSizes(true);
    enableDragAndDrop();
}

void ColumnListView::paintEvent(QPaintEvent *e)
{
    DndView<QListView>::paintEvent(e);
    QPainter p(viewport());
    p.setPen(Theme::self()->separator());
    p.drawLine(viewport()->width() - 1, 0, viewport()->width() - 1, viewport()->height());
}

ColumnsView::ColumnsView(ViewHost *host, QWidget *parent)
    : QColumnView(parent)
    , m_host(host)
{
    setObjectName(QStringLiteral("ScouterView"));
    setFrameShape(QFrame::NoFrame);
    setResizeGripsVisible(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setDragEnabled(true);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
}

QAbstractItemView *ColumnsView::createColumn(const QModelIndex &rootIndex)
{
    auto *view = new ColumnListView(m_host, viewport());
    initializeColumn(view);
    view->enableDragAndDrop();
    view->setRootIndex(rootIndex);
    if (m_delegate) {
        view->setItemDelegate(m_delegate);
    }
    view->setTopInset(m_inset);
    view->setContextMenuPolicy(contextMenuPolicy());
    connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &pos) {
        Q_EMIT customContextMenuRequested(view->viewport()->mapTo(this, pos));
    });
    return view;
}

void ColumnsView::setTopInset(int inset)
{
    m_inset = inset;
    const auto columns = viewport()->findChildren<ColumnListView *>(Qt::FindDirectChildrenOnly);
    for (ColumnListView *c : columns) {
        c->setTopInset(inset);
    }
    if (QWidget *pw = previewWidget()) {
        pw->setContentsMargins(0, inset, 0, 0);
    }
}

void ColumnsView::keyPressEvent(QKeyEvent *e)
{
    QColumnView::keyPressEvent(e);
}

// ---------------------------------------------------------------- StripView

StripView::StripView(ViewHost *host, QWidget *parent)
    : DndView<QListView>(host, parent)
{
    setInsetAsMargin(true);
    setViewMode(QListView::ListMode);
    setFlow(QListView::LeftToRight);
    setWrapping(false);
    setUniformItemSizes(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSpacing(2);
    enableDragAndDrop();
}
