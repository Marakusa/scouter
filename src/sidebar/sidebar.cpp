#include "sidebar.h"
#include "rclonemanager.h"
#include "ops/tags.h"
#include "theme/icons.h"
#include "theme/theme.h"

#include <KConfigGroup>
#include <KFilePlaceEditDialog>
#include <KFilePlacesModel>
#include <KIO/DeleteOrTrashJob>
#include <KIO/DropJob>
#include <KJobUiDelegate>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KPropertiesDialog>
#include <KProtocolInfo>
#include <KSharedConfig>
#include <KUrlMimeData>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QScrollBar>
#include <KBookmark>
#include <QHeaderView>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>

static const int SectionHeight = 30;
static const int RowHeight = 28;

class SidebarDelegate : public QStyledItemDelegate
{
public:
    explicit SidebarDelegate(Sidebar *sidebar)
        : QStyledItemDelegate(sidebar)
        , m_sidebar(sidebar)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        if (index.data(Sidebar::KindRole).toInt() == Sidebar::Section) {
            return QSize(100, index.row() == 0 ? SectionHeight - 6 : SectionHeight);
        }
        return QSize(100, RowHeight);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const Theme *t = Theme::self();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect r = option.rect;
        const int kind = index.data(Sidebar::KindRole).toInt();
        const bool hovered = option.state & QStyle::State_MouseOver;

        if (kind == Sidebar::Section) {
            QFont f = option.font;
            f.setPointSizeF(f.pointSizeF() * 0.85);
            f.setWeight(QFont::DemiBold);
            p->setFont(f);
            p->setPen(t->tertiaryText());
            const QRect tr = r.adjusted(18, 0, -14, -4);
            p->drawText(tr, Qt::AlignLeft | Qt::AlignBottom, index.data(Qt::DisplayRole).toString());
            if (hovered) {
                // Disclosure chevron, Finder shows it on hover.
                const bool expanded = m_sidebar->isExpanded(index);
                QPen pen(t->secondaryText(), 1.5);
                pen.setCapStyle(Qt::RoundCap);
                p->setPen(pen);
                const QPointF c(r.right() - 20, r.bottom() - 4 - QFontMetrics(f).height() / 2.0);
                if (expanded) {
                    p->drawLine(c + QPointF(-4, -2), c + QPointF(0, 2));
                    p->drawLine(c + QPointF(0, 2), c + QPointF(4, -2));
                } else {
                    p->drawLine(c + QPointF(-2, -4), c + QPointF(2, 0));
                    p->drawLine(c + QPointF(2, 0), c + QPointF(-2, 4));
                }
            }
            p->restore();
            return;
        }

        const QRectF row = QRectF(r).adjusted(10, 1, -10, -1);
        const bool current = index == m_sidebar->currentIndex() && m_sidebar->currentIndex().isValid();
        if (current) {
            p->setPen(Qt::NoPen);
            p->setBrush(t->sidebarSelection());
            p->drawRoundedRect(row, 7, 7);
        } else if (index == m_sidebar->m_dropIndex) {
            p->setPen(QPen(t->accent(), 2));
            QColor fill = t->accent();
            fill.setAlpha(40);
            p->setBrush(fill);
            p->drawRoundedRect(row.adjusted(1, 1, -1, -1), 7, 7);
        } else if (option.state & QStyle::State_MouseOver) {
            p->setPen(Qt::NoPen);
            p->setBrush(t->hover());
            p->drawRoundedRect(row, 7, 7);
        }

        const int iconSize = 18;
        const QRect ir(int(row.x()) + 10, r.y() + (r.height() - iconSize) / 2, iconSize, iconSize);
        if (kind == Sidebar::Tag) {
            const QColor c = Theme::tagColor(index.data(Sidebar::TagRole).toString());
            p->setPen(Qt::NoPen);
            p->setBrush(c);
            p->drawEllipse(QRectF(ir).adjusted(3.5, 3.5, -3.5, -3.5));
        } else {
            const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
            const QColor tint = t->accent();
            p->drawPixmap(ir, Icons::tinted(icon, tint, iconSize, m_sidebar->devicePixelRatioF()));
        }

