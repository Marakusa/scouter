#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

class QSocketNotifier;
class QFile;

// rclone remotes for the sidebar. Existing mounts of a remote (made by anything:
// the user, a systemd unit, another tool) are always reused; Scouter only mounts a
// remote that isn't mounted anywhere, and only unmounts mounts it created itself.
class RcloneManager : public QObject
{
    Q_OBJECT
public:
    static RcloneManager *self();

    bool available() const { return !m_rclone.isEmpty(); }
    QStringList remotes() const { return m_remotes; }

    // Existing mountpoint of the remote, or empty.
    QString mountPointFor(const QString &remote) const;
    bool isMounted(const QString &remote) const { return !mountPointFor(remote).isEmpty(); }
    bool isOwnMount(const QString &remote) const;

    void mount(const QString &remote);
    void unmount(const QString &remote);
    void refreshRemotes();
    void refreshMounts();

Q_SIGNALS:
    void remotesChanged();
    void mountsChanged();
    void mounted(const QString &remote, const QString &path);
    void mountFailed(const QString &remote, const QString &error);
    void busyChanged(const QString &remote, bool busy);

private:
    explicit RcloneManager(QObject *parent = nullptr);
    struct MountEntry {
        QString remote; // without trailing colon
        QString subPath;
        QString mountPoint;
    };
    void parseMountInfo();
    QStringList mountPointsSnapshot() const;
    QString ownMountDir(const QString &remote) const;
    QStringList ownMounts() const;
    void setOwnMount(const QString &remote, bool own);
    void waitForMount(const QString &remote, const QString &path, int attempt);

    QString m_rclone;
    QStringList m_remotes;
    QList<MountEntry> m_mounts;
    QFile *m_mountsFile = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    QStringList m_busy;
};
