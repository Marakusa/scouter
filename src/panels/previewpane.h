#pragma once

#include <KFileItem>
#include <QPointer>
#include <QWidget>

class QLabel;
class QVBoxLayout;
namespace Baloo
{
class FileMetaDataWidget;
}
namespace KIO
{
class PreviewJob;
}

// Large preview + name + metadata. Used as the Columns view preview column,
// the Gallery view's main image and the Info panel (F11).
class PreviewPane : public QWidget
{
    Q_OBJECT
public:
    enum class Style { Column, Gallery, Info };
    explicit PreviewPane(Style style, QWidget *parent = nullptr);

    void setItems(const KFileItemList &items);
    KFileItemList items() const { return m_items; }

protected:
    void resizeEvent(QResizeEvent *) override;
    void paintEvent(QPaintEvent *) override;

private:
    void loadPreview();
    void applyTheme();

    Style m_style;
    KFileItemList m_items;
    QLabel *m_image;
    QLabel *m_name;
    QLabel *m_kind;
    Baloo::FileMetaDataWidget *m_meta = nullptr;
    QPointer<KIO::PreviewJob> m_job;
    QPixmap m_pixmap;
};
