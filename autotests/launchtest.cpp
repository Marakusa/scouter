#include "launch.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using Launch::Pane;
using Launch::Tab;

class LaunchTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_tmp;
    QUrl dir(const QString &n = {}) const { return QUrl::fromLocalFile(n.isEmpty() ? m_tmp.path() : m_tmp.filePath(n)); }

private Q_SLOTS:
    void initTestCase()
    {
        QDir d(m_tmp.path());
        QVERIFY(d.mkdir(QStringLiteral("a")));
        QVERIFY(d.mkdir(QStringLiteral("b")));
        QVERIFY(d.mkdir(QStringLiteral("c")));
        for (const char *f : {"x.txt", "y.txt", "a/z.txt"}) {
            QFile file(m_tmp.filePath(QString::fromLatin1(f)));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
    }

    void foldersOneTabEach()
    {
        const auto tabs = Launch::plan({{dir(QStringLiteral("a")), dir(QStringLiteral("b"))}});
        QCOMPARE(tabs, (QList<Tab>{{{Pane{dir(QStringLiteral("a")), {}}}}, {{Pane{dir(QStringLiteral("b")), {}}}}}));
    }

    void trailingSlashIgnored()
    {
        const QUrl slash = QUrl::fromLocalFile(m_tmp.filePath(QStringLiteral("a")) + QLatin1Char('/'));
        QCOMPARE(Launch::plan({{slash}}).first().panes.first().folder, dir(QStringLiteral("a")));
    }

    void fileOpensFolderSelected()
    {
        const auto tabs = Launch::plan({{dir(QStringLiteral("x.txt"))}});
        QCOMPARE(tabs, (QList<Tab>{{{Pane{dir(), {dir(QStringLiteral("x.txt"))}}}}}));
    }

    void selectGroupsSameFolder()
    {
        Launch::Options o;
        o.urls = {dir(QStringLiteral("x.txt")), dir(QStringLiteral("a/z.txt")), dir(QStringLiteral("y.txt")), dir(QStringLiteral("b"))};
        o.select = true;
        const auto tabs = Launch::plan(o);
        QCOMPARE(tabs.size(), 2);
        // b is a folder: --select selects it in its parent, which is the same tab as x/y.
        QCOMPARE(tabs[0], (Tab{{Pane{dir(), {dir(QStringLiteral("x.txt")), dir(QStringLiteral("y.txt")), dir(QStringLiteral("b"))}}}}));
        QCOMPARE(tabs[1], (Tab{{Pane{dir(QStringLiteral("a")), {dir(QStringLiteral("a/z.txt"))}}}}));
    }

    void splitPairsAndDuplicatesOdd()
    {
        Launch::Options o;
        o.urls = {dir(QStringLiteral("a")), dir(QStringLiteral("b")), dir(QStringLiteral("c"))};
        o.split = true;
        const auto tabs = Launch::plan(o);
        QCOMPARE(tabs.size(), 2);
        QCOMPARE(tabs[0], (Tab{{Pane{dir(QStringLiteral("a")), {}}, Pane{dir(QStringLiteral("b")), {}}}}));
        QCOMPARE(tabs[1], (Tab{{Pane{dir(QStringLiteral("c")), {}}, Pane{dir(QStringLiteral("c")), {}}}}));
    }

    void adminConvertsLocalOnly()
    {
        Launch::Options o;
        o.urls = {dir(QStringLiteral("a")), QUrl(QStringLiteral("sftp://host/srv")), dir(QStringLiteral("x.txt"))};
        o.admin = true;
        const auto tabs = Launch::plan(o);
        QCOMPARE(tabs.size(), 3);
        QCOMPARE(tabs[0].panes.first().folder.scheme(), QStringLiteral("admin"));
        QCOMPARE(tabs[0].panes.first().folder.path(), dir(QStringLiteral("a")).path());
        QCOMPARE(tabs[1].panes.first().folder, QUrl(QStringLiteral("sftp://host/srv")));
        QCOMPARE(tabs[2].panes.first().folder.scheme(), QStringLiteral("admin"));
        QCOMPARE(tabs[2].panes.first().select.first().scheme(), QStringLiteral("admin"));
    }

    void homePlanSplitAdmin()
    {
        const auto tabs = Launch::homePlan(dir(), true, true);
        QCOMPARE(tabs.size(), 1);
        QCOMPARE(tabs[0].panes.size(), 2);
        QCOMPARE(tabs[0].panes[1].folder.scheme(), QStringLiteral("admin"));
    }

    void emptyMeansHome()
    {
        QVERIFY(Launch::plan({}).isEmpty());
    }
};

QTEST_GUILESS_MAIN(LaunchTest)
#include "launchtest.moc"
