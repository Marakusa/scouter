#pragma once

#include <QPersistentModelIndex>
#include <QStyledItemDelegate>

#include <functional>

class QAbstractItemView;

// Finder look for file items: icon on a rounded "plate" when selected, blue name pill,
// colour tag dots, two-line names with middle elision. Also used in list mode to add
// tag dots behind the name.
class FileItemDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    enum class Mode { Icons, List, Strip };

    FileItemDelegate(QAbstractItemView *view, Mode mode);

    void setIconSize(int size) { m_iconSize = size; }
    int iconSize() const { return m_iconSize; }
    QSize cellSize() const;
    // Whether a point in an item's cell is on its name (not its icon): a slow second
    // click there renames, as in Finder/Dolphin. Never in the Gallery strip (no names).
    bool isOnName(const QRect &cell, const QPoint &pos) const;

    // Rename handler: called with (index, newName) when inline editing commits.
    void setRenameHandler(std::function<void(const QModelIndex &, const QString &)> handler) { m_rename = std::move(handler); }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    void paintIcons(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void paintListName(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    QRect iconRect(const QRect &cell) const;
    QStringList wrapName(const QString &name, const QFontMetrics &fm, int width, int maxLines) const;

    bool isEditing(const QModelIndex &index) const
    {
        return m_editing.isValid() && index.row() == m_editing.row() && index.parent() == m_editing.parent();
    }

    QAbstractItemView *m_view;
    mutable QPersistentModelIndex m_editing; // item whose name is being renamed
    Mode m_mode;
    int m_iconSize = 64;
    std::function<void(const QModelIndex &, const QString &)> m_rename;
};
