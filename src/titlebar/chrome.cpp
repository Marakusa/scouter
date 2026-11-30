#include "chrome.h"
#include "theme/theme.h"

#include <KFilePlacesModel>
#include <KUrlNavigator>

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QVBoxLayout>
#include <QWindow>

static qreal windowRadiusFor(const QWidget *w)
{
    const QWidget *win = w->window();
    return (win->isMaximized() || win->isFullScreen()) ? 0 : Theme::windowRadius;
}

static QPainterPath windowPath(const QWidget *w)
{
    const QWidget *win = w->window();
    const QPoint off = w->mapTo(win, QPoint(0, 0));
    QPainterPath path;
    const qreal r = windowRadiusFor(w);
    path.addRoundedRect(QRectF(-off.x(), -off.y(), win->width(), win->height()), r, r);
    return path;
}

// ---------------------------------------------------------------- RootFrame

RootFrame::RootFrame(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    connect(Theme::self(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void RootFrame::setHole(const QRect &rect, qreal radius)
{
    m_hole = rect;
    m_holeRadius = radius;
    update();
}

void RootFrame::resizeEvent(QResizeEvent *)
{
    Q_EMIT resized();
}

void RootFrame::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path = windowPath(this);
    if (!m_hole.isNull() && Theme::self()->translucentSidebar()) {
        QPainterPath hole;
        hole.addRoundedRect(QRectF(m_hole), m_holeRadius, m_holeRadius);
        path = path.subtracted(hole);
    }
    p.fillPath(path, Theme::self()->windowBg());
}

// ---------------------------------------------------------------- SidebarPanel

SidebarPanel::SidebarPanel(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    connect(Theme::self(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void SidebarPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme *t = Theme::self();
    QPainterPath side;
    side.addRect(QRectF(rect()));
    const QPainterPath shape = windowPath(this).intersected(side);
    p.fillPath(shape, t->sidebarBg());
    // Hairline between the sidebar and the content.
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(t->sidebarBorder());
    p.drawLine(width() - 1, 0, width() - 1, height());
}

void SidebarPanel::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && e->position().y() < 48) {
        if (QWindow *w = window()->windowHandle()) {
            w->startSystemMove();
        }
    }
}

void SidebarPanel::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->position().y() < 48) {
        window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
    }
}

// ---------------------------------------------------------------- SidebarHandle

SidebarHandle::SidebarHandle(QWidget *parent)
    : QWidget(parent)
{
    setCursor(Qt::SizeHorCursor);
    setAttribute(Qt::WA_TranslucentBackground);
}

void SidebarHandle::mousePressEvent(QMouseEvent *e)
{
    e->accept();
}

void SidebarHandle::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton) {
        Q_EMIT dragged(int(e->globalPosition().x()));
    }
}

void SidebarHandle::mouseReleaseEvent(QMouseEvent *)
{
    Q_EMIT released();
}

// ---------------------------------------------------------------- BottomBar

BottomBar::BottomBar(KFilePlacesModel *places, QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 2, 12, 2);
    layout->setSpacing(0);

    m_navigator = new KUrlNavigator(places, QUrl(), this);
    m_navigator->setPlacesSelectorVisible(false);
    m_navigator->setUrlEditable(false);
    m_navigator->setShowFullPath(false);
    m_navigator->setAutoFillBackground(false);
    layout->addWidget(m_navigator);

    m_statusRow = new QWidget(this);
    m_statusRow->setFixedHeight(Theme::bottomBarHeight - 4);
    auto *sl = new QHBoxLayout(m_statusRow);
    sl->setContentsMargins(0, 0, 0, 0);
    sl->addStretch(1);
    m_status = new QLabel(m_statusRow);
    m_status->setObjectName(QStringLiteral("ScouterStatus"));
    sl->addWidget(m_status);
    sl->addStretch(1);
    m_zoom = new QSlider(Qt::Horizontal, m_statusRow);
    m_zoom->setFixedWidth(110);
    m_zoom->setFocusPolicy(Qt::NoFocus);
    sl->addWidget(m_zoom);
    layout->addWidget(m_statusRow);

    connect(Theme::self(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void BottomBar::setStatus(const QString &text)
{
    m_status->setText(text);
}

void BottomBar::setPathBarVisible(bool visible)
{
    m_navigator->setVisible(visible);
}

bool BottomBar::pathBarVisible() const
{
    return m_navigator->isVisibleTo(this);
}

void BottomBar::setStatusBarVisible(bool visible)
{
    m_statusRow->setVisible(visible);
    setVisible(true);
}

bool BottomBar::statusBarVisible() const
{
    return m_statusRow->isVisibleTo(this);
}

void BottomBar::setRoundLeftCorner(bool round)
{
    m_roundLeft = round;
    update();
}

void BottomBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipPath(windowPath(this));
    const Theme *t = Theme::self();
    p.fillRect(rect(), t->windowBg());
    p.setPen(t->separator());
    p.drawLine(QPointF(0, 0.5), QPointF(width(), 0.5));
}
