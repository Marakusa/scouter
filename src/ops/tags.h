#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class KFileItem;

// Finder-style colour tags stored as KDE/Baloo user tags (xattr user.xdg.tags), so
// Dolphin and the tags:/ KIO worker see the same tags.
class Tags : public QObject
{
    Q_OBJECT
public:
    static Tags *self();
    static QStringList tagsFor(const KFileItem &item);
    static QStringList tagsFor(const QString &localPath);
    static void setTags(const QString &localPath, const QStringList &tags);
    // Adds the tag to all items, or removes it if every item already has it.
    static void toggleTag(const QList<QUrl> &urls, const QString &tag);
    static void invalidate(const QString &localPath);

Q_SIGNALS:
    void tagsChanged(const QList<QUrl> &urls);

private:
    using QObject::QObject;
};
