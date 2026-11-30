#include "view/fileitemdelegate.h"
#include "view/fileviews.h"
#include "view/sortfilterproxy.h"

#include <KDirLister>
#include <KDirModel>

#include <QMimeData>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

// Pressing on a file and moving the mouse must start a drag (to drop it elsewhere),
// not a rubber-band selection.
namespace
{
struct Host : ViewHost {
    QUrl dir;
    QAbstractItemModel *model = nullptr;
    QUrl currentDirUrl() const override { return dir; }
    KFileItem itemForIndex(const QModelIndex &index) const override
    {
        return index.data(KDirModel::FileItemRole).value<KFileItem>();
    }
    void springLoad(const QUrl &) override { }
    QList<QUrl> drops;
    void dropUrls(QDropEvent *e, const QUrl &dest) override
    {
        drops << dest;
        e->acceptProposedAction();
    }
    QPixmap dragPixmap(const QModelIndexList &, QAbstractItemView *) const override { return {}; }
};

template<class V>
struct Probe : V {
    using V::V;
    int drags = 0;
    bool rubberBand = false;
    QList<int> states;
    void startDrag(Qt::DropActions) override { ++drags; }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        V::mouseMoveEvent(e);
        if (drags == 0) {
            rubberBand |= this->state() == QAbstractItemView::DragSelectingState;
        }
        states << int(this->state());
    }
};
}

class DragStartTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_tmp;
    KDirModel *m_model = nullptr;
    SortFilterProxy *m_proxy = nullptr;
    Host m_host;

    template<class View>
    void checkDrag(View *view, QWidget *target, bool rubberBandOnEmpty)
    {
        view->resize(800, 600);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view));
        QTest::qWait(100);
        const QModelIndex idx = m_proxy->index(0, 0, view->rootIndex());
        QVERIFY(idx.isValid());
        const QPoint c = view->visualRect(idx).center();
        QVERIFY2(view->indexAt(c) == idx, "indexAt(center of item) misses the item");
        QTest::mousePress(target, Qt::LeftButton, {}, c);
        for (int i = 1; i <= 6; ++i) {
            QMouseEvent move(QEvent::MouseMove, QPointF(c + QPoint(i * 8, i * 4)), target->mapToGlobal(QPointF(c + QPoint(i * 8, i * 4))),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target, &move);
        }
        QTest::mouseRelease(target, Qt::LeftButton, {}, c + QPoint(48, 24));
        QCOMPARE(view->drags, 1);
        QVERIFY(!view->rubberBand);

        if (!rubberBandOnEmpty) {
            return;
        }
        // Pressing on empty space and moving still makes a rubber-band selection.
        const QPoint empty(target->width() - 20, target->height() - 20);
        QVERIFY(!view->indexAt(empty).isValid());
        view->drags = 0;
        QTest::mousePress(target, Qt::LeftButton, {}, empty);
        for (int i = 1; i <= 6; ++i) {
            const QPointF pt(empty - QPoint(i * 20, i * 20));
            QMouseEvent move(QEvent::MouseMove, pt, target->mapToGlobal(pt), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target, &move);
        }
        QTest::mouseRelease(target, Qt::LeftButton, {}, empty - QPoint(120, 120));
        QCOMPARE(view->drags, 0);
        QVERIFY(view->rubberBand);
    }

