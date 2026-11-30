#include "theme.h"

#include <QApplication>
#include <QEvent>
#include <QPalette>
#include <QStyleHints>

#include <KConfigGroup>
#include <KSharedConfig>

Theme *Theme::self()
{
    static Theme *instance = new Theme(qApp);
    return instance;
}

Theme::Theme(QObject *parent)
    : QObject(parent)
{
    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Appearance"));
    m_mode = static_cast<Mode>(g.readEntry("ThemeMode", 0));
    m_reduceTransparency = g.readEntry("ReduceTransparency", false);
    m_translucentSidebar = g.readEntry("TranslucentSidebar", true);
    qApp->installEventFilter(this);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Theme::recompute);
    recompute();
}

void Theme::setMode(Mode mode)
{
    if (m_mode == mode) {
        return;
    }
    m_mode = mode;
    KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Appearance"));
    g.writeEntry("ThemeMode", int(mode));
    g.sync();
    recompute();
}

void Theme::setReduceTransparency(bool on)
{
    if (m_reduceTransparency == on) {
        return;
    }
    m_reduceTransparency = on;
    KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Appearance"));
    g.writeEntry("ReduceTransparency", on);
    g.sync();
    Q_EMIT changed();
}

void Theme::setTranslucentSidebar(bool on)
{
    if (m_translucentSidebar == on) {
        return;
    }
    m_translucentSidebar = on;
    KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Appearance"));
    g.writeEntry("TranslucentSidebar", on);
    g.sync();
    Q_EMIT changed();
}

bool Theme::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange) {
        recompute();
    }
    return QObject::eventFilter(watched, event);
}

void Theme::recompute()
{
    bool dark;
    switch (m_mode) {
    case Mode::Light:
        dark = false;
        break;
    case Mode::Dark:
        dark = true;
        break;
    case Mode::System:
    default: {
        const QColor bg = QApplication::palette().color(QPalette::Window);
        dark = bg.lightnessF() < 0.5;
        break;
    }
    }
    m_dark = dark;
    Q_EMIT changed();
}

QColor Theme::windowBg() const
{
    return m_dark ? QColor(30, 30, 30) : QColor(255, 255, 255);
}

QColor Theme::sidebarBg() const
{
    if (!translucentSidebar()) {
        return m_dark ? QColor(42, 42, 45) : QColor(242, 242, 244);
    }
    return m_dark ? QColor(38, 38, 42, 150) : QColor(232, 232, 236, 160);
}

QColor Theme::sidebarBorder() const
{
    return m_dark ? QColor(0, 0, 0, 160) : QColor(0, 0, 0, 34);
}

QColor Theme::text() const
{
    return m_dark ? QColor(255, 255, 255, 224) : QColor(0, 0, 0, 218);
}

QColor Theme::secondaryText() const
{
    return m_dark ? QColor(255, 255, 255, 140) : QColor(0, 0, 0, 128);
}

QColor Theme::tertiaryText() const
{
    return m_dark ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 80);
}

QColor Theme::accent() const
{
    return m_dark ? QColor(10, 132, 255) : QColor(0, 122, 255);
}

QColor Theme::selection() const
{
    return m_dark ? QColor(10, 132, 255, 200) : QColor(0, 100, 225);
}

QColor Theme::selectionInactive() const
{
    return m_dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 30);
}

QColor Theme::hover() const
{
    return m_dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 12);
}

QColor Theme::separator() const
{
    return m_dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 22);
}

QColor Theme::pillBg() const
{
    return m_dark ? QColor(58, 58, 60, 235) : QColor(255, 255, 255, 235);
}

QColor Theme::pillBorder() const
{
    return m_dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 26);
}

QColor Theme::glassTint() const
{
    return m_dark ? QColor(40, 40, 44, 70) : QColor(255, 255, 255, 60);
}

QColor Theme::sidebarSelection() const
{
    return m_dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 22);
}

QStringList Theme::colorTags()
{
    return {QStringLiteral("Red"),
            QStringLiteral("Orange"),
            QStringLiteral("Yellow"),
            QStringLiteral("Green"),
            QStringLiteral("Blue"),
            QStringLiteral("Purple"),
            QStringLiteral("Gray")};
}

QColor Theme::tagColor(const QString &tag)
{
    const QString t = tag.toLower();
    if (t == QLatin1String("red")) return QColor(255, 69, 58);
    if (t == QLatin1String("orange")) return QColor(255, 149, 0);
    if (t == QLatin1String("yellow")) return QColor(255, 204, 0);
    if (t == QLatin1String("green")) return QColor(52, 199, 89);
    if (t == QLatin1String("blue")) return QColor(0, 122, 255);
    if (t == QLatin1String("purple")) return QColor(175, 82, 222);
    if (t == QLatin1String("gray") || t == QLatin1String("grey")) return QColor(142, 142, 147);
    return {};
}

