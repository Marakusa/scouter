#pragma once

#include <QList>
#include <QUrl>

// Turns command-line / D-Bus requests into the tabs a window should open. Pure logic
// (only touches the file system to tell files from folders), so it is unit-tested.
namespace Launch
{
struct Pane {
    QUrl folder;
    QList<QUrl> select; // items to select once the folder is listed
    bool operator==(const Pane &o) const { return folder == o.folder && select == o.select; }
};

struct Tab {
    QList<Pane> panes; // 1, or 2 for a split view
    bool operator==(const Tab &o) const { return panes == o.panes; }
};

struct Options {
    QList<QUrl> urls;
    bool select = false; // --select: open each item's folder with the item selected
    bool split = false; // --split: start with split views
    bool admin = false; // --admin/--sudo: local folders through kio-admin
};

// Parent folder of a URL (file:///a/b.txt -> file:///a).
QUrl parentOf(const QUrl &url);

// file: <-> admin: (kio-admin) for local paths; other URLs are returned unchanged.
QUrl toAdmin(const QUrl &url);

// Tabs for one window. Files (local paths that exist and are not folders) always open
// their folder with the file selected, like --select does for every argument. Items
// sharing a folder are grouped into one tab. With split, consecutive folders are paired
// into split tabs and an odd one out is shown on both sides (as Dolphin does). An empty
// list means "open the home folder"; split/admin are still applied to it by the caller.
QList<Tab> plan(const Options &options);

// Tabs for a split/admin start with no URLs: the given home folder.
QList<Tab> homePlan(const QUrl &home, bool split, bool admin);
}
