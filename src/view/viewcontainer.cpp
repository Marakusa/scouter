#include "viewcontainer.h"
#include "fileitemdelegate.h"
#include "ops/tags.h"
#include "panels/previewpane.h"
#include "theme/theme.h"

#include <KConfigGroup>
#include <KDirLister>
#include <KDirModel>
#include <KFilePreviewGenerator>
#include <KIO/CopyJob>
#include <KIO/DropJob>
#include <KIO/FileSystemFreeSpaceJob>
#include <KIO/FileUndoManager>
#include <KIO/Global>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KIO/RenameFileDialog>
#include <KJobUiDelegate>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KMessageWidget>
#include <KProtocolInfo>
#include <KSharedConfig>

#include <QApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace
{
const int s_iconZoom[] = {16, 24, 32, 48, 64, 80, 96, 128, 160, 192, 256};
const int s_listZoom[] = {16, 16, 22, 22, 22, 32, 32, 48, 48, 64, 64};
constexpr int s_zoomCount = sizeof(s_iconZoom) / sizeof(int);

KSharedConfig::Ptr viewPropsConfig()
{
    static KSharedConfig::Ptr cfg = KSharedConfig::openConfig(QStringLiteral("scouterviewpropsrc"), KConfig::SimpleConfig, QStandardPaths::AppDataLocation);
    return cfg;
}

bool rememberPerFolder()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("General")).readEntry("ViewPropsPerFolder", true);
}

void readProps(const KConfigGroup &g, ViewProps &p)
{
    p.mode = g.readEntry("Mode", p.mode);
    p.iconSize = g.readEntry("IconSize", p.iconSize);
    p.listIconSize = g.readEntry("ListIconSize", p.listIconSize);
    p.sortColumn = g.readEntry("SortColumn", p.sortColumn);
    p.sortOrder = Qt::SortOrder(g.readEntry("SortOrder", int(p.sortOrder)));
    p.groupBy = g.readEntry("GroupBy", p.groupBy);
    p.previews = g.readEntry("Previews", p.previews);
    p.hidden = g.readEntry("Hidden", p.hidden);
    p.foldersFirst = g.readEntry("FoldersFirst", p.foldersFirst);
}

void writeProps(KConfigGroup g, const ViewProps &p)
{
    g.writeEntry("Mode", p.mode);
    g.writeEntry("IconSize", p.iconSize);
    g.writeEntry("ListIconSize", p.listIconSize);
    g.writeEntry("SortColumn", p.sortColumn);
    g.writeEntry("SortOrder", int(p.sortOrder));
    g.writeEntry("GroupBy", p.groupBy);
    g.writeEntry("Previews", p.previews);
    g.writeEntry("Hidden", p.hidden);
    g.writeEntry("FoldersFirst", p.foldersFirst);
}
} // namespace

