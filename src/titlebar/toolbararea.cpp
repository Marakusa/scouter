#include "toolbararea.h"
#include "glass/glasslayer.h"
#include "theme/icons.h"
#include "theme/theme.h"

#include <QAction>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>

// ---------------------------------------------------------------- PillButton

PillButton::PillButton(QWidget *parent)
    : QAbstractButton(parent)
{
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
    connect(this, &QAbstractButton::clicked, this, [this]() {
        if (m_menu) {
            m_menu->popup(mapToGlobal(QPoint(0, height() + 6)));
            return;
        }
        if (m_action) {
            m_action->trigger();
        }
    });
    connect(Theme::self(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PillButton::setAction(QAction *action)
{
    m_action = action;
    connect(action, &QAction::changed, this, &PillButton::syncFromAction);
    connect(action, &QAction::toggled, this, &PillButton::syncFromAction);
    syncFromAction();
}

void PillButton::syncFromAction()
{
    if (!m_action) {
        return;
    }
    setEnabled(m_action->isEnabled());
    setToolTip(m_action->toolTip().isEmpty() ? m_action->text().remove(QLatin1Char('&')) : m_action->toolTip());
    setCheckable(m_action->isCheckable());
    setChecked(m_action->isChecked());
    if (m_iconName.isEmpty() && !m_action->icon().isNull()) {
        m_iconName = m_action->icon().name();
    }
    update();
}

void PillButton::setPopupMenu(QMenu *menu)
{
    m_menu = menu;
}

void PillButton::setIconName(const QString &name)
{
    m_iconName = name;
    update();
}

QSize PillButton::sizeHint() const
{
    return QSize(m_arrow ? 46 : (m_segmented ? 38 : 34), 34);
}

void PillButton::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void PillButton::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void PillButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme *t = Theme::self();
    const QRectF r = QRectF(rect()).adjusted(3, 3, -3, -3);

    if (isChecked() && m_segmented) {
        p.setPen(Qt::NoPen);
        p.setBrush(t->isDark() ? QColor(255, 255, 255, 46) : QColor(0, 0, 0, 22));
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    } else if ((m_hover || isDown()) && isEnabled()) {
        p.setPen(Qt::NoPen);
        p.setBrush(isDown() ? t->hover().darker(130) : t->hover());
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    }

    QColor c = t->text();
    if (!isEnabled()) {
        c = t->tertiaryText();
    }
    const int iconSize = 18;
    QIcon icon = m_action && m_iconName.isEmpty() ? m_action->icon() : QIcon::fromTheme(m_iconName);
    const QPixmap pm = Icons::tinted(icon, c, iconSize, devicePixelRatioF());
    const int iconX = m_arrow ? 8 : (width() - iconSize) / 2;
    p.drawPixmap(iconX, (height() - iconSize) / 2, pm);

    if (m_arrow) {
        QPen pen(c, 1.4);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        const qreal cx = width() - 13;
        const qreal cy = height() / 2.0 + 1;
        p.drawLine(QPointF(cx - 3, cy - 2), QPointF(cx, cy + 1));
        p.drawLine(QPointF(cx, cy + 1), QPointF(cx + 3, cy - 2));
    }
}

// ---------------------------------------------------------------- ToolbarArea

ToolbarArea::ToolbarArea(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ScouterToolbar"));
    setAttribute(Qt::WA_TranslucentBackground);

    m_glass = new GlassLayer(this);
    m_glass->setWindowRadius(Theme::windowRadius);
    connect(m_glass, &GlassLayer::glassFailed, this, [this]() {
        m_useGlass = false;
        updateBackgroundMode();
    });

    m_row = new QWidget(this);
    m_row->setAttribute(Qt::WA_TranslucentBackground);
    m_rowLayout = new QHBoxLayout(m_row);
    m_rowLayout->setContentsMargins(10, 11, 12, 11);
    m_rowLayout->setSpacing(10);

    m_leading = new QWidget(m_row);
    m_leading->setFixedWidth(0);
    m_leading->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_rowLayout->addWidget(m_leading);

    // Placeholder for the navigation pill; MainWindow inserts pills through addPill().
    m_title = new QLabel(m_row);
    m_title->setObjectName(QStringLiteral("ScouterTitle"));
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_suffix = new QLabel(m_row);
    m_suffix->setObjectName(QStringLiteral("ScouterTitleSuffix"));
    m_suffix->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_rowLayout->addWidget(m_title);
    m_rowLayout->addWidget(m_suffix);
    m_rowLayout->addStretch(1);

    m_trailing = new QHBoxLayout();
    m_trailing->setSpacing(10);
    m_rowLayout->addLayout(m_trailing);

    // Search: a round glass button that expands into a field.
    m_searchPill = new QWidget(m_row);
    m_searchPill->setObjectName(QStringLiteral("pill"));
    auto *searchLayout = new QHBoxLayout(m_searchPill);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    searchLayout->setSpacing(0);
    m_searchButton = new PillButton(m_searchPill);
    m_searchButton->setIconName(QStringLiteral("edit-find-symbolic"));
    m_searchButton->setToolTip(QStringLiteral("Search"));
    m_search = new QLineEdit(m_searchPill);
    m_search->setObjectName(QStringLiteral("ScouterSearchGlass"));
    m_search->setPlaceholderText(QStringLiteral("Search"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(200);
    m_search->setFrame(false);
    m_search->hide();
    m_search->installEventFilter(this);
    searchLayout->addWidget(m_searchButton);
    searchLayout->addWidget(m_search);
    m_rowLayout->addWidget(m_searchPill);
    m_pills.append(m_searchPill);
    m_searchPill->installEventFilter(this);
    connect(m_searchButton, &QAbstractButton::clicked, this, [this]() {
        showSearch(!m_search->isVisible());
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this]() {
        Q_EMIT searchRequested(m_search->text());
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty()) {
            Q_EMIT searchClosed();
        }
    });

    auto applyTheme = [this]() {
        const Theme *t = Theme::self();
        m_search->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; border: none; color: %1; padding-right: 8px; }")
                                    .arg(t->text().name(QColor::HexArgb)));
        updateBackgroundMode();
        update();
    };
    connect(Theme::self(), &Theme::changed, this, applyTheme);
    applyTheme();
}

QWidget *ToolbarArea::addPill(const QList<PillButton *> &buttons)
{
    auto *pill = new QWidget(m_row);
    pill->setObjectName(QStringLiteral("pill"));
    auto *l = new QHBoxLayout(pill);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    for (PillButton *b : buttons) {
        b->setParent(pill);
        l->addWidget(b);
    }
    pill->installEventFilter(this);
    m_pills.append(pill);
    return pill;
}

void ToolbarArea::setTitle(const QString &title, const QString &suffix)
{
    m_title->setText(title);
    m_suffix->setText(suffix.isEmpty() ? QString() : QStringLiteral("— ") + suffix);
    m_suffix->setVisible(!suffix.isEmpty());
}

void ToolbarArea::setLeadingSpace(int px)
{
    m_leading->setFixedWidth(px);
}

void ToolbarArea::setBackdropSource(QWidget *source)
{
    m_glass->setSource(source);
}

void ToolbarArea::refreshBackdrop()
{
    m_glass->scheduleCapture();
}

void ToolbarArea::showSearch(bool show)
{
    m_search->setVisible(show);
    if (show) {
        m_search->setFocus();
        m_search->selectAll();
    } else {
        m_search->clear();
        Q_EMIT searchClosed();
    }
}

void ToolbarArea::setExtraBottom(QWidget *w)
{
    m_extraBottom = w;
    w->setParent(this);
    w->installEventFilter(this);
    resizeEvent(nullptr);
}

int ToolbarArea::preferredHeight() const
{
    int h = Theme::toolbarHeight;
    if (m_extraBottom && m_extraBottom->isVisibleTo(this)) {
        h += m_extraBottom->sizeHint().height() + 4;
    }
    return h;
}

void ToolbarArea::resizeEvent(QResizeEvent *)
{
    m_glass->setGeometry(rect());
    m_row->setGeometry(0, 0, width(), Theme::toolbarHeight);
    if (m_extraBottom) {
        m_extraBottom->setGeometry(12, Theme::toolbarHeight, width() - 24, m_extraBottom->sizeHint().height());
    }
    updateShapes();
}

QList<QRect> ToolbarArea::pillRects() const
{
    QList<QRect> rects;
    for (QWidget *pill : m_pills) {
        if (pill->isVisibleTo(this)) {
            rects.append(QRect(pill->mapTo(this, QPoint(0, 0)), pill->size()));
        }
    }
    return rects;
}

void ToolbarArea::updateShapes()
{
    QList<GlassShape> shapes;
    for (const QRect &r : pillRects()) {
        shapes.append({QRectF(r), -1, 0});
    }
    m_glass->setShapes(shapes);
    update();
}

void ToolbarArea::updateBackgroundMode()
{
    const bool glass = m_useGlass && !m_glass->failed() && !Theme::self()->reduceTransparency();
    m_glass->setVisible(glass);
    update();
}

void ToolbarArea::paintEvent(QPaintEvent *)
{
    if (m_glass->isVisible()) {
        return;
    }
    // Plain (reduced transparency) look: solid strip with a hairline and opaque pills.
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme *t = Theme::self();
    QPainterPath clip;
    const QPoint inWin = mapTo(window(), QPoint(0, 0));
    const qreal radius = window()->isMaximized() ? 0 : Theme::windowRadius;
    clip.addRoundedRect(QRectF(-inWin.x(), -inWin.y(), window()->width(), window()->height()), radius, radius);
    p.setClipPath(clip);
    p.fillRect(rect(), t->windowBg());
    p.setPen(t->separator());
    p.drawLine(0, height() - 1, width(), height() - 1);
    for (const QRect &r : pillRects()) {
        p.setPen(QPen(t->pillBorder(), 1));
        p.setBrush(t->pillBg());
        p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), r.height() / 2.0, r.height() / 2.0);
    }
}

bool ToolbarArea::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
        if (watched == m_extraBottom && (event->type() == QEvent::Show || event->type() == QEvent::Hide)) {
            Q_EMIT heightChanged();
        }
        updateShapes();
        break;
    case QEvent::KeyPress:
        if (watched == m_search && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            showSearch(false);
            return true;
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void ToolbarArea::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (QWindow *w = window()->windowHandle()) {
            w->startSystemMove();
        }
    }
}

void ToolbarArea::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        QWidget *w = window();
        if (w->isMaximized()) {
            w->showNormal();
        } else {
            w->showMaximized();
        }
    }
}
