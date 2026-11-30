#include "sortfilterproxy.h"
#include "ops/tags.h"

#include <KDirModel>
#include <KFileItem>
#include <KLocalizedString>

#include <QDate>
#include <QRegularExpression>
#include <QMimeDatabase>

SortFilterProxy::SortFilterProxy(QObject *parent)
    : KDirSortFilterProxyModel(parent)
{
    setSortFoldersFirst(true);
    setDynamicSortFilter(true);
}

void SortFilterProxy::setFilterText(const QString &text)
{
    if (m_filter == text) {
        return;
    }
    m_filter = text;
    invalidateFilter();
}

void SortFilterProxy::setGroupBy(GroupBy g)
{
    m_groupBy = g;
    setCategorizedModel(g != GroupBy::None);
    invalidate();
}

bool SortFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_filter.isEmpty()) {
        return KDirSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent);
    }
    const QModelIndex idx = sourceModel()->index(sourceRow, KDirModel::Name, sourceParent);
    // Only filter the top level, so expanded folders in list view still show children.
    if (sourceParent.isValid()) {
        return true;
    }
    const QString name = idx.data(Qt::DisplayRole).toString();
    if (m_filter.contains(QLatin1Char('*')) || m_filter.contains(QLatin1Char('?'))) {
        const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(m_filter),
                                    QRegularExpression::CaseInsensitiveOption);
        return re.match(name).hasMatch();
    }
    return name.contains(m_filter, Qt::CaseInsensitive);
}

QString SortFilterProxy::categoryFor(const QModelIndex &sourceIndex, qint64 *sortKey) const
{
    const KFileItem item = sourceIndex.data(KDirModel::FileItemRole).value<KFileItem>();
    *sortKey = 0;
    switch (m_groupBy) {
    case GroupBy::Kind: {
        if (item.isDir()) {
            *sortKey = 0;
            return i18n("Folders");
        }
        const QString comment = item.mimeComment();
        *sortKey = 1;
        return comment.isEmpty() ? i18n("Other") : comment;
    }
    case GroupBy::DateModified: {
        const QDate d = item.time(KFileItem::ModificationTime).date();
        const QDate today = QDate::currentDate();
        const qint64 days = d.daysTo(today);
        if (days <= 0) { *sortKey = 0; return i18n("Today"); }
        if (days == 1) { *sortKey = 1; return i18n("Yesterday"); }
        if (days < 7) { *sortKey = 2; return i18n("Previous 7 Days"); }
        if (days < 30) { *sortKey = 3; return i18n("Previous 30 Days"); }
        if (d.year() == today.year()) { *sortKey = 100 - d.month(); return QLocale().standaloneMonthName(d.month()); }
        *sortKey = 1000 + (today.year() - d.year());
        return QString::number(d.year());
    }
    case GroupBy::Size: {
        if (item.isDir()) { *sortKey = 0; return i18n("Folders"); }
        const auto s = item.size();
        if (s < 100 * 1024) { *sortKey = 5; return i18n("Tiny (under 100 KB)"); }
        if (s < 1024 * 1024) { *sortKey = 4; return i18n("Small (100 KB – 1 MB)"); }
        if (s < 100ll * 1024 * 1024) { *sortKey = 3; return i18n("Medium (1 – 100 MB)"); }
        if (s < 1024ll * 1024 * 1024) { *sortKey = 2; return i18n("Large (100 MB – 1 GB)"); }
        *sortKey = 1;
        return i18n("Huge (over 1 GB)");
    }
    case GroupBy::Name: {
        const QString name = item.text();
        const QChar c = name.isEmpty() ? QLatin1Char('#') : name.at(0).toUpper();
        *sortKey = c.isLetter() ? c.unicode() : 0;
        return c.isLetter() ? QString(c) : QStringLiteral("#");
    }
    case GroupBy::Tags: {
        const QStringList tags = Tags::tagsFor(item);
        if (tags.isEmpty()) { *sortKey = 1 << 20; return i18n("No Tags"); }
        *sortKey = 0;
        return tags.constFirst();
    }
    case GroupBy::None:
        break;
    }
    return {};
}

QVariant SortFilterProxy::data(const QModelIndex &index, int role) const
{
    if (role == KCategorizedSortFilterProxyModel::CategoryDisplayRole || role == KCategorizedSortFilterProxyModel::CategorySortRole) {
        if (m_groupBy == GroupBy::None) {
            return QString();
        }
        qint64 key = 0;
        const QString cat = categoryFor(mapToSource(index.siblingAtColumn(0)), &key);
        if (role == KCategorizedSortFilterProxyModel::CategoryDisplayRole) {
            return cat;
        }
        return key;
    }
    return KDirSortFilterProxyModel::data(index, role);
}

int SortFilterProxy::compareCategories(const QModelIndex &left, const QModelIndex &right) const
{
    qint64 kl = 0;
    qint64 kr = 0;
    const QString cl = categoryFor(left.siblingAtColumn(0), &kl);
    const QString cr = categoryFor(right.siblingAtColumn(0), &kr);
    if (kl != kr) {
        return kl < kr ? -1 : 1;
    }
    return QString::localeAwareCompare(cl, cr);
}