ViewContainer::ViewContainer(const QUrl &url, QWidget *parent)
    : QWidget(parent)
{
    m_model = new KDirModel(this);
    m_model->dirLister()->setAutoErrorHandlingEnabled(false);
    m_model->dirLister()->setDelayedMimeTypes(true);
    m_proxy = new SortFilterProxy(this);
    m_proxy->setSourceModel(m_model);
    m_selection = new QItemSelectionModel(m_proxy, this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_message = new KMessageWidget(this);
    m_message->setCloseButtonVisible(true);
    m_message->setWordWrap(true);
    m_message->hide();
    layout->addWidget(m_message);

    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("ScouterStack"));
    layout->addWidget(m_stack, 1);

    // Icons
    m_iconView = new IconView(this, m_stack);
    m_iconDelegate = new FileItemDelegate(m_iconView, FileItemDelegate::Mode::Icons);
    m_iconView->setItemDelegate(m_iconDelegate);
    setupView(m_iconView);

    // List
    m_detailsView = new DetailsView(this, m_stack);
    m_listDelegate = new FileItemDelegate(m_detailsView, FileItemDelegate::Mode::List);
    m_detailsView->setItemDelegate(m_listDelegate);
    setupView(m_detailsView);
    QHeaderView *hdr = m_detailsView->header();
    hdr->setSectionHidden(KDirModel::Permissions, true);
    hdr->setSectionHidden(KDirModel::Owner, true);
    hdr->setSectionHidden(KDirModel::Group, true);
    hdr->moveSection(hdr->visualIndex(KDirModel::ModifiedTime), 1);
    hdr->moveSection(hdr->visualIndex(KDirModel::Size), 2);
    hdr->moveSection(hdr->visualIndex(KDirModel::Type), 3);
    hdr->resizeSection(KDirModel::Name, 340);
    hdr->resizeSection(KDirModel::ModifiedTime, 180);
    hdr->resizeSection(KDirModel::Size, 90);
    hdr->setSectionResizeMode(KDirModel::Type, QHeaderView::Stretch);
    {
        const KConfigGroup lg(KSharedConfig::openConfig(), QStringLiteral("ListView"));
        for (int c = KDirModel::Size; c < KDirModel::ColumnCount; ++c) {
            const bool def = c == KDirModel::Size || c == KDirModel::ModifiedTime || c == KDirModel::Type;
            hdr->setSectionHidden(c, !lg.readEntry(QStringLiteral("Column%1").arg(c), def));
        }
    }
    connect(hdr, &QHeaderView::sortIndicatorChanged, this, [this](int col, Qt::SortOrder order) {
        if (col != m_props.sortColumn || order != m_props.sortOrder) {
            setSort(col, order);
        }
    });

    // Columns
    m_columnsView = new ColumnsView(this, m_stack);
    m_columnDelegate = new FileItemDelegate(m_columnsView, FileItemDelegate::Mode::List);
    m_columnDelegate->setIconSize(16);
    m_columnsView->setColumnDelegate(m_columnDelegate);
    m_columnPreview = new PreviewPane(PreviewPane::Style::Column);
    m_columnsView->setPreviewWidget(m_columnPreview);
    setupView(m_columnsView);

    // Gallery
    m_gallery = new QWidget(m_stack);
    auto *gl = new QVBoxLayout(m_gallery);
    gl->setContentsMargins(0, 0, 0, 0);
    gl->setSpacing(0);
    m_galleryPreview = new PreviewPane(PreviewPane::Style::Gallery, m_gallery);
    m_strip = new StripView(this, m_gallery);
    m_stripDelegate = new FileItemDelegate(m_strip, FileItemDelegate::Mode::Strip);
    m_stripDelegate->setIconSize(72);
    m_strip->setIconSize(QSize(72, 72));
    m_strip->setItemDelegate(m_stripDelegate);
    m_strip->setFixedHeight(m_stripDelegate->cellSize().height() + 22);
    setupView(m_strip);
    gl->addWidget(m_galleryPreview, 1);
    gl->addWidget(m_strip);

    m_stack->addWidget(m_iconView);
    m_stack->addWidget(m_detailsView);
    m_stack->addWidget(m_columnsView);
    m_stack->addWidget(m_gallery);


    // Filter bar (Ctrl+I)
    m_filterBar = new QWidget(this);
    auto *fl = new QHBoxLayout(m_filterBar);
    fl->setContentsMargins(10, 6, 10, 6);
    m_filter = new QLineEdit(m_filterBar);
    m_filter->setObjectName(QStringLiteral("ScouterFilter"));
    m_filter->setPlaceholderText(i18n("Filter…"));
    m_filter->setClearButtonEnabled(true);
    m_filter->installEventFilter(this);
    fl->addWidget(m_filter);
    m_filterBar->hide();
    layout->addWidget(m_filterBar);
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setFilterText(text);
        Q_EMIT statusChanged();
    });

    // Rename delegates
    auto rename = [this](const QModelIndex &idx, const QString &name) {
        renameIndex(idx, name);
    };
    m_iconDelegate->setRenameHandler(rename);
    m_listDelegate->setRenameHandler(rename);
    m_columnDelegate->setRenameHandler(rename);
    m_columnDelegate->setRenameHandler(rename);

    // Model signals
    KDirLister *lister = m_model->dirLister();
    connect(lister, &KCoreDirLister::completed, this, [this]() {
        if (!m_pendingSelect.isEmpty()) {
            selectUrls(m_pendingSelect, m_pendingRename);
        } else if (!m_selectAfterUp.isEmpty()) {
            selectUrls({m_selectAfterUp});
        }
        m_selectAfterUp.clear();
        updateFreeSpace();
        Q_EMIT statusChanged();
    });
    connect(lister, &KCoreDirLister::itemsAdded, this, [this]() {
        if (!m_pendingSelect.isEmpty()) {
            selectUrls(m_pendingSelect, m_pendingRename);
        }
        Q_EMIT statusChanged();
    });
    connect(lister, &KCoreDirLister::itemsDeleted, this, &ViewContainer::statusChanged);
    connect(lister, &KCoreDirLister::jobError, this, [this](KIO::Job *job) {
        showError(job->errorString());
    });
    connect(lister, &KCoreDirLister::redirection, this, [this](const QUrl &oldUrl, const QUrl &newUrl) {
        if (oldUrl.matches(m_url, QUrl::StripTrailingSlash)) {
            m_url = newUrl;
            if (m_historyIndex >= 0) {
                m_history[m_historyIndex] = newUrl;
            }
            Q_EMIT urlChanged(m_url);
        }
    });
    connect(m_selection, &QItemSelectionModel::selectionChanged, this, [this]() {
        const KFileItemList items = selectedItems();
        if (mode() == Mode::Gallery) {
            m_galleryPreview->setItems(items.isEmpty() ? KFileItemList() : KFileItemList{items.constLast()});
        }
        Q_EMIT selectionChanged();
        Q_EMIT statusChanged();
    });
    connect(m_selection, &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &current) {
        if (mode() == Mode::Gallery && current.isValid()) {
            m_galleryPreview->setItems({itemForIndex(current)});
        }
    });
    connect(Tags::self(), &Tags::tagsChanged, this, [this]() {
        currentView()->viewport()->update();
    });
    connect(Theme::self(), &Theme::changed, this, &ViewContainer::applyTheme);
    applyTheme();

    setUrl(url);
}

