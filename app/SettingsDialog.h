#pragma once

#include <QDialog>
#include <QString>

#include "Appearance.h"

class QComboBox;

namespace ppucconfig::app {

// The tool's settings, after ColorizingDMD's Settings dialog: the theme (light, dark or as the
// system has it) and the language of the user interface. It only shows and collects them; the
// caller stores and applies what it returns.
class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    // `language` as Translations.h has it: empty to follow the system.
    SettingsDialog(Theme theme, const QString& language, QWidget* parent = nullptr);

    [[nodiscard]] Theme theme() const;
    [[nodiscard]] QString language() const;

    // For the tests.
    [[nodiscard]] QComboBox* themeBox() const { return m_theme; }
    [[nodiscard]] QComboBox* languageBox() const { return m_language; }

private:
    QComboBox* m_theme = nullptr;
    QComboBox* m_language = nullptr;
};

} // namespace ppucconfig::app
