#include "SettingsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QVBoxLayout>

#include <algorithm>

#include "Translations.h"

namespace ppucconfig::app {

SettingsDialog::SettingsDialog(Theme theme, const QString& language, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Settings"));
    setObjectName(QStringLiteral("settingsDialog"));

    auto* appearance = new QGroupBox(tr("Appearance"), this);
    m_theme = new QComboBox(appearance);
    m_theme->addItem(tr("Follow the system"), static_cast<int>(Theme::System));
    m_theme->addItem(tr("Light"), static_cast<int>(Theme::Light));
    m_theme->addItem(tr("Dark"), static_cast<int>(Theme::Dark));
    m_theme->setCurrentIndex(std::max(0, m_theme->findData(static_cast<int>(theme))));
    m_theme->setToolTip(tr("Light or dark whatever the operating system uses, or as it does"));

    m_language = new QComboBox(appearance);
    m_language->addItem(tr("Follow the system"), QString());
    for (const QString& code : availableLanguages()) {
        m_language->addItem(languageName(code), code);
    }
    m_language->setCurrentIndex(std::max(0, m_language->findData(language)));
    m_language->setToolTip(
        tr("Language of the menus, forms and the handbook, from the next start"));

    auto* form = new QFormLayout(appearance);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Theme"), m_theme);
    form->addRow(tr("Language"), m_language);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(appearance);
    layout->addStretch(1);
    layout->addWidget(buttons);
    resize(420, sizeHint().height());
}

Theme SettingsDialog::theme() const
{
    return static_cast<Theme>(m_theme->currentData().toInt());
}

QString SettingsDialog::language() const
{
    return m_language->currentData().toString();
}

} // namespace ppucconfig::app