ViewContainer::~ViewContainer() = default;

void ViewContainer::applyTheme()
{
    const Theme *t = Theme::self();
    for (QWidget *w : {static_cast<QWidget *>(m_iconView), static_cast<QWidget *>(m_detailsView), static_cast<QWidget *>(m_columnsView),
                       static_cast<QWidget *>(m_strip), m_gallery, m_filterBar}) {
        QPalette pal = w->palette();
        pal.setColor(QPalette::Base, t->windowBg());
        pal.setColor(QPalette::Window, t->windowBg());
        pal.setColor(QPalette::Text, t->text());
        pal.setColor(QPalette::WindowText, t->text());
        pal.setColor(QPalette::Highlight, t->accent());
        pal.setColor(QPalette::HighlightedText, Qt::white);
        pal.setColor(QPalette::AlternateBase, t->windowBg());
        w->setPalette(pal);
        w->setAutoFillBackground(true);
    }
    m_detailsView->setStyleSheet(QStringLiteral(
        "QTreeView::item, QTreeView::item:selected, QTreeView::item:hover, QTreeView::item:selected:active,"
        "QTreeView::branch:selected, QTreeView::branch:hover { background: transparent; border: none; }"));
    m_iconView->viewport()->update();
}

void ViewContainer::setupView(QAbstractItemView *view)
{
    view->setModel(m_proxy);
    view->setSelectionModel(m_selection);
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view, &QAbstractItemView::activated, this, &ViewContainer::onActivated);
    connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &pos) {
        onContextMenu(view, pos);
    });
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
}

QAbstractItemView *ViewContainer::currentView() const
{
    switch (mode()) {
    case Mode::Icons:
        return m_iconView;
    case Mode::List:
        return m_detailsView;
    case Mode::Columns:
        return m_columnsView;
    case Mode::Gallery:
        return m_strip;
    }
    return m_iconView;
}

QWidget *ViewContainer::backdropSource() const
{
    return m_stack;
}

void ViewContainer::focusView()
{
    currentView()->setFocus();
}