private Q_SLOTS:
    void initTestCase()
    {
        for (const char *n : {"a.txt", "b.txt", "c.txt"}) {
            QFile f(m_tmp.filePath(QString::fromLatin1(n)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        m_model = new KDirModel(this);
        m_proxy = new SortFilterProxy(this);
        m_proxy->setSourceModel(m_model);
        m_host.dir = QUrl::fromLocalFile(m_tmp.path());
        QSignalSpy done(m_model->dirLister(), &KCoreDirLister::completed);
        m_model->openUrl(m_host.dir);
        QVERIFY(done.wait(5000));
        QCOMPARE(m_proxy->rowCount(), 3);
    }

    void iconView()
    {
        Probe<IconView> view(&m_host);
        view.setModel(m_proxy);
        auto *delegate = new FileItemDelegate(&view, FileItemDelegate::Mode::Icons);
        view.setItemDelegate(delegate);
        view.setCellSize(delegate->cellSize());
        view.setTopInset(56);
        checkDrag(&view, view.viewport(), true);
    }

    void detailsView()
    {
        Probe<DetailsView> view(&m_host);
        view.setModel(m_proxy);
        view.setItemDelegate(new FileItemDelegate(&view, FileItemDelegate::Mode::List));
        view.setTopInset(56);
        // QTreeView selects rows by dragging over them, not with a rubber band.
        checkDrag(&view, view.viewport(), false);
    }

    // A drag from one window's view dropped on another window's view (a different
    // folder) must be accepted and handed to KIO for that folder; the same folder is
    // a no-op, but dropping onto a subfolder there still works.
    void viewsAcceptDrops()
    {
        IconView icons(&m_host);
        DetailsView details(&m_host);
        StripView strip(&m_host);
        ColumnsView columns(&m_host);
        columns.setModel(m_proxy);
        columns.resize(800, 400);
        columns.show();
        QVERIFY(QTest::qWaitForWindowExposed(&columns));
        const auto cols = columns.findChildren<ColumnListView *>();
        QVERIFY(!cols.isEmpty());
        for (QAbstractItemView *v : std::initializer_list<QAbstractItemView *>{&icons, &details, &strip, cols.first()}) {
            QVERIFY2(v->dragEnabled(), v->metaObject()->className());
            QVERIFY2(v->viewport()->acceptDrops(), v->metaObject()->className());
        }
    }

    void dropFromOtherWindow()
    {
        QTemporaryDir otherDir;
        QVERIFY(QDir(otherDir.path()).mkdir(QStringLiteral("sub")));
        KDirModel otherModel;
        SortFilterProxy otherProxy;
        otherProxy.setSourceModel(&otherModel);
        Host other;
        other.dir = QUrl::fromLocalFile(otherDir.path());
        QSignalSpy done(otherModel.dirLister(), &KCoreDirLister::completed);
        otherModel.openUrl(other.dir);
        QVERIFY(done.wait(5000));

        IconView target(&other);
        target.setModel(&otherProxy);
        auto *delegate = new FileItemDelegate(&target, FileItemDelegate::Mode::Icons);
        target.setItemDelegate(delegate);
        target.setCellSize(delegate->cellSize());
        target.resize(800, 600);
        target.show();
        QVERIFY(QTest::qWaitForWindowExposed(&target));

        std::unique_ptr<QMimeData> mime(m_proxy->mimeData({m_proxy->index(0, 0)}));
        QVERIFY(mime && mime->hasUrls());
        auto dragTo = [&](const QPoint &pt) {
            QDragEnterEvent enter(pt, Qt::CopyAction | Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target.viewport(), &enter);
            QDragMoveEvent move(pt, Qt::CopyAction | Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target.viewport(), &move);
            const bool accepted = move.isAccepted();
            QDropEvent drop(QPointF(pt), Qt::CopyAction | Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target.viewport(), &drop);
            return accepted;
        };

        // Empty space in another folder.
        QVERIFY(dragTo(QPoint(780, 580)));
        QCOMPARE(other.drops.size(), 1);
        QCOMPARE(other.drops.last(), other.dir);

        // Onto the subfolder item.
        const QModelIndex sub = otherProxy.index(0, 0);
        QVERIFY(dragTo(target.visualRect(sub).center()));
        QCOMPARE(other.drops.size(), 2);
        QCOMPARE(other.drops.last().adjusted(QUrl::StripTrailingSlash), QUrl::fromLocalFile(otherDir.filePath(QStringLiteral("sub"))));
    }
};

QTEST_MAIN(DragStartTest)
#include "dragstarttest.moc"
