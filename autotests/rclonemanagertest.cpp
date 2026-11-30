#include "sidebar/rclonemanager.h"

#include <QProcess>
#include <QSignalSpy>
#include <QTest>

// Checks against the live system: every fuse.rclone mount findmnt reports must be
// found by RcloneManager, and mount() on an already-mounted remote must reuse that
// mountpoint without starting another rclone process.
class RcloneManagerTest : public QObject
{
    Q_OBJECT

    struct Mount {
        QString remote;
        QString subPath;
        QString target;
    };

    static QList<Mount> findmntRclone()
    {
        QProcess p;
        p.start(QStringLiteral("findmnt"), {QStringLiteral("-rn"), QStringLiteral("-t"), QStringLiteral("fuse.rclone"),
                                             QStringLiteral("-o"), QStringLiteral("SOURCE,TARGET")});
        p.waitForFinished();
        QList<Mount> out;
        const QStringList lines = QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            // findmnt -r escapes spaces as \x20
            QStringList f = line.split(QLatin1Char(' '));
            if (f.size() != 2) {
                continue;
            }
            for (QString &s : f) {
                s.replace(QStringLiteral("\\x20"), QStringLiteral(" "));
            }
            const int colon = f[0].indexOf(QLatin1Char(':'));
            out.append({f[0].left(colon), f[0].mid(colon + 1), f[1]});
        }
        return out;
    }

    static int rcloneMountProcesses()
    {
        QProcess p;
        p.start(QStringLiteral("pgrep"), {QStringLiteral("-c"), QStringLiteral("-f"), QStringLiteral("rclone mount")});
        p.waitForFinished();
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed().toInt();
    }

private Q_SLOTS:
    void existingMountsAreFound()
    {
        const auto mounts = findmntRclone();
        if (mounts.isEmpty()) {
            QSKIP("no rclone mounts on this system");
        }
        RcloneManager *rc = RcloneManager::self();
        rc->refreshMounts();
        for (const Mount &m : mounts) {
            QVERIFY2(rc->isMounted(m.remote), qPrintable(m.remote));
            if (m.subPath.isEmpty()) {
                // A root mount must win over sub-path mounts.
                const QString mp = rc->mountPointFor(m.remote);
                bool isSomeRootMount = false;
                for (const Mount &o : mounts) {
                    isSomeRootMount |= (o.remote == m.remote && o.subPath.isEmpty() && o.target == mp);
                }
                QVERIFY2(isSomeRootMount, qPrintable(mp));
            }
        }
    }

    void mountReusesExisting()
    {
        const auto mounts = findmntRclone();
        if (mounts.isEmpty()) {
            QSKIP("no rclone mounts on this system");
        }
        RcloneManager *rc = RcloneManager::self();
        const QString remote = mounts.first().remote;
        const int before = rcloneMountProcesses();
        QSignalSpy spy(rc, &RcloneManager::mounted);
        rc->mount(remote);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toString(), remote);
        QCOMPARE(spy.first().at(1).toString(), rc->mountPointFor(remote));
        QVERIFY(!rc->isOwnMount(remote));
        QTest::qWait(500);
        QCOMPARE(rcloneMountProcesses(), before);
    }

    void unmountedRemoteIsNotMounted()
    {
        RcloneManager *rc = RcloneManager::self();
        rc->refreshMounts();
        QVERIFY(!rc->isMounted(QStringLiteral("scouter-test-no-such-remote")));
        QVERIFY(rc->mountPointFor(QStringLiteral("scouter-test-no-such-remote")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(RcloneManagerTest)
#include "rclonemanagertest.moc"