        QRect textRect(ir.right() + 9, r.y(), int(row.right()) - ir.right() - 12, r.height());
        const bool eject = index.data(Sidebar::EjectRole).toBool();
        const bool busy = index.data(Sidebar::BusyRole).toBool();
        if (eject || busy) {
            textRect.setRight(textRect.right() - 22);
        }
        p->setPen(t->text());
        p->setFont(option.font);
        p->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                    option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width()));

        if (busy) {
            p->setPen(t->secondaryText());
            p->drawText(m_sidebar->ejectRect(index), Qt::AlignCenter, QStringLiteral("…"));
        } else if (eject) {
            const QRect er = m_sidebar->ejectRect(index);
            const bool hot = index == m_sidebar->m_hoverEject;
            if (hot) {
                p->setPen(Qt::NoPen);
                p->setBrush(t->hover());
                p->drawEllipse(QRectF(er).adjusted(-2, -2, 2, 2));
            }
            p->drawPixmap(er.adjusted(2, 2, -2, -2),
                          Icons::tinted(QStringLiteral("media-eject"), hot ? t->text() : t->secondaryText(), er.width() - 4, m_sidebar->devicePixelRatioF()));
        }
        p->restore();
    }

private:
    Sidebar *m_sidebar;
};

Sidebar::Sidebar(KFilePlacesModel *places, QWidget *parent)
    : QTreeView(parent)
    , m_places(places)
{
    setObjectName(QStringLiteral("ScouterSidebar"));
    m_model = new QStandardItemModel(this);
    setModel(m_model);
    setItemDelegate(new SidebarDelegate(this));
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setDropIndicatorShown(false);
    setEditTriggers(NoEditTriggers);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(ScrollPerPixel);
    setAnimated(true);
    setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
    setAttribute(Qt::WA_TranslucentBackground);
    viewport()->setAttribute(Qt::WA_TranslucentBackground);

    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Sidebar"));
    for (const QString &key : g.readEntry("Collapsed", QStringList())) {
        m_collapsed.insert(key, true);
    }

    m_rebuildTimer = new QTimer(this);
    m_rebuildTimer->setSingleShot(true);
    m_rebuildTimer->setInterval(50);
    connect(m_rebuildTimer, &QTimer::timeout, this, &Sidebar::rebuild);

    connect(m_places, &QAbstractItemModel::rowsInserted, this, &Sidebar::scheduleRebuild);
    connect(m_places, &QAbstractItemModel::rowsRemoved, this, &Sidebar::scheduleRebuild);
    connect(m_places, &QAbstractItemModel::rowsMoved, this, &Sidebar::scheduleRebuild);
    connect(m_places, &QAbstractItemModel::dataChanged, this, &Sidebar::scheduleRebuild);
    connect(m_places, &QAbstractItemModel::modelReset, this, &Sidebar::scheduleRebuild);
    connect(m_places, &KFilePlacesModel::reloaded, this, &Sidebar::scheduleRebuild);
    connect(m_places, &KFilePlacesModel::errorMessage, this, &Sidebar::errorMessage);

    RcloneManager *rc = RcloneManager::self();
    connect(rc, &RcloneManager::remotesChanged, this, &Sidebar::scheduleRebuild);
    connect(rc, &RcloneManager::mountsChanged, this, &Sidebar::scheduleRebuild);
    connect(rc, &RcloneManager::busyChanged, this, &Sidebar::scheduleRebuild);
    connect(rc, &RcloneManager::mountFailed, this, [this](const QString &remote, const QString &err) {
        Q_EMIT errorMessage(i18n("Could not mount %1: %2", remote, err));
    });
    connect(Theme::self(), &Theme::changed, viewport(), qOverload<>(&QWidget::update));

    connect(this, &QTreeView::collapsed, this, [this](const QModelIndex &idx) {
        m_collapsed.insert(idx.data(UrlRole).toString(), true);
        KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Sidebar"));
        g.writeEntry("Collapsed", QStringList(m_collapsed.keys()));
    });
    connect(this, &QTreeView::expanded, this, [this](const QModelIndex &idx) {
        m_collapsed.remove(idx.data(UrlRole).toString());
        KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Sidebar"));
        g.writeEntry("Collapsed", QStringList(m_collapsed.keys()));
    });

    rebuild();
}