static QString rgba(const QColor &c)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

QString Theme::styleSheet() const
{
    // Only Scouter's own widgets are targeted (by objectName), so the user's widget
    // style (Kvantum etc.) still draws dialogs and menus.
    QString s = QStringLiteral(R"(
#ScouterContent { background: transparent; }
#ScouterTitle { color: %TEXT%; font-weight: 600; font-size: 13pt; background: transparent; }
#ScouterTitleSuffix { color: %SEC%; font-size: 13pt; background: transparent; }
#ScouterStatus { color: %SEC%; background: transparent; }
#ScouterFilter, #ScouterSearch {
    background: %PILL%; border: 1px solid %PILLBORDER%; border-radius: 13px;
    padding: 3px 10px; color: %TEXT%; selection-background-color: %ACCENT%;
}
QLineEdit#ScouterRename { background: %RENAMEBG%; color: %TEXT%; border: 2px solid %ACCENT%;
    border-radius: 5px; padding: 0 3px; selection-background-color: %ACCENT%; selection-color: #ffffff; }
#ScouterSidebar { background: transparent; border: none; color: %TEXT%; outline: 0; }
#ScouterView, #ScouterView > QWidget { background: %WINDOW%; color: %TEXT%; border: none; outline: 0;
    selection-background-color: %SELECTION%; }
QHeaderView#ScouterHeader::section { background: %WINDOW%; color: %SEC%; border: none;
    border-right: 1px solid %SEP%; padding: 2px 8px; }
QTabBar#ScouterTabs { background: transparent; }
QTabBar#ScouterTabs::tab { background: %PILL%; color: %SEC%; border: 1px solid %PILLBORDER%;
    border-radius: 12px; padding: 4px 14px; margin: 2px 3px; min-width: 120px; }
QTabBar#ScouterTabs::tab:selected { color: %TEXT%; background: %SELBG%; }
QSplitter#ScouterSplit::handle { background: %SEP%; }
#ScouterView QScrollBar, #ScouterSidebar QScrollBar, #ScouterPreview QScrollBar { background: transparent; border: none; margin: 0; }
#ScouterView QScrollBar:vertical, #ScouterSidebar QScrollBar:vertical, #ScouterPreview QScrollBar:vertical { width: 10px; }
#ScouterView QScrollBar:horizontal, #ScouterSidebar QScrollBar:horizontal, #ScouterPreview QScrollBar:horizontal { height: 10px; }
#ScouterView QScrollBar::handle, #ScouterSidebar QScrollBar::handle, #ScouterPreview QScrollBar::handle {
    background: %THUMB%; border-radius: 3px; margin: 2px; min-height: 28px; min-width: 28px; }
#ScouterView QScrollBar::handle:hover, #ScouterSidebar QScrollBar::handle:hover, #ScouterPreview QScrollBar::handle:hover { background: %THUMBHOVER%; }
#ScouterView QScrollBar::add-line, #ScouterView QScrollBar::sub-line, #ScouterSidebar QScrollBar::add-line,
#ScouterSidebar QScrollBar::sub-line, #ScouterPreview QScrollBar::add-line, #ScouterPreview QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
#ScouterView QScrollBar::add-page, #ScouterView QScrollBar::sub-page, #ScouterSidebar QScrollBar::add-page,
#ScouterSidebar QScrollBar::sub-page, #ScouterPreview QScrollBar::add-page, #ScouterPreview QScrollBar::sub-page { background: none; }
#ScouterView QAbstractScrollArea::corner { background: transparent; }
)");
    s.replace(QLatin1String("%THUMBHOVER%"), rgba(m_dark ? QColor(255, 255, 255, 150) : QColor(0, 0, 0, 130)));
    s.replace(QLatin1String("%THUMB%"), rgba(m_dark ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 80)));
    s.replace(QLatin1String("%TEXT%"), rgba(text()));
    s.replace(QLatin1String("%SEC%"), rgba(secondaryText()));
    s.replace(QLatin1String("%PILL%"), rgba(pillBg()));
    s.replace(QLatin1String("%PILLBORDER%"), rgba(pillBorder()));
    s.replace(QLatin1String("%ACCENT%"), rgba(accent()));
    s.replace(QLatin1String("%WINDOW%"), rgba(windowBg()));
    s.replace(QLatin1String("%RENAMEBG%"), rgba(m_dark ? QColor(30, 30, 32) : QColor(255, 255, 255)));
    s.replace(QLatin1String("%SELECTION%"), rgba(selection()));
    s.replace(QLatin1String("%SEP%"), rgba(separator()));
    s.replace(QLatin1String("%SELBG%"), rgba(m_dark ? QColor(90, 90, 94, 240) : QColor(255, 255, 255, 255)));
    return s;
}
