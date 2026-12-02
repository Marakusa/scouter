#pragma once

#include <QAbstractButton>
#include <QPointer>
#include <QWidget>

class QAction;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class GlassLayer;

// Icon-only button used inside toolbar pills. Mirrors a QAction (enabled/checked/
// tooltip) or pops up a menu.
class PillButton : public QAbstractButton
{
    Q_OBJECT
public:
    explicit PillButton(QWidget *parent = nullptr);
    void setAction(QAction *action);
    QAction *action() const { return m_action; }
    void setPopupMenu(QMenu *menu);
    void setIconName(const QString &name);
    void setSegmented(bool on) { m_segmented = on; }
    void setShowArrow(bool on) { m_arrow = on; }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    void syncFromAction();
    QPointer<QAction> m_action;
    QPointer<QMenu> m_menu;
    QString m_iconName;
    bool m_hover = false;
    bool m_segmented = false;
    bool m_arrow = false;
};

// Finder's unified toolbar, overlaid on top of the content so files scroll under it.
class ToolbarArea : public QWidget
{
    Q_OBJECT
public:
    explicit ToolbarArea(QWidget *parent = nullptr);

    QWidget *addPill(const QList<PillButton *> &buttons);
    void setTitle(const QString &title, const QString &suffix);
    void setLeadingSpace(int px);
    void setBackdropSource(QWidget *source);
    void refreshBackdrop();
    QLineEdit *searchField() const { return m_search; }
    void showSearch(bool show);
    QHBoxLayout *trailingLayout() const { return m_trailing; }
    void setExtraBottom(QWidget *w); // e.g. tab bar, laid out under the toolbar row
    int preferredHeight() const;

Q_SIGNALS:
    void searchRequested(const QString &text);
    void searchClosed();
    void heightChanged();

protected:
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateShapes();
    void updateBackgroundMode();
    QList<QRect> pillRects() const;

    GlassLayer *m_glass = nullptr;
    bool m_useGlass = true;
    QWidget *m_row = nullptr;
    QHBoxLayout *m_rowLayout = nullptr;
    QHBoxLayout *m_trailing = nullptr;
    QWidget *m_leading = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_suffix = nullptr;
    QLineEdit *m_search = nullptr;
    PillButton *m_searchButton = nullptr;
    QWidget *m_searchPill = nullptr;
    QWidget *m_extraBottom = nullptr;
    QList<QWidget *> m_pills;
};
