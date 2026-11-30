#pragma once

#include <QObject>
#include <QStringList>

// org.freedesktop.FileManager1: how other apps ("Show in folder" in Firefox, Chrome,
// Telegram…) ask the desktop's file manager to show folders, items or properties.
// Scouter only claims the bus name when the user made it the default file manager
// (see DefaultFileManager) or when started with --daemon.
class FileManager1 : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    static FileManager1 *self();
    static constexpr const char *ServiceName = "org.freedesktop.FileManager1";
    static constexpr const char *ObjectPath = "/org/freedesktop/FileManager1";

    // Exports the object and requests the bus name. Returns true if Scouter owns it.
    bool claimName();
    void releaseName();
    bool ownsName() const;
    // Another process holding the name, as "name (PID n)", or empty.
    QString otherOwner() const;

public Q_SLOTS:
    Q_SCRIPTABLE void ShowFolders(const QStringList &uriList, const QString &startUpId);
    Q_SCRIPTABLE void ShowItems(const QStringList &uriList, const QString &startUpId);
    Q_SCRIPTABLE void ShowItemProperties(const QStringList &uriList, const QString &startUpId);

private:
    explicit FileManager1(QObject *parent = nullptr);
    bool m_exported = false;
};

// Opt-in "default file manager" switch: inode/directory handler plus a user D-Bus
// service file that makes org.freedesktop.FileManager1 activate Scouter instead of
// Dolphin. Disabling restores the previous folder handler and removes the file.
namespace DefaultFileManager
{
QString serviceFilePath();
bool isEnabled();
bool enable(QString *error = nullptr);
bool disable(QString *error = nullptr);
}
