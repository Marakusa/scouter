#pragma once

#include <QWidget>

class QLabel;
class QSlider;
class KUrlNavigator;
class KFilePlacesModel;

// Central widget: paints the rounded window background, leaving the sidebar
// panel's area clear so the compositor's blur shows through (vibrancy).
class RootFrame : public QWidget
{
    Q_OBJECT
public:
    explicit RootFrame(QWidget *parent = nullptr);
    void setHole(const QRect &rect, qreal radius);

Q_SIGNALS:
    void resized();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    QRect m_hole;
    qreal m_holeRadius = 0;
};

// Floating rounded translucent sidebar panel.
class SidebarPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SidebarPanel(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
};

// Thin drag handle that resizes the sidebar.
class SidebarHandle : public QWidget
{
    Q_OBJECT
public:
    explicit SidebarHandle(QWidget *parent = nullptr);

Q_SIGNALS:
    void dragged(int globalX);
    void released();

protected:
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
};

// Finder's bottom bars: optional path bar (KUrlNavigator) + status bar with zoom slider.
class BottomBar : public QWidget
{
    Q_OBJECT
public:
    BottomBar(KFilePlacesModel *places, QWidget *parent = nullptr);

    KUrlNavigator *navigator() const { return m_navigator; }
    QSlider *zoomSlider() const { return m_zoom; }
    void setStatus(const QString &text);
    void setPathBarVisible(bool visible);
    bool pathBarVisible() const;
    void setStatusBarVisible(bool visible);
    bool statusBarVisible() const;
    void setRoundLeftCorner(bool round);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    KUrlNavigator *m_navigator;
    QWidget *m_statusRow;
    QLabel *m_status;
    QSlider *m_zoom;
    bool m_roundLeft = false;
};