// ------------------------------------------------------------------ navigation

void ViewContainer::setUrl(const QUrl &url, bool addToHistory)
{
    if (!url.isValid()) {
        return;
    }
    if (m_url.isValid() && !m_url.matches(url, QUrl::StripTrailingSlash)) {
        saveProps();
    }
    m_message->hide();
    m_url = url;
    if (addToHistory) {
        while (m_history.size() > m_historyIndex + 1) {
            m_history.removeLast();
        }
        if (m_history.isEmpty() || !m_history.constLast().matches(url, QUrl::StripTrailingSlash)) {
            m_history.append(url);
        }
        m_historyIndex = m_history.size() - 1;
    }
    m_filter->clear();
    loadProps();
    applyProps();
    m_model->dirLister()->openUrl(url, KDirLister::NoFlags);
    m_iconView->scrollToTopInset();
    m_detailsView->scrollToTopInset();
    m_freeSpace = -1;
    Q_EMIT urlChanged(url);
    Q_EMIT historyChanged();
    Q_EMIT statusChanged();
}

void ViewContainer::reload()
{
    m_model->dirLister()->updateDirectory(m_url);
    if (m_previewGenerator) {
        m_previewGenerator->updateIcons();
    }
}

void ViewContainer::goBack()
{
    if (!canGoBack()) {
        return;
    }
    m_selectAfterUp = m_url;
    --m_historyIndex;
    setUrl(m_history[m_historyIndex], false);
}

void ViewContainer::goForward()
{
    if (!canGoForward()) {
        return;
    }
    ++m_historyIndex;
    setUrl(m_history[m_historyIndex], false);
}

void ViewContainer::goUp()
{
    const QUrl up = KIO::upUrl(m_url);
    if (up.isValid() && !up.matches(m_url, QUrl::StripTrailingSlash)) {
        m_selectAfterUp = m_url;
        setUrl(up);
    }
}

QList<QUrl> ViewContainer::backHistory() const
{
    return m_history.mid(0, std::max(0, m_historyIndex));
}

void ViewContainer::springLoad(const QUrl &url)
{
    setUrl(url);
}

void ViewContainer::onActivated(const QModelIndex &index)
{
    const KFileItemList sel = selectedItems();
    const KFileItem item = itemForIndex(index);
    if (item.isNull()) {
        return;
    }
    if (QApplication::keyboardModifiers() & Qt::ControlModifier && item.isDir()) {
        Q_EMIT tabRequested(item.url());
        return;
    }
    if (sel.size() > 1 && sel.contains(item)) {
        openItems(sel);
    } else {
        openItems({item});
    }
}

void ViewContainer::openItems(const KFileItemList &items, bool runExecutables)
{
    if (items.size() == 1 && items.constFirst().isDir()) {
        const KFileItem &it = items.constFirst();
        const QUrl target = it.targetUrl().isValid() ? it.targetUrl() : it.url();
        if (mode() == Mode::Columns) {
            // In Columns view, opening a folder drills down from the current root.
            setUrl(target);
        } else {
            setUrl(target);
        }
        return;
    }
    for (const KFileItem &item : items) {
        if (item.isDir()) {
            Q_EMIT tabRequested(item.targetUrl().isValid() ? item.targetUrl() : item.url());
            continue;
        }
        auto *job = new KIO::OpenUrlJob(item.targetUrl().isValid() ? item.targetUrl() : item.url(), item.mimetype());
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, window()));
        job->setShowOpenOrExecuteDialog(!runExecutables);
        job->setRunExecutables(runExecutables);
        job->start();
    }
}

// ------------------------------------------------------------------ view props

void ViewContainer::loadProps()
{
    ViewProps p;
    readProps(KConfigGroup(viewPropsConfig(), QStringLiteral("Default")), p);
    // Search result URLs and similar always use the defaults.
    if (rememberPerFolder()) {
        const QString key = m_url.adjusted(QUrl::StripTrailingSlash).toString();
        const KConfigGroup g(viewPropsConfig(), key);
        if (g.exists()) {
            readProps(g, p);
        }
    }
    m_props = p;
}

