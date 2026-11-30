#include "tags.h"

#include <KFileItem>
#include <KFileMetaData/UserMetaData>

#include <QCache>
#include <QCoreApplication>

namespace
{
QCache<QString, QStringList> &cache()
{
    static QCache<QString, QStringList> c(20000);
    return c;
}
}

Tags *Tags::self()
{
    static Tags *t = new Tags(QCoreApplication::instance());
    return t;
}

QStringList Tags::tagsFor(const KFileItem &item)
{
    if (item.isNull()) {
        return {};
    }
    const QUrl local = item.mostLocalUrl();
    if (!local.isLocalFile()) {
        return {};
    }
    return tagsFor(local.toLocalFile());
}

QStringList Tags::tagsFor(const QString &path)
{
    if (QStringList *cached = cache().object(path)) {
        return *cached;
    }
    KFileMetaData::UserMetaData md(path);
    QStringList tags = md.isSupported() ? md.tags() : QStringList();
    cache().insert(path, new QStringList(tags));
    return tags;
}

void Tags::setTags(const QString &path, const QStringList &tags)
{
    KFileMetaData::UserMetaData md(path);
    md.setTags(tags);
    invalidate(path);
}

void Tags::invalidate(const QString &path)
{
    cache().remove(path);
}

void Tags::toggleTag(const QList<QUrl> &urls, const QString &tag)
{
    bool allHave = true;
    for (const QUrl &u : urls) {
        if (u.isLocalFile() && !tagsFor(u.toLocalFile()).contains(tag)) {
            allHave = false;
            break;
        }
    }
    for (const QUrl &u : urls) {
        if (!u.isLocalFile()) {
            continue;
        }
        QStringList tags = tagsFor(u.toLocalFile());
        if (allHave) {
            tags.removeAll(tag);
        } else if (!tags.contains(tag)) {
            tags.append(tag);
        }
        setTags(u.toLocalFile(), tags);
    }
    Q_EMIT self()->tagsChanged(urls);
}
