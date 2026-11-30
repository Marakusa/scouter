#include "launch.h"

#include <QFileInfo>

#include <algorithm>

namespace Launch
{
QUrl parentOf(const QUrl &url)
{
    return url.adjusted(QUrl::StripTrailingSlash).adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
}

QUrl toAdmin(const QUrl &url)
{
    if (!url.isLocalFile()) {
        return url;
    }
    QUrl u = url;
    u.setScheme(QStringLiteral("admin"));
    return u;
}

static bool isLocalNonFolder(const QUrl &url)
{
    if (!url.isLocalFile()) {
        return false;
    }
    const QFileInfo fi(url.toLocalFile());
    return fi.exists() && !fi.isDir();
}

static QList<Tab> pairUp(const QList<Pane> &panes, bool split)
{
    QList<Tab> tabs;
    if (!split) {
        for (const Pane &p : panes) {
            tabs.append({{p}});
        }
        return tabs;
    }
    for (int i = 0; i < panes.size(); i += 2) {
        if (i + 1 < panes.size()) {
            tabs.append({{panes[i], panes[i + 1]}});
        } else {
            // Odd one out: the same folder on both sides (no selection on the right).
            tabs.append({{panes[i], Pane{panes[i].folder, {}}}});
        }
    }
    return tabs;
}

QList<Tab> plan(const Options &options)
{
    QList<Pane> panes;
    for (const QUrl &raw : options.urls) {
        if (!raw.isValid() || raw.isEmpty()) {
            continue;
        }
        const QUrl url = raw.adjusted(QUrl::NormalizePathSegments);
        const bool selectIt = options.select || isLocalNonFolder(url);
        QUrl folder = selectIt ? parentOf(url) : url.adjusted(QUrl::StripTrailingSlash);
        if (folder.path().isEmpty() && !folder.scheme().isEmpty()) {
            folder.setPath(QStringLiteral("/"));
        }
        QUrl item = url.adjusted(QUrl::StripTrailingSlash);
        if (options.admin) {
            folder = toAdmin(folder);
            item = toAdmin(item);
        }
        if (selectIt) {
            // Group items of the same folder into one pane.
            auto it = std::find_if(panes.begin(), panes.end(), [&](const Pane &p) {
                return p.folder == folder && !p.select.isEmpty();
            });
            if (it != panes.end()) {
                it->select.append(item);
                continue;
            }
            panes.append({folder, {item}});
        } else {
            panes.append({folder, {}});
        }
    }
    return pairUp(panes, options.split);
}

QList<Tab> homePlan(const QUrl &home, bool split, bool admin)
{
    const QUrl folder = admin ? toAdmin(home) : home;
    return pairUp({Pane{folder, {}}}, split);
}
}