void Sidebar::scheduleRebuild()
{
    m_rebuildTimer->start();
}

QStandardItem *Sidebar::section(const QString &key, const QString &title)
{
    for (int i = 0; i < m_model->rowCount(); ++i) {
        QStandardItem *it = m_model->item(i);
        if (it->data(UrlRole).toString() == key) {
            return it;
        }
    }
    auto *it = new QStandardItem(title);
    it->setData(Section, KindRole);
    it->setData(key, UrlRole);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    m_model->appendRow(it);
    return it;
}

void Sidebar::rebuild()
{
    const int scroll = verticalScrollBar()->value();
    m_model->clear();
    QStandardItem *favorites = section(QStringLiteral("favorites"), i18n("Favorites"));
    QStandardItem *locations = section(QStringLiteral("locations"), i18n("Locations"));
    QStandardItem *tagsSection = section(QStringLiteral("tags"), i18n("Tags"));

    auto makeItem = [this](const QModelIndex &pi, int kind) {
        auto *it = new QStandardItem(m_places->text(pi));
        it->setIcon(m_places->icon(pi));
        it->setData(kind, KindRole);
        it->setData(m_places->url(pi), UrlRole);
        it->setData(QVariant::fromValue(QPersistentModelIndex(pi)), PlaceIndexRole);
        const bool eject = m_places->isDevice(pi) && !m_places->setupNeeded(pi) && (m_places->isTeardownAllowed(pi) || m_places->isEjectAllowed(pi))
            && m_places->groupType(pi) == KFilePlacesModel::RemovableDevicesType;
        it->setData(eject, EjectRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
        return it;
    };

    QList<QStandardItem *> favs;
    QList<QStandardItem *> devices;
    QList<QStandardItem *> network;
    QStandardItem *trash = nullptr;
    QStandardItem *recents = nullptr;

    for (int row = 0; row < m_places->rowCount(); ++row) {
        const QModelIndex pi = m_places->index(row, 0);
        if (m_places->isHidden(pi) || m_places->isGroupHidden(pi)) {
            continue;
        }
        const QUrl url = m_places->url(pi);
        switch (m_places->groupType(pi)) {
        case KFilePlacesModel::PlacesType:
            if (url.scheme() == QLatin1String("trash")) {
                trash = makeItem(pi, Place);
            } else if (url.scheme() == QLatin1String("remote")) {
                network.append(makeItem(pi, Place));
            } else {
                favs.append(makeItem(pi, Place));
            }
            break;
        case KFilePlacesModel::RecentlySavedType:
            if (!recents && url.toString().startsWith(QLatin1String("recentlyused:/files"))) {
                recents = makeItem(pi, Place);
                recents->setText(i18n("Recents"));
                // Line icon like the other favorites (the full-colour one tints to a block).
                recents->setIcon(Icons::firstOf({QStringLiteral("document-open-recent-symbolic"), QStringLiteral("clock-symbolic"),
                                                 QStringLiteral("document-open-recent")}));
                // Every activity's files: with no current activity (it happens) the default
                // per-activity listing is empty.
                recents->setData(QUrl(QStringLiteral("recentlyused:/files?activity=:any")), UrlRole);
            }
            break;
        case KFilePlacesModel::RemoteType:
            network.append(makeItem(pi, Place));
            break;
        case KFilePlacesModel::DevicesType:
        case KFilePlacesModel::RemovableDevicesType:
            devices.append(makeItem(pi, Device));
            break;
        default:
            break;
        }
    }

    if (recents) {
        favorites->appendRow(recents);
    }
    if (KProtocolInfo::isKnownProtocol(QStringLiteral("applications"))) {
        auto *apps = new QStandardItem(i18n("Applications"));
        apps->setIcon(Icons::firstOf({QStringLiteral("applications-all-symbolic"), QStringLiteral("applications-all"), QStringLiteral("start-here-kde")}));
        apps->setData(Place, KindRole);
        apps->setData(QUrl(QStringLiteral("applications:/")), UrlRole);
        apps->setFlags(Qt::ItemIsEnabled);
        favorites->appendRow(apps);
    }
    for (QStandardItem *it : std::as_const(favs)) {
        favorites->appendRow(it);
    }
    for (QStandardItem *it : std::as_const(devices)) {
        locations->appendRow(it);
    }

    RcloneManager *rc = RcloneManager::self();
    for (const QString &remote : rc->remotes()) {
        auto *it = new QStandardItem(remote);
        it->setIcon(Icons::firstOf({QStringLiteral("folder-cloud"), QStringLiteral("cloud-upload"), QStringLiteral("network-server")}));
        it->setData(Rclone, KindRole);
        it->setData(remote, RemoteRole);
        const QString mp = rc->mountPointFor(remote);
        it->setData(!mp.isEmpty(), MountedRole);
        if (!mp.isEmpty()) {
            it->setData(QUrl::fromLocalFile(mp), UrlRole);
            it->setToolTip(i18n("Mounted at %1", mp));
        } else {
            it->setToolTip(i18n("Click to mount with rclone"));
        }
        it->setData(rc->isOwnMount(remote), EjectRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
        locations->appendRow(it);
    }
    for (QStandardItem *it : std::as_const(network)) {
        locations->appendRow(it);
    }
    if (trash) {
        locations->appendRow(trash);
    }

    for (const QString &tag : Theme::colorTags()) {
        auto *it = new QStandardItem(tag);
        it->setData(Tag, KindRole);
        it->setData(tag, TagRole);
        it->setData(QUrl(QStringLiteral("tags:/") + tag), UrlRole);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
        tagsSection->appendRow(it);
    }

    for (int i = 0; i < m_model->rowCount(); ++i) {
        const QModelIndex s = m_model->index(i, 0);
        setExpanded(s, !m_collapsed.contains(s.data(UrlRole).toString()));
        if (m_model->rowCount(s) == 0) {
            setRowHidden(i, QModelIndex(), true);
        }
    }
    updateSelection();
    verticalScrollBar()->setValue(scroll);
}

void Sidebar::setCurrentUrl(const QUrl &url)
{
    m_currentUrl = url;
    updateSelection();
}

void Sidebar::updateSelection()
{
    QModelIndex match;
    for (int s = 0; s < m_model->rowCount() && !match.isValid(); ++s) {
        const QModelIndex sec = m_model->index(s, 0);
        for (int r = 0; r < m_model->rowCount(sec); ++r) {
            const QModelIndex idx = m_model->index(r, 0, sec);
            const QUrl u = idx.data(UrlRole).toUrl();
            if (u.isValid() && u.matches(m_currentUrl, QUrl::StripTrailingSlash | QUrl::NormalizePathSegments)) {
                match = idx;
                break;
            }
        }
    }
    setCurrentIndex(match);
    viewport()->update();
}

void Sidebar::setShowHiddenPlaces(bool on)
{
    for (int row = 0; row < m_places->rowCount(); ++row) {
        Q_UNUSED(on)
    }
    scheduleRebuild();
}

QRect Sidebar::ejectRect(const QModelIndex &index) const
{
    const QRect r = visualRect(index);
    return QRect(r.right() - 10 - 24, r.y() + (r.height() - 18) / 2, 18, 18);
}

void Sidebar::mouseMoveEvent(QMouseEvent *e)
{
    QTreeView::mouseMoveEvent(e);
    const QModelIndex idx = indexAt(e->position().toPoint());
    QPersistentModelIndex hot;
    if (idx.isValid() && idx.data(EjectRole).toBool() && ejectRect(idx).contains(e->position().toPoint())) {
        hot = idx;
    }
    if (hot != m_hoverEject) {
        m_hoverEject = hot;
        viewport()->update();
    }
}

void Sidebar::leaveEvent(QEvent *e)
{
    m_hoverEject = QPersistentModelIndex();
    viewport()->update();
    QTreeView::leaveEvent(e);
}

void Sidebar::mousePressEvent(QMouseEvent *e)
{
    // Handle clicks ourselves; no selection model, and sections toggle on click.
    m_pressIndex = indexAt(e->position().toPoint());
    e->accept();
}

void Sidebar::mouseReleaseEvent(QMouseEvent *e)
{
    const QModelIndex idx = indexAt(e->position().toPoint());
    if (idx.isValid() && idx == m_pressIndex) {
        if (idx.data(EjectRole).toBool() && ejectRect(idx).contains(e->position().toPoint()) && e->button() == Qt::LeftButton) {
            const int kind = idx.data(KindRole).toInt();
            if (kind == Rclone) {
                RcloneManager::self()->unmount(idx.data(RemoteRole).toString());
            } else {
                const QModelIndex pi = idx.data(PlaceIndexRole).value<QPersistentModelIndex>();
                if (m_places->isEjectAllowed(pi)) {
                    m_places->requestEject(pi);
                } else {
                    m_places->requestTeardown(pi);
                }
            }
        } else {
            activate(idx, e->button(), e->modifiers());
        }
    }
    m_pressIndex = QModelIndex();
    e->accept();
}

void Sidebar::activate(const QModelIndex &index, Qt::MouseButton button, Qt::KeyboardModifiers mods)
{
    const int kind = index.data(KindRole).toInt();
    if (kind == Section) {
        if (button == Qt::LeftButton) {
            setExpanded(index, !isExpanded(index));
        }
        return;
    }
    // 0 = here, 1 = new tab, 2 = new window
    int mode = 0;
    if (button == Qt::MiddleButton || (mods & Qt::ControlModifier)) {
        mode = 1;
    } else if (button != Qt::LeftButton) {
        return;
    }
    if (mods & Qt::ShiftModifier) {
        mode = 2;
    }
    auto emitUrl = [this](const QUrl &url, int mode) {
        if (mode == 1) Q_EMIT tabRequested(url);
        else if (mode == 2) Q_EMIT windowRequested(url);
        else Q_EMIT urlRequested(url);
    };

    if (kind == Rclone) {
        const QString remote = index.data(RemoteRole).toString();
        RcloneManager *rc = RcloneManager::self();
        const QString mp = rc->mountPointFor(remote);
        if (!mp.isEmpty()) {
            emitUrl(QUrl::fromLocalFile(mp), mode);
            return;
        }
        auto *conn = new QMetaObject::Connection;
        *conn = connect(rc, &RcloneManager::mounted, this, [this, remote, mode, conn, emitUrl](const QString &r, const QString &path) {
            if (r != remote) {
                return;
            }
            disconnect(*conn);
            delete conn;
            emitUrl(QUrl::fromLocalFile(path), mode);
        });
        rc->mount(remote);
        return;
    }
    if (kind == Device || kind == Place) {
        const QModelIndex pi = index.data(PlaceIndexRole).value<QPersistentModelIndex>();
        if (pi.isValid()) {
            openPlace(pi, mode);
            return;
        }
    }
    emitUrl(index.data(UrlRole).toUrl(), mode);
}

void Sidebar::openPlace(const QModelIndex &pi, int mode)
{
    auto emitUrl = [this](const QUrl &url, int mode) {
        if (mode == 1) Q_EMIT tabRequested(url);
        else if (mode == 2) Q_EMIT windowRequested(url);
        else Q_EMIT urlRequested(url);
    };
    if (m_places->setupNeeded(pi)) {
        const QPersistentModelIndex persistent(pi);
        auto *conn = new QMetaObject::Connection;
        *conn = connect(m_places, &KFilePlacesModel::setupDone, this, [this, persistent, mode, conn, emitUrl](const QModelIndex &idx, bool ok) {
            if (idx != persistent) {
                return;
            }
            disconnect(*conn);
            delete conn;
            if (ok) {
                emitUrl(m_places->url(idx), mode);
            }
        });
        m_places->requestSetup(pi);
        return;
    }
    emitUrl(m_places->url(pi), mode);
}

void Sidebar::contextMenuEvent(QContextMenuEvent *e)
{
    const QModelIndex idx = indexAt(e->pos());
    QMenu menu(this);
    const int kind = idx.isValid() ? idx.data(KindRole).toInt() : -1;
    const QUrl url = idx.data(UrlRole).toUrl();
    const QModelIndex pi = idx.data(PlaceIndexRole).value<QPersistentModelIndex>();

    if (kind == Section) {
        QAction *toggle = menu.addAction(isExpanded(idx) ? i18n("Collapse") : i18n("Expand"));
        connect(toggle, &QAction::triggered, this, [this, idx]() {
            setExpanded(idx, !isExpanded(idx));
        });
    } else if (idx.isValid()) {
        if (kind == Rclone && !idx.data(MountedRole).toBool()) {
            menu.addAction(QIcon::fromTheme(QStringLiteral("media-mount")), i18n("Mount"), this, [this, idx]() {
                activate(idx, Qt::LeftButton, {});
            });
        } else {
            menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")), i18n("Open"), this, [this, idx]() {
                activate(idx, Qt::LeftButton, {});
            });
            menu.addAction(QIcon::fromTheme(QStringLiteral("tab-new")), i18n("Open in New Tab"), this, [this, idx]() {
                activate(idx, Qt::MiddleButton, {});
            });
            menu.addAction(QIcon::fromTheme(QStringLiteral("window-new")), i18n("Open in New Window"), this, [this, idx]() {
                activate(idx, Qt::LeftButton, Qt::ShiftModifier);
            });
        }
        if (kind == Rclone) {
            const QString remote = idx.data(RemoteRole).toString();
            if (RcloneManager::self()->isOwnMount(remote)) {
                menu.addSeparator();
                menu.addAction(QIcon::fromTheme(QStringLiteral("media-eject")), i18n("Unmount"), this, [remote]() {
                    RcloneManager::self()->unmount(remote);
                });
            } else if (idx.data(MountedRole).toBool()) {
                menu.addSeparator();
                QAction *info = menu.addAction(i18n("Mounted outside Scouter"));
                info->setEnabled(false);
            }
        }
        if (url.scheme() == QLatin1String("trash")) {
            menu.addSeparator();
            menu.addAction(QIcon::fromTheme(QStringLiteral("trash-empty")), i18n("Empty Trash"), this, [this]() {
                auto *job = new KIO::DeleteOrTrashJob({QUrl(QStringLiteral("trash:/"))}, KIO::AskUserActionInterface::EmptyTrash,
                                                      KIO::AskUserActionInterface::DefaultConfirmation, this);
                KJobWidgets::setWindow(job, window());
                job->start();
            });
        }
        if (pi.isValid()) {
            if (m_places->isDevice(pi)) {
                menu.addSeparator();
                if (m_places->setupNeeded(pi)) {
                    menu.addAction(QIcon::fromTheme(QStringLiteral("media-mount")), i18n("Mount"), this, [this, pi]() {
                        m_places->requestSetup(pi);
                    });
                } else {
                    if (QAction *a = m_places->teardownActionForIndex(pi)) {
                        a->setParent(&menu);
                        connect(a, &QAction::triggered, this, [this, pi]() { m_places->requestTeardown(pi); });
                        menu.addAction(a);
                    }
                    if (QAction *a = m_places->ejectActionForIndex(pi)) {
                        a->setParent(&menu);
                        connect(a, &QAction::triggered, this, [this, pi]() { m_places->requestEject(pi); });
                        menu.addAction(a);
                    }
                }
            } else {
                menu.addSeparator();
                menu.addAction(QIcon::fromTheme(QStringLiteral("edit-entry")), i18n("Edit…"), this, [this, pi]() {
                    KBookmark bm = m_places->bookmarkForIndex(pi);
                    QUrl u = bm.url();
                    QString label = bm.text();
                    QString icon = bm.icon();
                    bool appLocal = !bm.metaDataItem(QStringLiteral("OnlyInApp")).isEmpty();
                    if (KFilePlaceEditDialog::getInformation(true, u, label, icon, false, appLocal, 64, this)) {
                        m_places->editPlace(pi, label, u, icon, appLocal ? QCoreApplication::applicationName() : QString());
                    }
                });
                menu.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), i18n("Remove from Sidebar"), this, [this, pi]() {
                    m_places->removePlace(pi);
                });
            }
            menu.addAction(QIcon::fromTheme(QStringLiteral("hint")), i18n("Hide"), this, [this, pi]() {
                m_places->setPlaceHidden(pi, true);
            });
        }
        if (url.isValid() && (url.isLocalFile() || KProtocolInfo::protocolClass(url.scheme()) == QLatin1String(":local") || url.scheme() == QLatin1String("trash"))) {
            menu.addSeparator();
            menu.addAction(QIcon::fromTheme(QStringLiteral("document-properties")), i18n("Properties"), this, [this, url]() {
                KPropertiesDialog::showDialog(url, this);
            });
        }
    }
    if (m_places->hiddenCount() > 0) {
        menu.addSeparator();
        menu.addAction(i18n("Show Hidden Places"), this, [this]() {
            for (int row = 0; row < m_places->rowCount(); ++row) {
                const QModelIndex i = m_places->index(row, 0);
                if (m_places->isHidden(i)) {
                    m_places->setPlaceHidden(i, false);
                }
            }
        });
    }
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(QStringLiteral("list-add")), i18n("Add Entry…"), this, [this]() {
        QUrl u;
        QString label;
        QString icon = QStringLiteral("folder");
        bool appLocal = true;
        if (KFilePlaceEditDialog::getInformation(true, u, label, icon, true, appLocal, 64, this)) {
            m_places->addPlace(label, u, icon, appLocal ? QCoreApplication::applicationName() : QString());
        }
    });
    menu.exec(e->globalPos());
}