void ViewContainer::saveProps()
{
    if (!m_url.isValid()) {
        return;
    }
    if (rememberPerFolder()) {
        writeProps(KConfigGroup(viewPropsConfig(), m_url.adjusted(QUrl::StripTrailingSlash).toString()), m_props);
    }
    writeProps(KConfigGroup(viewPropsConfig(), QStringLiteral("Default")), m_props);
    viewPropsConfig()->sync();
}

void ViewContainer::resetViewProps()
{
    viewPropsConfig()->deleteGroup(m_url.adjusted(QUrl::StripTrailingSlash).toString());
    viewPropsConfig()->sync();
    m_props = ViewProps();
    applyProps();
    saveProps();
}

void ViewContainer::applyProps()
{
    m_props.mode = std::clamp(m_props.mode, 0, 3);
    m_stack->setCurrentIndex(m_props.mode);

    m_model->dirLister()->setShowHiddenFiles(m_props.hidden);
    m_proxy->setSortFoldersFirst(m_props.foldersFirst);
    m_proxy->sort(m_props.sortColumn, m_props.sortOrder);
    m_detailsView->header()->setSortIndicator(m_props.sortColumn, m_props.sortOrder);
    m_proxy->setGroupBy(SortFilterProxy::GroupBy(m_props.groupBy));

    m_iconDelegate->setIconSize(m_props.iconSize);
    m_iconView->setIconSize(QSize(m_props.iconSize, m_props.iconSize));
    m_iconView->setCellSize(m_iconDelegate->cellSize());
    m_listDelegate->setIconSize(m_props.listIconSize);
    m_detailsView->setIconSize(QSize(m_props.listIconSize, m_props.listIconSize));
    // One preview generator, bound to the visible view: generators write previews into
    // the shared model, so several at different icon sizes would overwrite each other.
    QAbstractItemView *previewView = mode() == Mode::Columns ? nullptr : currentView();
    const int previewSize = previewView ? previewView->iconSize().width() : 0;
    if (m_previewView != previewView) {
        delete m_previewGenerator;
        m_previewGenerator = nullptr;
        m_previewView = previewView;
        if (previewView) {
            m_previewGenerator = new KFilePreviewGenerator(previewView);
            m_previewGenerator->setPreviewShown(m_props.previews);
        }
        m_previewSize = previewSize;
    } else if (m_previewGenerator) {
        if (m_previewGenerator->isPreviewShown() != m_props.previews) {
            m_previewGenerator->setPreviewShown(m_props.previews);
        } else if (previewSize != m_previewSize) {
            m_previewGenerator->updateIcons();
        }
        m_previewSize = previewSize;
    }
    m_iconView->doItemsLayout();
    if (mode() == Mode::Gallery) {
        const QModelIndex cur = m_selection->currentIndex();
        m_galleryPreview->setItems(cur.isValid() ? KFileItemList{itemForIndex(cur)} : KFileItemList());
    }
    Q_EMIT viewPropsChanged();
}

void ViewContainer::setMode(Mode mode)
{
    const bool hadFocus = currentView()->hasFocus();
    m_props.mode = int(mode);
    applyProps();
    saveProps();
    if (hadFocus || true) {
        currentView()->setFocus();
    }
    const QModelIndex cur = m_selection->currentIndex();
    if (cur.isValid()) {
        currentView()->scrollTo(cur);
    }
}

int ViewContainer::zoomLevels()
{
    return s_zoomCount;
}

int ViewContainer::zoomLevel() const
{
    for (int i = 0; i < s_zoomCount; ++i) {
        if (s_iconZoom[i] >= m_props.iconSize) {
            return i;
        }
    }
    return s_zoomCount - 1;
}

void ViewContainer::setZoomLevel(int level)
{
    level = std::clamp(level, 0, s_zoomCount - 1);
    m_props.iconSize = s_iconZoom[level];
    m_props.listIconSize = s_listZoom[level];
    applyProps();
    saveProps();
}

void ViewContainer::zoomIn()
{
    setZoomLevel(zoomLevel() + 1);
}

void ViewContainer::zoomOut()
{
    setZoomLevel(zoomLevel() - 1);
}

