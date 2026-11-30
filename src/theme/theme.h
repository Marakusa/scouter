#pragma once

#include <QColor>
#include <QObject>

// Finder-style colour tokens. Light/dark follows the active KDE colour scheme
// (unless the user forces one in Settings) and updates live.
class Theme : public QObject
{
    Q_OBJECT
public:
    enum class Mode { System, Light, Dark };

    static Theme *self();

    bool isDark() const { return m_dark; }
    Mode mode() const { return m_mode; }
    void setMode(Mode mode);

    bool reduceTransparency() const { return m_reduceTransparency; }
    void setReduceTransparency(bool on);
    // Sidebar shows the blurred desktop behind the window (off by default: it then sits
    // on the window as a solid floating panel).
    bool translucentSidebar() const { return m_translucentSidebar && !m_reduceTransparency; }
    void setTranslucentSidebar(bool on);

    // Tokens
    QColor windowBg() const;      // content area
    QColor sidebarBg() const;     // translucent sidebar panel
    QColor sidebarBorder() const;
    QColor text() const;
    QColor secondaryText() const;
    QColor tertiaryText() const;
    QColor accent() const;
    QColor selection() const;      // selected item background in views
    QColor selectionInactive() const;
    QColor hover() const;
    QColor separator() const;
    QColor pillBg() const;        // fallback (non-glass) pill fill
    QColor pillBorder() const;
    QColor glassTint() const;
    QColor sidebarSelection() const;

    static constexpr int windowRadius = 16;
    static constexpr int sidebarRadius = 14;
    static constexpr int sidebarInset = 8;
    static constexpr int toolbarHeight = 56;
    static constexpr int bottomBarHeight = 28;

    static QColor tagColor(const QString &tag); // invalid colour for non-colour tags
    static QStringList colorTags();

    QString styleSheet() const;

Q_SIGNALS:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit Theme(QObject *parent = nullptr);
    void recompute();

    Mode m_mode = Mode::System;
    bool m_dark = false;
    bool m_reduceTransparency = false;
    bool m_translucentSidebar = true;
};