QModelIndex Sidebar::dropTarget(const QPoint &pos, bool *addPlace) const
{
    *addPlace = false;
    const QModelIndex idx = indexAt(pos);
    if (!idx.isValid()) {
        return {};
    }
    const int kind = idx.data(KindRole).toInt();
    if (kind == Section) {
        if (idx.data(UrlRole).toString() == QLatin1String("favorites")) {
            *addPlace = true;
        }
        return idx;
    }
    // Dropping into the lower/upper quarter of a Favorites row inserts a place.
    const QRect r = visualRect(idx);
    if (idx.parent().data(UrlRole).toString() == QLatin1String("favorites") && (pos.y() < r.top() + 5 || pos.y() > r.bottom() - 5)) {
        *addPlace = true;
    }
    return idx;
}

void Sidebar::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
    } else {
        e->ignore();
    }
}

void Sidebar::dragMoveEvent(QDragMoveEvent *e)
{
    bool add = false;
    const QModelIndex idx = dropTarget(e->position().toPoint(), &add);
    m_dropAddsPlace = add;
    const int kind = idx.data(KindRole).toInt();
    QPersistentModelIndex target;
    if (idx.isValid() && !add && kind != Section) {
        const QUrl u = idx.data(UrlRole).toUrl();
        if (kind == Tag || (u.isValid() && u.scheme() != QLatin1String("applications") && u.scheme() != QLatin1String("recentlyused"))) {
            target = idx;
        }
    }
    if (target != m_dropIndex) {
        m_dropIndex = target;
        viewport()->update();
    }
    if (target.isValid() || add) {
        e->acceptProposedAction();
    } else {
        e->ignore();
    }
}