void ViewContainer::resetZoom()
{
    setZoomLevel(4);
}

void ViewContainer::setSort(int column, Qt::SortOrder order)
{
    m_props.sortColumn = column;
    m_props.sortOrder = order;
    applyProps();
    saveProps();
}

void ViewContainer::setFoldersFirst(bool on)
{
    m_props.foldersFirst = on;
    applyProps();
    saveProps();
}

void ViewContainer::setGroupBy(SortFilterProxy::GroupBy g)
{
    m_props.groupBy = int(g);
    applyProps();
    saveProps();
}

void ViewContainer::setShowPreviews(bool on)
{
    m_props.previews = on;
    applyProps();
    saveProps();
}

void ViewContainer::setShowHidden(bool on)
{
    m_props.hidden = on;
    applyProps();
    saveProps();
}

void ViewContainer::setTopInset(int inset)
{
    m_topInset = inset;
    m_iconView->setTopInset(inset);
    m_detailsView->setTopInset(inset);
    m_columnsView->setTopInset(inset);
    m_gallery->setContentsMargins(0, inset, 0, 0);
}

void ViewContainer::stopLoading()
{
    m_model->dirLister()->stop();
}

bool ViewContainer::isLoading() const
{
    return !m_model->dirLister()->isFinished();
}

void ViewContainer::setColumnVisible(int column, bool visible)
{
    m_detailsView->header()->setSectionHidden(column, !visible);
    KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("ListView"));
    g.writeEntry(QStringLiteral("Column%1").arg(column), visible);
}

bool ViewContainer::isColumnVisible(int column) const
{
    return !m_detailsView->header()->isSectionHidden(column);
}

void ViewContainer::setSelectionModeEnabled(bool on)
{
    m_selectionMode = on;
    const auto mode = on ? QAbstractItemView::MultiSelection : QAbstractItemView::ExtendedSelection;
    m_iconView->setSelectionMode(mode);
    m_detailsView->setSelectionMode(mode);
    m_columnsView->setSelectionMode(mode);
    m_strip->setSelectionMode(mode);
}

// ------------------------------------------------------------------ selection

KFileItem ViewContainer::itemForIndex(const QModelIndex &index) const
{
    if (!index.isValid()) {
        return {};
    }
    const QModelIndex src = m_proxy->mapToSource(index.siblingAtColumn(0));
    return m_model->itemForIndex(src);
}

QModelIndexList ViewContainer::selectedNameIndexes() const
{
    // Not selectedRows(0): that only counts rows with *every* column selected, which is
    // true in the List view but not in Icons/Columns/Gallery (they select the name cell
    // only), so those modes looked like "nothing selected" and Copy/Trash were disabled.
    QModelIndexList rows;
    const QModelIndexList cells = m_selection->selectedIndexes();
    for (const QModelIndex &i : cells) {
        if (i.column() == 0) {
            rows.append(i);
        }
    }
    return rows;
}

KFileItemList ViewContainer::selectedItems() const
{
    KFileItemList items;
    const QModelIndexList rows = selectedNameIndexes();
    for (const QModelIndex &i : rows) {
        const KFileItem it = itemForIndex(i);
        if (!it.isNull()) {
            items.append(it);
        }
    }
    return items;
}

KFileItemList ViewContainer::allItems() const
{
    return m_model->dirLister()->items();
}

KFileItem ViewContainer::rootItem() const
{
    return m_model->dirLister()->rootItem();
}

void ViewContainer::selectAll()
{
    currentView()->selectAll();
}

void ViewContainer::clearSelection()
{
    m_selection->clearSelection();
}

