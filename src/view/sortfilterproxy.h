#pragma once

#include <KDirSortFilterProxyModel>

// KDirSortFilterProxyModel plus a live name filter and Finder-style grouping
// (KCategorizedView reads the category roles).
class SortFilterProxy : public KDirSortFilterProxyModel
{
    Q_OBJECT
public:
    enum class GroupBy { None, Kind, DateModified, Size, Name, Tags };
    Q_ENUM(GroupBy)

    explicit SortFilterProxy(QObject *parent = nullptr);

    void setFilterText(const QString &text);
    QString filterText() const { return m_filter; }

    void setGroupBy(GroupBy g);
    GroupBy groupBy() const { return m_groupBy; }

    QVariant data(const QModelIndex &index, int role) const override;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    int compareCategories(const QModelIndex &left, const QModelIndex &right) const override;

private:
    QString categoryFor(const QModelIndex &sourceIndex, qint64 *sortKey) const;

    QString m_filter;
    GroupBy m_groupBy = GroupBy::None;
};