void Sidebar::dragLeaveEvent(QDragLeaveEvent *e)
{
    m_dropIndex = QPersistentModelIndex();
    viewport()->update();
    QTreeView::dragLeaveEvent(e);
}

void Sidebar::dropEvent(QDropEvent *e)
{
    const QModelIndex idx = m_dropIndex;
    m_dropIndex = QPersistentModelIndex();
    viewport()->update();
    const QList<QUrl> urls = KUrlMimeData::urlsFromMimeData(e->mimeData());
    if (m_dropAddsPlace) {
        for (const QUrl &u : urls) {
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isDir()) {
                m_places->addPlace(u.fileName(), u, QString(), QCoreApplication::applicationName());
            }
        }
        e->acceptProposedAction();
        return;
    }
    if (!idx.isValid()) {
        e->ignore();
        return;
    }
    if (idx.data(KindRole).toInt() == Tag) {
        Tags::toggleTag(urls, idx.data(TagRole).toString());
        e->acceptProposedAction();
        return;
    }
    const QUrl dest = idx.data(UrlRole).toUrl();
    if (!dest.isValid()) {
        e->ignore();
        return;
    }
    KIO::DropJob *job = KIO::drop(e, dest);
    KJobWidgets::setWindow(job, window());
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    e->acceptProposedAction();
}
