#include "rclonemanager.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>

namespace
{
// /proc/self/mountinfo escapes space, tab, newline and backslash as \ooo.
QString unescapeMountField(const QByteArray &field)
{
    QByteArray out;
    out.reserve(field.size());
    for (int i = 0; i < field.size(); ++i) {
        if (field[i] == '\\' && i + 3 < field.size()) {
            bool ok = false;
            const int v = field.mid(i + 1, 3).toInt(&ok, 8);
            if (ok) {
                out.append(char(v));
                i += 3;
                continue;
            }
        }
        out.append(field[i]);
    }
    return QString::fromUtf8(out);
}

KSharedConfig::Ptr stateConfig()
{
    static KSharedConfig::Ptr cfg = KSharedConfig::openStateConfig();
    return cfg;
}
} // namespace

RcloneManager *RcloneManager::self()
{
    static RcloneManager *m = new RcloneManager(QCoreApplication::instance());
    return m;
}

RcloneManager::RcloneManager(QObject *parent)
    : QObject(parent)
{
    m_rclone = QStandardPaths::findExecutable(QStringLiteral("rclone"));

    // Mount table changes are signalled as POLLPRI on /proc/self/mounts.
    m_mountsFile = new QFile(QStringLiteral("/proc/self/mounts"), this);
    if (m_mountsFile->open(QIODevice::ReadOnly)) {
        m_notifier = new QSocketNotifier(m_mountsFile->handle(), QSocketNotifier::Exception, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this]() {
            m_mountsFile->seek(0);
            m_mountsFile->readAll();
            refreshMounts();
        });
    }
    parseMountInfo();

    // Re-read remotes when rclone.conf changes.
    const QString conf = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/rclone/rclone.conf");
    auto *watcher = new QFileSystemWatcher(this);
    if (QFile::exists(conf)) {
        watcher->addPath(conf);
    }
    connect(watcher, &QFileSystemWatcher::fileChanged, this, [this, watcher, conf]() {
        if (!watcher->files().contains(conf) && QFile::exists(conf)) {
            watcher->addPath(conf);
        }
        refreshRemotes();
    });
    refreshRemotes();
}

void RcloneManager::refreshRemotes()
{
    if (!available()) {
        return;
    }
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc]() {
        QStringList remotes;
        const QStringList lines = QString::fromUtf8(proc->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (QString line : lines) {
            line = line.trimmed();
            if (line.endsWith(QLatin1Char(':'))) {
                line.chop(1);
            }
            if (!line.isEmpty()) {
                remotes.append(line);
            }
        }
        proc->deleteLater();
        if (remotes != m_remotes) {
            m_remotes = remotes;
            Q_EMIT remotesChanged();
        }
    });
    proc->start(m_rclone, {QStringLiteral("listremotes")});
}

void RcloneManager::parseMountInfo()
{
    m_mounts.clear();
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        // id parent maj:min root mountpoint opts [optional...] - fstype source superopts
        const QList<QByteArray> fields = line.split(' ');
        const int sep = fields.indexOf("-");
        if (sep < 5 || sep + 2 >= fields.size()) {
            continue;
        }
        if (fields[sep + 1] != "fuse.rclone") {
            continue;
        }
        const QString mountPoint = unescapeMountField(fields[4]);
        const QString source = unescapeMountField(fields[sep + 2]);
        const int colon = source.indexOf(QLatin1Char(':'));
        if (colon < 0) {
            continue;
        }
        MountEntry e;
        e.remote = source.left(colon);
        e.subPath = source.mid(colon + 1);
        e.mountPoint = mountPoint;
        m_mounts.append(e);
    }
}

void RcloneManager::refreshMounts()
{
    const auto before = mountPointsSnapshot();
    parseMountInfo();
    if (before != mountPointsSnapshot()) {
        Q_EMIT mountsChanged();
    }
}

QStringList RcloneManager::mountPointsSnapshot() const
{
    QStringList s;
    for (const MountEntry &e : m_mounts) {
        s << e.remote + QLatin1Char(':') + e.subPath + QLatin1Char('=') + e.mountPoint;
    }
    return s;
}

QString RcloneManager::mountPointFor(const QString &remote) const
{
    // Prefer a mount of the remote's root; among those, the shortest path (most
    // canonical). A sub-path mount (remote:sub) is only a fallback.
    QString best;
    QString fallback;
    for (const MountEntry &e : m_mounts) {
        if (e.remote != remote) {
            continue;
        }
        const QString sub = e.subPath;
        const bool root = sub.isEmpty() || sub == QLatin1String("/");
        if (root) {
            if (best.isEmpty() || e.mountPoint.size() < best.size()) {
                best = e.mountPoint;
            }
        } else if (fallback.isEmpty()) {
            fallback = e.mountPoint;
        }
    }
    return best.isEmpty() ? fallback : best;
}

