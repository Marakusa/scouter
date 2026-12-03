#include "dbus/filemanager1.h"
#include "launch.h"
#include "mainwindow.h"

#include <KAboutData>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedString>
#include <KMainWindow>
#include <KMessageBox>
#include <KProtocolInfo>
#include <KWindowSystem>

#include <QWindow>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QIcon>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <unistd.h>

namespace
{
// Same options as Dolphin (see `dolphin --help`).
struct Cli {
    QCommandLineOption select{QStringLiteral("select"), i18n("The files and folders passed as arguments will be selected.")};
    QCommandLineOption split{QStringLiteral("split"), i18n("Scouter will get started with a split view.")};
    QCommandLineOption newWindow{QStringLiteral("new-window"), i18n("Scouter will explicitly open in a new window.")};
    QCommandLineOption admin{{QStringLiteral("sudo"), QStringLiteral("admin")}, i18n("Set up Scouter for administrative tasks.")};
    QCommandLineOption daemon{QStringLiteral("daemon"), i18n("Start Scouter in the background, serving the org.freedesktop.FileManager1 D-Bus interface.")};
    QCommandLineOption setDefault{QStringLiteral("set-default-file-manager"), i18n("Make Scouter the default file manager, then exit.")};
    QCommandLineOption unsetDefault{QStringLiteral("unset-default-file-manager"),
                                    i18n("Stop using Scouter as the default file manager (restores the previous one), then exit.")};

    void addTo(QCommandLineParser &p) const
    {
        p.addOptions({select, split, newWindow, admin, daemon, setDefault, unsetDefault});
        p.addPositionalArgument(QStringLiteral("urls"), i18n("Folders or files to open"), QStringLiteral("[urls…]"));
    }
};

QList<Launch::Tab> tabsFor(const QCommandLineParser &p, const Cli &cli, const QString &cwd)
{
    Launch::Options o;
    for (const QString &a : p.positionalArguments()) {
        o.urls << QUrl::fromUserInput(a, cwd, QUrl::AssumeLocalFile);
    }
    o.select = p.isSet(cli.select);
    o.split = p.isSet(cli.split);
    o.admin = p.isSet(cli.admin);
    QList<Launch::Tab> tabs = Launch::plan(o);
    if (tabs.isEmpty() && (o.split || o.admin)) {
        tabs = Launch::homePlan(MainWindow::homeUrl(), o.split, o.admin);
    }
    return tabs; // empty = home folder
}

void guideAdmin(QWidget *parent)
{
    if (!KProtocolInfo::isKnownProtocol(QStringLiteral("admin"))) {
        KMessageBox::information(parent,
                                 i18n("Administrator mode needs the kio-admin package. Install it and start Scouter with --admin again."),
                                 i18n("Administrator Mode"));
    }
}

void enterDaemonMode()
{
    // Stay alive with no windows so the D-Bus interface keeps answering.
    QApplication::setQuitOnLastWindowClosed(false);
    FileManager1::self()->claimName();
}
}

int main(int argc, char **argv)
{
    // Like Dolphin: refuse to run as root through sudo/kdesu (the session's D-Bus,
    // config and files would end up owned by root). --admin uses kio-admin instead.
    if (::geteuid() == 0 && (qEnvironmentVariableIsSet("SUDO_USER") || qEnvironmentVariableIsSet("KDESU_USER"))) {
        std::fprintf(stderr,
                     "Running Scouter with sudo is not supported: it would mix root-owned files into your session.\n"
                     "Run \"scouter --sudo\" (or --admin) instead; it asks for authentication when needed.\n");
        return EXIT_FAILURE;
    }

    KIconTheme::initTheme();
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("scouter");

    KAboutData about(QStringLiteral("scouter"),
                     i18n("Scouter"),
                     QStringLiteral("0.1.0"),
                     i18n("A Finder-style file manager for KDE Plasma"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026"));
    about.setDesktopFileName(QStringLiteral("org.kde.scouter"));
    const QIcon appIcon = QIcon::fromTheme(QStringLiteral("org.kde.scouter"), QIcon(QStringLiteral(":/icons/org.kde.scouter.png")));
    about.setProgramLogo(appIcon);
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(appIcon);

    const Cli cli;
    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    cli.addTo(parser);
    parser.process(app);
    about.processCommandLine(&parser);

    // One-shot switches for scripts (installers): handled here, before KDBusService,
    // so they are never forwarded to a running Scouter.
    if (parser.isSet(cli.setDefault) || parser.isSet(cli.unsetDefault)) {
        QString message;
        const bool ok = parser.isSet(cli.setDefault) ? DefaultFileManager::enable(&message) : DefaultFileManager::disable(&message);
        if (!message.isEmpty()) {
            std::fprintf(stderr, "scouter: %s\n", qPrintable(message));
        }
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    // A second `scouter …` hands its arguments to this process and exits.
    KDBusService service(KDBusService::Unique);
    QObject::connect(&service, &KDBusService::activateRequested, &app, [&cli](const QStringList &arguments, const QString &cwd) {
        QCommandLineParser p;
        cli.addTo(p);
        p.parse(arguments);
        if (p.isSet(cli.daemon)) {
            enterDaemonMode();
            return;
        }
        // Every launch opens a window (one tab per folder), like a new Finder window.
        MainWindow *w = MainWindow::openWindow(tabsFor(p, cli, cwd));
        // KDBusService has already applied the caller's activation token, if any.
        if (w->windowHandle()) {
            KWindowSystem::activateWindow(w->windowHandle());
        }
        if (p.isSet(cli.admin)) {
            guideAdmin(w);
        }
    });

    // Opted in as the default file manager: answer "Show in folder" requests.
    if (DefaultFileManager::isEnabled()) {
        FileManager1::self()->claimName();
    }

    if (parser.isSet(cli.daemon)) {
        enterDaemonMode();
        return app.exec();
    }

    if (app.isSessionRestored()) {
        // Logged back in: reopen the windows, tabs, splits and folders of last session.
        kRestoreMainWindows<MainWindow>();
        if (!QApplication::topLevelWidgets().isEmpty()) {
            return app.exec();
        }
    }

    MainWindow *w = MainWindow::openWindow(tabsFor(parser, cli, QDir::currentPath()));
    if (parser.isSet(cli.admin)) {
        QTimer::singleShot(0, w, [w]() {
            guideAdmin(w);
        });
    }
    return app.exec();
}
