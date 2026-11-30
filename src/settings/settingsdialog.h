#pragma once

#include <QDialog>

class QComboBox;
class QCheckBox;
class QLineEdit;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

private:
    void apply();

    QComboBox *m_theme;
    QCheckBox *m_reduceTransparency;
    QCheckBox *m_translucentSidebar;
    QCheckBox *m_perFolder;
    QLineEdit *m_home;
};