QString RcloneManager::ownMountDir(const QString &remote) const
{
    QString safe = remote;
    safe.replace(QLatin1Char('/'), QLatin1Char('_'));
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/scouter/mounts/") + safe;
}

QStringList RcloneManager::ownMounts() const
{
    return KConfigGroup(stateConfig(), QStringLiteral("Rclone")).readEntry("OwnMounts", QStringList());
}

void RcloneManager::setOwnMount(const QString &remote, bool own)
{
    KConfigGroup g(stateConfig(), QStringLiteral("Rclone"));
    QStringList list = g.readEntry("OwnMounts", QStringList());
    list.removeAll(remote);
    if (own) {
        list.append(remote);
    }
    g.writeEntry("OwnMounts", list);
    g.sync();
}

bool RcloneManager::isOwnMount(const QString &remote) const
{
    const QString mp = mountPointFor(remote);
    return !mp.isEmpty() && mp == ownMountDir(remote) && ownMounts().contains(remote);
}

void RcloneManager::mount(const QString &remote)
{
    refreshMounts();
    const QString existing = mountPointFor(remote);
    if (!existing.isEmpty()) {
        // Already mounted somewhere: never start a second rclone mount.
        Q_EMIT mounted(remote, existing);
        return;
    }
    if (!available()) {
        Q_EMIT mountFailed(remote, i18n("rclone is not installed."));
        return;
    }
    if (m_busy.contains(remote)) {
        return;
    }
    const QString dir = ownMountDir(remote);
    if (!QDir().mkpath(dir)) {
        Q_EMIT mountFailed(remote, i18n("Could not create mount folder %1.", dir));
        return;
    }
    if (!QDir(dir).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        Q_EMIT mountFailed(remote, i18n("Mount folder %1 is not empty.", dir));
        return;
    }
    m_busy.append(remote);
    Q_EMIT busyChanged(remote, true);

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc, remote, dir](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(proc->readAll()).trimmed();
        proc->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            m_busy.removeAll(remote);
            Q_EMIT busyChanged(remote, false);
            Q_EMIT mountFailed(remote, output.isEmpty() ? i18n("rclone mount exited with code %1.", code) : output.right(600));
            return;
        }
        setOwnMount(remote, true);
        waitForMount(remote, dir, 0);
    });
    // --daemon: rclone forks and returns once the mount is ready (or failed).
    proc->start(m_rclone,
                {QStringLiteral("mount"),
                 remote + QLatin1Char(':'),
                 dir,
                 QStringLiteral("--vfs-cache-mode"),
                 QStringLiteral("full"),
                 QStringLiteral("--daemon"),
                 QStringLiteral("--daemon-timeout"),
                 QStringLiteral("30s")});
}

void RcloneManager::waitForMount(const QString &remote, const QString &path, int attempt)
{
    refreshMounts();
    if (mountPointFor(remote) == path) {
        m_busy.removeAll(remote);
        Q_EMIT busyChanged(remote, false);
        Q_EMIT mounted(remote, path);
        return;
    }
    if (attempt > 60) {
        m_busy.removeAll(remote);
        Q_EMIT busyChanged(remote, false);
        Q_EMIT mountFailed(remote, i18n("Timed out waiting for %1 to mount.", remote));
        return;
    }
    QTimer::singleShot(250, this, [this, remote, path, attempt]() {
        waitForMount(remote, path, attempt + 1);
    });
}

void RcloneManager::unmount(const QString &remote)
{
    if (!isOwnMount(remote)) {
        return;
    }
    const QString mp = mountPointFor(remote);
    QString fusermount = QStandardPaths::findExecutable(QStringLiteral("fusermount3"));
    if (fusermount.isEmpty()) {
        fusermount = QStandardPaths::findExecutable(QStringLiteral("fusermount"));
    }
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc, remote](int code) {
        const QString output = QString::fromUtf8(proc->readAll()).trimmed();
        proc->deleteLater();
        if (code != 0) {
            Q_EMIT mountFailed(remote, output.isEmpty() ? i18n("Could not unmount %1.", remote) : output);
            return;
        }
        setOwnMount(remote, false);
        refreshMounts();
    });
    proc->start(fusermount, {QStringLiteral("-u"), mp});
}
