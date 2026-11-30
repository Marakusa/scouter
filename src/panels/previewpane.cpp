#include "previewpane.h"
#include "theme/theme.h"

#include <Baloo/FileMetaDataWidget>
#include <KIO/PreviewJob>
#include <KIO/Global>
#include <KLocalizedString>

#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

PreviewPane::PreviewPane(Style style, QWidget *parent)
    : QWidget(parent)
    , m_style(style)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);

    m_image = new QLabel(this);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setMinimumSize(64, 64);
    m_image->setSizePolicy(QSizePolicy::Ignored, style == Style::Gallery ? QSizePolicy::Expanding : QSizePolicy::Preferred);
    layout->addWidget(m_image, style == Style::Gallery ? 1 : 0);

    m_name = new QLabel(this);
    m_name->setAlignment(Qt::AlignCenter);
    m_name->setWordWrap(true);
    m_name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont f = m_name->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.15);
    m_name->setFont(f);
    layout->addWidget(m_name);

    m_kind = new QLabel(this);
    m_kind->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_kind);

    if (style != Style::Gallery) {
        m_meta = new Baloo::FileMetaDataWidget(this);
        auto *scroll = new QScrollArea(this);
        scroll->setWidget(m_meta);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
        m_meta->setAutoFillBackground(false);
        layout->addWidget(scroll, 1);
    } else {
        m_name->hide();
        m_kind->hide();
    }
    if (style == Style::Column) {
        setMinimumWidth(240);
    }
    connect(Theme::self(), &Theme::changed, this, &PreviewPane::applyTheme);
    applyTheme();
}

void PreviewPane::applyTheme()
{
    const Theme *t = Theme::self();
    QPalette pal = palette();
    pal.setColor(QPalette::WindowText, t->text());
    pal.setColor(QPalette::Text, t->text());
    setPalette(pal);
    m_kind->setStyleSheet(QStringLiteral("color: %1;").arg(t->secondaryText().name(QColor::HexArgb)));
    update();
}

void PreviewPane::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::self()->windowBg());
}

void PreviewPane::setItems(const KFileItemList &items)
{
    m_items = items;
    if (m_job) {
        m_job->kill();
    }
    if (items.isEmpty()) {
        m_image->clear();
        m_name->clear();
        m_kind->clear();
        if (m_meta) {
            m_meta->setItems({});
        }
        return;
    }
    if (items.size() == 1) {
        const KFileItem &item = items.constFirst();
        m_name->setText(item.text());
        QString kind = item.mimeComment();
        if (!item.isDir()) {
            kind += QStringLiteral(" — ") + KIO::convertSize(item.size());
        }
        m_kind->setText(kind);
    } else {
        m_name->setText(i18np("%1 item", "%1 items", items.size()));
        m_kind->clear();
    }
    if (m_meta) {
        m_meta->setItems(items);
    }
    loadPreview();
}

void PreviewPane::loadPreview()
{
    if (m_items.isEmpty()) {
        return;
    }
    const KFileItem item = m_items.constFirst();
    const int side = m_style == Style::Gallery ? std::max(256, std::min(width(), height()) - 32) : std::clamp(width() - 48, 96, 320);
    const qreal dpr = devicePixelRatioF();

    // Icon first, replaced by the real preview when it arrives.
    const int iconSide = std::min(side, 256);
    m_pixmap = QIcon::fromTheme(item.iconName()).pixmap(QSize(iconSide, iconSide), dpr);
    m_image->setPixmap(m_pixmap);

    if (m_items.size() > 1) {
        return;
    }

    // Local images: decode directly at full quality.
    if (item.isLocalFile() && item.mimetype().startsWith(QLatin1String("image/"))) {
        QImageReader reader(item.localPath());
        reader.setAutoTransform(true);
        QSize s = reader.size();
        if (s.isValid()) {
            s.scale(QSize(side, side) * dpr, Qt::KeepAspectRatio);
            if (s.width() < reader.size().width()) {
                reader.setScaledSize(s);
            }
        }
        const QImage img = reader.read();
        if (!img.isNull()) {
            QPixmap pm = QPixmap::fromImage(img);
            pm.setDevicePixelRatio(dpr);
            m_pixmap = pm;
            m_image->setPixmap(pm);
            return;
        }
    }

    m_job = KIO::filePreview(KFileItemList{item}, QSize(side, side) * dpr);
    m_job->setScaleType(KIO::PreviewJob::Scaled);
    m_job->setDevicePixelRatio(dpr);
    connect(m_job, &KIO::PreviewJob::gotPreview, this, [this](const KFileItem &, const QPixmap &pm) {
        m_pixmap = pm;
        m_image->setPixmap(pm);
    });
}

void PreviewPane::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (m_style == Style::Gallery && !m_items.isEmpty()) {
        loadPreview();
    }
}
