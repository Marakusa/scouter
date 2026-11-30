#include "filemanager1.h"
#include "launch.h"
#include "mainwindow.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KPropertiesDialog>
#include <KSharedConfig>
#include <KWindowSystem>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QWindow>

namespace
{
constexpr const char *DesktopId = "org.kde.scouter.desktop";

QList<QUrl> toUrls(const QStringList &uris)
{
    QList<QUrl> urls;
    for (const QString &s : uris) {
        const QUrl u = QUrl::fromUserInput(s, QString(), QUrl::AssumeLocalFile);
        if (u.isValid()) {
            urls << u;
        }
    }
    return urls;
}

void showWindow(const QList<Launch::Tab> &tabs, const QString &startUpId)
{
    if (tabs.isEmpty()) {
        return;
    }
    if (!startUpId.isEmpty() && KWindowSystem::isPlatformWayland()) {
        KWindowSystem::setCurrentXdgActivationToken(startUpId);
    }
    MainWindow *w = MainWindow::openWindow(tabs);
    if (w->windowHandle()) {
        KWindowSystem::activateWindow(w->windowHandle());
    }
}

QString xdgMimeDefault()
{
    QProcess p;
    p.start(QStringLiteral("xdg-mime"), {QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("inode/directory")});
    p.waitForFinished(3000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

void reloadBusConfig()
{
    // Make the bus daemon re-read service files so activation uses the new one.
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                                    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ReloadConfig"));
    QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
}

KConfigGroup stateGroup()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("DefaultFileManager"));
}

bool ensureDesktopFile()
{
    const QString id = QString::fromLatin1(DesktopId);
    if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id).isEmpty()) {
        return true;
    }
    // Not installed: a user-level launcher pointing at this binary.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    QDir().mkpath(dir);
    QFile f(dir + QLatin1Char('/') + id);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    const QString content = QStringLiteral(
                                "[Desktop Entry]\nType=Application\nName=Scouter\nGenericName=File Manager\nExec=%1 %u\nIcon=org.kde.scouter\n"
                                "Terminal=false\nCategories=Qt;KDE;System;FileTools;FileManager;\nMimeType=inode/directory;\nStartupWMClass=scouter\n"
                                "Actions=new-window;\n\n[Desktop Action new-window]\nName=New Window\nIcon=window-new\nExec=%1 --new-window\n")
                                .arg(QCoreApplication::applicationFilePath());
    f.write(content.toUtf8());
    return true;
}
}

// ---------------------------------------------------------------- FileManager1

FileManager1 *FileManager1::self()
{
    static auto *instance = new FileManager1(qApp);
    return instance;
}

FileManager1::FileManager1(QObject *parent)
    : QObject(parent)
{
}

bool FileManager1::claimName()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!m_exported) {
        m_exported = bus.registerObject(QString::fromLatin1(ObjectPath), this, QDBusConnection::ExportScriptableSlots);
    }
    const QString name = QString::fromLatin1(ServiceName);
    auto reply = bus.interface()->registerService(name, QDBusConnectionInterface::ReplaceExistingService, QDBusConnectionInterface::AllowReplacement);
    if (reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered) {
        return true;
    }
    // Someone else (e.g. a Dolphin daemon) holds it and won't hand it over: wait in the
    // queue so the name passes to Scouter as soon as that process exits.
    reply = bus.interface()->registerService(name, QDBusConnectionInterface::QueueService, QDBusConnectionInterface::AllowReplacement);
    return reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered;
}

void FileManager1::releaseName()
{
    QDBusConnection::sessionBus().interface()->unregisterService(QString::fromLatin1(ServiceName));
}

QString FileManager1::otherOwner() const
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    const QString owner = bus->serviceOwner(QString::fromLatin1(ServiceName)).value();
    if (owner.isEmpty() || owner == QDBusConnection::sessionBus().baseService()) {
        return {};
    }
    const uint pid = bus->servicePid(owner).value();
    QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
    const QString name = comm.open(QIODevice::ReadOnly) ? QString::fromUtf8(comm.readAll()).trimmed() : owner;
    return QStringLiteral("%1 (PID %2)").arg(name).arg(pid);
}

