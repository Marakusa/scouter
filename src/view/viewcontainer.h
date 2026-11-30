#pragma once

#include "fileviews.h"
#include "sortfilterproxy.h"

#include <KFileItem>
#include <QPointer>
#include <QUrl>
#include <QWidget>

class KDirModel;
class KFilePreviewGenerator;
class KMessageWidget;
class QItemSelectionModel;
class QLineEdit;
class QStackedWidget;
class FileItemDelegate;
class PreviewPane;

struct ViewProps {
    int mode = 0; // ViewContainer::Mode
    int iconSize = 64;
    int listIconSize = 22;
    int sortColumn = 0;
    Qt::SortOrder sortOrder = Qt::AscendingOrder;
    int groupBy = 0;
    bool previews = true;
    bool hidden = false;
    bool foldersFirst = true;
};

// One browsing pane: directory model, the four Finder view modes, history,
// the filter bar and per-folder view properties.
class ViewContainer : public QWidget, public ViewHost
{
    Q_OBJECT
public:
    enum class Mode { Icons = 0, List = 1, Columns = 2, Gallery = 3 };
    Q_ENUM(Mode)

    explicit ViewContainer(const QUrl &url, QWidget *parent = nullptr);
    ~ViewContainer() override;

    QUrl url() const { return m_url; }
    void setUrl(const QUrl &url, bool addToHistory = true);
    void reload();

    bool canGoBack() const { return m_historyIndex > 0; }
    bool canGoForward() const { return m_historyIndex < m_history.size() - 1; }
    void goBack();
    void goForward();
    void goUp();
    QList<QUrl> backHistory() const;

    Mode mode() const { return Mode(m_props.mode); }
    void setMode(Mode mode);

    void zoomIn();
    void zoomOut();
    void resetZoom();
    int zoomLevel() const;
    void setZoomLevel(int level);
    static int zoomLevels();

    void setSort(int column, Qt::SortOrder order);
    int sortColumn() const { return m_props.sortColumn; }
    Qt::SortOrder sortOrder() const { return m_props.sortOrder; }
    void setFoldersFirst(bool on);
    bool foldersFirst() const { return m_props.foldersFirst; }
    void setGroupBy(SortFilterProxy::GroupBy g);
    SortFilterProxy::GroupBy groupBy() const { return SortFilterProxy::GroupBy(m_props.groupBy); }
    void setShowPreviews(bool on);
    bool showPreviews() const { return m_props.previews; }
    void setShowHidden(bool on);
    bool showHidden() const { return m_props.hidden; }
    void resetViewProps();

    void stopLoading();
    bool isLoading() const;
    void setColumnVisible(int column, bool visible);
    bool isColumnVisible(int column) const;
    void setSelectionModeEnabled(bool on);
    bool selectionModeEnabled() const { return m_selectionMode; }

    void setTopInset(int inset);
    QWidget *backdropSource() const;

    void showFilterBar(bool show);
    bool filterBarVisible() const;

    KFileItemList selectedItems() const;
    // Selected items as name-column indexes (one per file, in every view mode).
    QModelIndexList selectedNameIndexes() const;
    KFileItemList allItems() const;
    KFileItem rootItem() const;
    void selectAll();
    void invertSelection();
    void clearSelection();
    void selectUrls(const QList<QUrl> &urls, bool startRename = false);
    void renameSelected();
    void openItems(const KFileItemList &items, bool runExecutables = false);
    QAbstractItemView *currentView() const;
    void focusView();
    void showError(const QString &message);

    QString statusText() const;
    QString locationSuffix() const;

    // ViewHost
    QUrl currentDirUrl() const override { return m_url; }
    KFileItem itemForIndex(const QModelIndex &index) const override;
    void springLoad(const QUrl &url) override;
    void dropUrls(QDropEvent *event, const QUrl &dest) override;
    QPixmap dragPixmap(const QModelIndexList &indexes, QAbstractItemView *view) const override;
    void renameRequested(QAbstractItemView *view) override;

Q_SIGNALS:
    void urlChanged(const QUrl &url);
    void selectionChanged();
    void statusChanged();
    void historyChanged();
    void viewPropsChanged();
    void activated(); // this pane received focus
    void contextMenuRequested(const QPoint &globalPos, const KFileItemList &items);
    void tabRequested(const QUrl &url);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setupView(QAbstractItemView *view);
    void applyProps();
    void loadProps();
    void saveProps();
    void onActivated(const QModelIndex &index);
    void onContextMenu(QAbstractItemView *view, const QPoint &pos);
    void renameIndex(const QModelIndex &index, const QString &newName);
    void updateFreeSpace();
    void applyTheme();

    QUrl m_url;
    QList<QUrl> m_history;
    int m_historyIndex = -1;
    ViewProps m_props;

    KDirModel *m_model;
    SortFilterProxy *m_proxy;
    QItemSelectionModel *m_selection;

    QStackedWidget *m_stack;
    IconView *m_iconView;
    DetailsView *m_detailsView;
    ColumnsView *m_columnsView;
    PreviewPane *m_columnPreview;
    QWidget *m_gallery;
    PreviewPane *m_galleryPreview;
    StripView *m_strip;
    FileItemDelegate *m_iconDelegate;
    FileItemDelegate *m_listDelegate;
    FileItemDelegate *m_columnDelegate;
    FileItemDelegate *m_stripDelegate;
    KFilePreviewGenerator *m_previewGenerator = nullptr;
    QAbstractItemView *m_previewView = nullptr;
    int m_previewSize = 0;
    KMessageWidget *m_message;
    QLineEdit *m_filter;
    QWidget *m_filterBar;

    QList<QUrl> m_pendingSelect;
    bool m_pendingRename = false;
    QUrl m_selectAfterUp;
    qint64 m_freeSpace = -1;
    int m_topInset = 0;
    bool m_selectionMode = false;
};
