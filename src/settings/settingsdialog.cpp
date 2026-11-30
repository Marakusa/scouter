#include "settingsdialog.h"
#include "dbus/filemanager1.h"
#include "theme/theme.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KMessageBox>
#include <KSharedConfig>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>


SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Configure Scouter"));
    auto *layout = new QVBoxLayout(this);

    auto *appearance = new QGroupBox(i18n("Appearance"), this);
    auto *af = new QFormLayout(appearance);
    m_theme = new QComboBox(appearance);
    m_theme->addItems({i18n("Follow system colour scheme"), i18n("Light"), i18n("Dark")});
    m_theme->setCurrentIndex(int(Theme::self()->mode()));
    af->addRow(i18n("Theme:"), m_theme);
    m_reduceTransparency = new QCheckBox(i18n("Reduce transparency (no glass or blur)"), appearance);
    m_reduceTransparency->setChecked(Theme::self()->reduceTransparency());
    af->addRow(QString(), m_reduceTransparency);
    m_translucentSidebar = new QCheckBox(i18n("Translucent sidebar (show the desktop behind it)"), appearance);
    m_translucentSidebar->setChecked(Theme::self()->translucentSidebar());
    af->addRow(QString(), m_translucentSidebar);
    layout->addWidget(appearance);

    auto *behaviour = new QGroupBox(i18n("Behavior"), this);
    auto *bf = new QFormLayout(behaviour);
    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("General"));
    m_home = new QLineEdit(g.readEntry("HomeUrl", QDir::homePath()), behaviour);
    bf->addRow(i18n("New windows open:"), m_home);
    m_perFolder = new QCheckBox(i18n("Remember view settings for each folder"), behaviour);
    m_perFolder->setChecked(g.readEntry("ViewPropsPerFolder", true));
    bf->addRow(QString(), m_perFolder);
    layout->addWidget(behaviour);

    auto *def = new QGroupBox(i18n("Default File Manager"), this);
    auto *dl = new QVBoxLayout(def);
    auto *state = new QLabel(def);
    state->setWordWrap(true);
    auto *toggle = new QPushButton(def);
    auto refresh = [state, toggle]() {
        const bool on = DefaultFileManager::isEnabled();
        state->setText(on ? i18n("Scouter opens folders and answers “Show in folder” requests from other apps.")
                          : i18n("Another application (usually Dolphin) opens folders and “Show in folder” requests."));
        toggle->setText(on ? i18n("Stop Using Scouter as the Default File Manager") : i18n("Make Scouter the Default File Manager"));
        toggle->setIcon(QIcon::fromTheme(on ? QStringLiteral("edit-undo") : QStringLiteral("system-file-manager")));
    };
    refresh();
    connect(toggle, &QPushButton::clicked, this, [this, refresh]() {
        QString error;
        const bool ok = DefaultFileManager::isEnabled() ? DefaultFileManager::disable(&error) : DefaultFileManager::enable(&error);
        if (!ok) {
            KMessageBox::error(this, error);
        } else if (!error.isEmpty()) {
            KMessageBox::information(this, error);
        }
        refresh();
    });
    dl->addWidget(state);
    dl->addWidget(toggle);
    layout->addWidget(def);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        apply();
        accept();
    });
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void SettingsDialog::apply()
{
    KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("General"));
    g.writeEntry("HomeUrl", m_home->text());
    g.writeEntry("ViewPropsPerFolder", m_perFolder->isChecked());
    g.sync();
    Theme::self()->setReduceTransparency(m_reduceTransparency->isChecked());
    Theme::self()->setTranslucentSidebar(m_translucentSidebar->isChecked());
    Theme::self()->setMode(Theme::Mode(m_theme->currentIndex()));
}
