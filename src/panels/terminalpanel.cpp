#include "terminalpanel.h"

#include <QApplication>

#include <KLocalizedString>
#include <KParts/ReadOnlyPart>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <KShell>
#include <kde_terminal_interface.h>

#include <QDir>
#include <QLabel>
#include <QVBoxLayout>

TerminalPanel::TerminalPanel(QWidget *parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    setMinimumHeight(120);
}

void TerminalPanel::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    ensurePart();
}

void TerminalPanel::ensurePart()
{
    if (m_part) {
        return;
    }
    const auto result = KPluginFactory::instantiatePlugin<KParts::ReadOnlyPart>(KPluginMetaData(QStringLiteral("kf6/parts/konsolepart")), this);
    if (!result) {
        if (!m_error) {
            m_error = new QLabel(i18n("Konsole is not installed, so the terminal panel is unavailable."), this);
            m_error->setAlignment(Qt::AlignCenter);
            m_layout->addWidget(m_error);
        }
        return;
    }
    m_part = result.plugin;
    m_terminal = qobject_cast<TerminalInterface *>(m_part);
    m_layout->addWidget(m_part->widget());
    setFocusProxy(m_part->widget());
    connect(m_part, &QObject::destroyed, this, [this]() {
        // Shell exited (e.g. "exit"): hide; a new shell starts next time.
        m_terminal = nullptr;
        hide();
    });
    const QString dir = m_url.isLocalFile() ? m_url.toLocalFile() : QDir::homePath();
    if (m_terminal) {
        m_terminal->showShellInDir(dir);
    }
}

void TerminalPanel::setUrl(const QUrl &url)
{
    m_url = url;
    if (!m_terminal || !isVisible() || !url.isLocalFile()) {
        return;
    }
    const QString dir = url.toLocalFile();
    if (QDir(m_terminal->currentWorkingDirectory()) == QDir(dir)) {
        return;
    }
    sendCd(dir);
}

void TerminalPanel::sendCd(const QString &dir)
{
    // Only cd when the shell is idle (no program running in the foreground).
    if (m_terminal->foregroundProcessId() != -1 && m_terminal->foregroundProcessId() != m_terminal->terminalProcessId()) {
        return;
    }
    // Ctrl+E Ctrl+U clears any partially typed line, the leading space keeps it out of history.
    m_terminal->sendInput(QString(QChar(0x05)) + QChar(0x15) + QStringLiteral(" cd ") + KShell::quoteArg(dir) + QLatin1Char('\n'));
}

void TerminalPanel::focusTerminal()
{
    ensurePart();
    if (m_part && m_part->widget()) {
        m_part->widget()->setFocus(Qt::ShortcutFocusReason);
    } else {
        setFocus(Qt::ShortcutFocusReason);
    }
}

bool TerminalPanel::terminalHasFocus() const
{
    QWidget *f = QApplication::focusWidget();
    return f && (f == this || isAncestorOf(f));
}