void ViewContainer::invertSelection()
{
    const QModelIndex root = currentView()->rootIndex();
    const int rows = m_proxy->rowCount(root);
    if (rows == 0) {
        return;
    }
    const QItemSelection all(m_proxy->index(0, 0, root), m_proxy->index(rows - 1, m_proxy->columnCount(root) - 1, root));
    m_selection->select(all, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
}

void ViewContainer::selectUrls(const QList<QUrl> &urls, bool startRename)
{
    QItemSelection sel;
    QModelIndex last;
    QList<QUrl> missing;
    for (const QUrl &u : urls) {
        const QModelIndex src = m_model->indexForUrl(u);
        if (!src.isValid()) {
            missing.append(u);
            continue;
        }
        const QModelIndex idx = m_proxy->mapFromSource(src);
        if (!idx.isValid()) {
            continue;
        }
        sel.select(idx, idx);
        last = idx;
    }
    m_pendingSelect = missing;
    if (missing.isEmpty()) {
        m_pendingRename = false;
    }
    if (!last.isValid()) {
        return;
    }
    m_selection->select(sel, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_selection->setCurrentIndex(last, QItemSelectionModel::NoUpdate);
    currentView()->scrollTo(last);
    if (startRename && missing.isEmpty()) {
        QAbstractItemView *v = currentView();
        if (v == m_strip) {
            renameSelected();
        } else {
            v->setFocus();
            v->edit(last);
        }
    }
}

void ViewContainer::renameSelected()
{
    const KFileItemList items = selectedItems();
    if (items.isEmpty()) {
        return;
    }
    QAbstractItemView *v = currentView();
    if (items.size() == 1 && v != m_strip && v != m_columnsView) {
        const QModelIndex idx = selectedNameIndexes().value(0);
        v->scrollTo(idx);
        v->edit(idx);
        return;
    }
    auto *dlg = new KIO::RenameFileDialog(items, window());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->open();
}

void ViewContainer::renameRequested(QAbstractItemView *view)
{
    // Slow double click: edit the name in place in the view that was clicked (for the
    // Columns view that is one of its column lists, so it works there too).
    const QModelIndexList sel = selectedNameIndexes();
    if (sel.size() != 1 || view == m_strip) {
        return;
    }
    view->setFocus();
    view->scrollTo(sel.first());
    view->edit(sel.first());
}

void ViewContainer::renameIndex(const QModelIndex &index, const QString &newName)
{
    const KFileItem item = itemForIndex(index);
    if (item.isNull() || newName.contains(QLatin1Char('/'))) {
        if (newName.contains(QLatin1Char('/'))) {
            showError(i18n("A file name cannot contain “/”."));
        }
        return;
    }
    const QUrl src = item.url();
    QUrl dest = src.adjusted(QUrl::RemoveFilename);
    dest.setPath(dest.path() + newName);
    KIO::Job *job = KIO::moveAs(src, dest, KIO::HideProgressInfo);
    KJobWidgets::setWindow(job, window());
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {src}, dest, job);
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    m_pendingSelect = {dest};
}

// ------------------------------------------------------------------ dnd

void ViewContainer::dropUrls(QDropEvent *event, const QUrl &dest)
{
    KIO::DropJob *job = KIO::drop(event, dest);
    KJobWidgets::setWindow(job, window());
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
}

QPixmap ViewContainer::dragPixmap(const QModelIndexList &indexes, QAbstractItemView *view) const
{
    const qreal dpr = view->devicePixelRatioF();
    const int s = 64;
    const int n = indexes.size();
    QPixmap pm(QSize(s + 24, s + 24) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = std::min(n, 3) - 1; i >= 0; --i) {
        const QVariant deco = indexes[i].data(Qt::DecorationRole);
        const QIcon icon = deco.value<QIcon>();
        p.setOpacity(i == 0 ? 0.9 : 0.5);
        icon.paint(&p, QRect(8 + i * 5, 8 + i * 5, s, s));
    }
    p.setOpacity(1);
    if (n > 1) {
        const QString text = QString::number(n);
        QFont f = view->font();
        f.setBold(true);
        p.setFont(f);
        const int w = std::max(22, QFontMetrics(f).horizontalAdvance(text) + 12);
        const QRectF badge(s + 20 - w, 2, w, 22);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 59, 48));
        p.drawRoundedRect(badge, 11, 11);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, text);
    }
    return pm;
}

// ------------------------------------------------------------------ misc

