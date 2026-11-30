#pragma once

#include <QPointer>
#include <QUrl>
#include <QWidget>

namespace KParts
{
class ReadOnlyPart;
}
class TerminalInterface;
class QVBoxLayout;
class QLabel;

// Embedded Konsole (konsolepart) that follows the current folder, like Dolphin's F4.
class TerminalPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TerminalPanel(QWidget *parent = nullptr);
    void setUrl(const QUrl &url);
    // Keyboard focus into the shell (Dolphin's Focus Terminal Panel).
    void focusTerminal();
    bool terminalHasFocus() const;

protected:
    void showEvent(QShowEvent *e) override;

private:
    void ensurePart();
    void sendCd(const QString &dir);

    QPointer<KParts::ReadOnlyPart> m_part;
    TerminalInterface *m_terminal = nullptr;
    QVBoxLayout *m_layout;
    QLabel *m_error = nullptr;
    QUrl m_url;
};