bool FileManager1::ownsName() const
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    return bus->serviceOwner(QString::fromLatin1(ServiceName)).value() == QDBusConnection::sessionBus().baseService();
}

void FileManager1::ShowFolders(const QStringList &uriList, const QString &startUpId)
{
    Launch::Options o;
    o.urls = toUrls(uriList);
    // Folders are shown as folders, even if a caller passes a file.
    QList<Launch::Tab> tabs;
    for (const QUrl &u : std::as_const(o.urls)) {
        tabs.append({{Launch::Pane{u.adjusted(QUrl::StripTrailingSlash), {}}}});
    }
    showWindow(tabs, startUpId);
}

void FileManager1::ShowItems(const QStringList &uriList, const QString &startUpId)
{
    Launch::Options o;
    o.urls = toUrls(uriList);
    o.select = true;
    showWindow(Launch::plan(o), startUpId);
}

void FileManager1::ShowItemProperties(const QStringList &uriList, const QString &startUpId)
{
    const QList<QUrl> urls = toUrls(uriList);
    if (urls.isEmpty()) {
        return;
    }
    if (!startUpId.isEmpty() && KWindowSystem::isPlatformWayland()) {
        KWindowSystem::setCurrentXdgActivationToken(startUpId);
    }
    KPropertiesDialog::showDialog(urls, nullptr, false);
}

// ---------------------------------------------------------------- DefaultFileManager

QString DefaultFileManager::serviceFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/dbus-1/services/org.freedesktop.FileManager1.service");
}

bool DefaultFileManager::isEnabled()
{
    QFile f(serviceFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    // Only a file Scouter wrote counts (the user may have pointed it at something else).
    return stateGroup().readEntry("Enabled", false) && QString::fromUtf8(f.readAll()).contains(QLatin1String("--daemon"));
}

bool DefaultFileManager::enable(QString *error)
{
    if (!ensureDesktopFile()) {
        if (error) *error = i18n("Could not write Scouter's launcher file.");
        return false;
    }
    KConfigGroup g = stateGroup();
    const QString previous = xdgMimeDefault();
    if (previous != QLatin1String(DesktopId)) {
        g.writeEntry("PreviousFolderHandler", previous);
    }
    if (QProcess::execute(QStringLiteral("xdg-mime"), {QStringLiteral("default"), QString::fromLatin1(DesktopId), QStringLiteral("inode/directory")}) != 0) {
        if (error) *error = i18n("Could not set Scouter as the folder handler (xdg-mime failed).");
        return false;
    }
    const QString path = serviceFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = i18n("Could not write %1.", path);
        return false;
    }
    f.write(QStringLiteral("[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=%1 --daemon\n")
                .arg(QCoreApplication::applicationFilePath())
                .toUtf8());
    f.close();
    g.writeEntry("Enabled", true);
    g.sync();
    reloadBusConfig();
    FileManager1::self()->claimName();
    const QString other = FileManager1::self()->otherOwner();
    if (!other.isEmpty() && error) {
        // Enabled, but another running file manager still answers until it exits.
        *error = i18n("Scouter is now the default, but %1 is still running and answers “Show in folder” requests until it quits. "
                      "Scouter takes over automatically when it does.",
                      other);
    }
    return true;
}

bool DefaultFileManager::disable(QString *error)
{
    KConfigGroup g = stateGroup();
    QString previous = g.readEntry("PreviousFolderHandler", QString());
    if (previous.isEmpty() || previous == QLatin1String(DesktopId)) {
        previous = QStringLiteral("org.kde.dolphin.desktop");
    }
    bool ok = true;
    if (xdgMimeDefault() == QLatin1String(DesktopId)
        && QProcess::execute(QStringLiteral("xdg-mime"), {QStringLiteral("default"), previous, QStringLiteral("inode/directory")}) != 0) {
        if (error) *error = i18n("Could not restore %1 as the folder handler (xdg-mime failed).", previous);
        ok = false;
    }
    QFile::remove(serviceFilePath());
    g.writeEntry("Enabled", false);
    g.sync();
    reloadBusConfig();
    FileManager1::self()->releaseName();
    return ok;
}