void ViewContainer::onContextMenu(QAbstractItemView *view, const QPoint &pos)
{
    QAbstractItemView *target = view;
    QPoint vpPos = pos;
    if (view == m_columnsView) {
        // Position is in ColumnsView coordinates; find the column under it.
        QWidget *child = m_columnsView->childAt(pos);
        while (child && !qobject_cast<QAbstractItemView *>(child)) {
            child = child->parentWidget();
        }
        if (auto *col = qobject_cast<QAbstractItemView *>(child)) {
            target = col;
            vpPos = col->viewport()->mapFrom(m_columnsView, pos);
        }
    }
    const QModelIndex idx = target->indexAt(vpPos);
    if (idx.isValid()) {
        if (!m_selection->isSelected(idx)) {
            m_selection->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            m_selection->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
        }
        Q_EMIT contextMenuRequested(target->viewport()->mapToGlobal(vpPos), selectedItems());
    } else {
        m_selection->clearSelection();
        Q_EMIT contextMenuRequested(target->viewport()->mapToGlobal(vpPos), {});
    }
}

void ViewContainer::showFilterBar(bool show)
{
    m_filterBar->setVisible(show);
    if (show) {
        m_filter->setFocus();
        m_filter->selectAll();
    } else {
        m_filter->clear();
        focusView();
    }
}

bool ViewContainer::filterBarVisible() const
{
    return m_filterBar->isVisible();
}

void ViewContainer::showError(const QString &message)
{
    m_message->setText(message);
    m_message->setMessageType(KMessageWidget::Error);
    m_message->setContentsMargins(0, m_topInset, 0, 0);
    m_message->animatedShow();
}

void ViewContainer::updateFreeSpace()
{
    if (!m_url.isLocalFile()) {
        m_freeSpace = -1;
        return;
    }
    auto *job = KIO::fileSystemFreeSpace(m_url);
    connect(job, &KJob::result, this, [this, job]() {
        if (!job->error()) {
            m_freeSpace = qint64(job->availableSize());
            Q_EMIT statusChanged();
        }
    });
}

QString ViewContainer::statusText() const
{
    const int total = m_proxy->rowCount(currentView()->rootIndex());
    const int selected = int(selectedNameIndexes().size());
    QString text;
    if (selected > 0) {
        text = i18n("%1 of %2 selected", selected, total);
    } else {
        text = i18np("%1 item", "%1 items", total);
    }
    if (m_freeSpace >= 0) {
        text += i18n(", %1 available", KIO::convertSize(m_freeSpace));
    }
    return text;
}

QString ViewContainer::locationSuffix() const
{
    const QString scheme = m_url.scheme();
    if (m_url.isLocalFile()) {
        const QString path = m_url.toLocalFile();
        const QString mounts = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/scouter/mounts/");
        if (path.startsWith(mounts)) {
            return i18n("rclone");
        }
        return i18n("Local");
    }
    if (scheme == QLatin1String("trash")) return {};
    if (scheme == QLatin1String("admin")) return i18n("Administrator");
    if (scheme == QLatin1String("baloosearch") || scheme == QLatin1String("filenamesearch")) return i18n("Search");
    if (scheme == QLatin1String("recentlyused")) return {};
    if (scheme == QLatin1String("tags")) return i18n("Tags");
    if (!m_url.host().isEmpty()) return m_url.host();
    return KProtocolInfo::protocolClass(scheme) == QLatin1String(":local") ? QString() : scheme;
}

bool ViewContainer::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::FocusIn:
    case QEvent::MouseButtonPress:
        Q_EMIT activated();
        break;
    case QEvent::KeyPress: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (watched == m_filter && ke->key() == Qt::Key_Escape) {
            showFilterBar(false);
            return true;
        }
        if (watched == m_filter && (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Return)) {
            focusView();
            return true;
        }
        if (qobject_cast<QAbstractItemView *>(watched)) {
            if (ke->key() == Qt::Key_Up && ke->modifiers() & Qt::AltModifier) {
                goUp();
                return true;
            }
            if (ke->key() == Qt::Key_Down && ke->modifiers() & Qt::ControlModifier) {
                const KFileItemList sel = selectedItems();
                if (!sel.isEmpty()) {
                    openItems(sel);
                }
                return true;
            }
        }
        break;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}
