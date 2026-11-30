#pragma once

#include <QTreeView>
#include <QUrl>

class KFilePlacesModel;
class QStandardItem;
class QStandardItemModel;
class QTimer;

// Finder sidebar: Favorites / Locations / Tags, built from KFilePlacesModel
// (places, devices, network), rclone remotes and colour tags.
class Sidebar : public QTreeView
{
    Q_OBJECT
public:
    enum Role {
        KindRole = Qt::UserRole + 1,
        UrlRole,
        PlaceIndexRole,
        RemoteRole,
        TagRole,
        EjectRole,
        BusyRole,
        MountedRole,
    };
    enum Kind { Section, Place, Device, Rclone, Tag };

    explicit Sidebar(KFilePlacesModel *places, QWidget *parent = nullptr);

    void setCurrentUrl(const QUrl &url);
    KFilePlacesModel *placesModel() const { return m_places; }
    void setShowHiddenPlaces(bool on);

Q_SIGNALS:
    void urlRequested(const QUrl &url);
    void tabRequested(const QUrl &url);
    void windowRequested(const QUrl &url);
    void errorMessage(const QString &message);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}

private:
    void rebuild();
    void scheduleRebuild();
    QStandardItem *section(const QString &key, const QString &title);
    void activate(const QModelIndex &index, Qt::MouseButton button, Qt::KeyboardModifiers mods);
    void openPlace(const QModelIndex &placeIndex, int mode);
    QRect ejectRect(const QModelIndex &index) const;
    void updateSelection();
    QModelIndex dropTarget(const QPoint &pos, bool *addPlace) const;

    KFilePlacesModel *m_places;
    QStandardItemModel *m_model;
    QTimer *m_rebuildTimer;
    QUrl m_currentUrl;
    QPersistentModelIndex m_hoverEject;
    QPersistentModelIndex m_dropIndex;
    bool m_dropAddsPlace = false;
    QHash<QString, bool> m_collapsed;
    QModelIndex m_pressIndex;
    friend class SidebarDelegate;
};
