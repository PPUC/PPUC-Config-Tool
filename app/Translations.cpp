#include "Translations.h"

#include <QCoreApplication>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

#include <clocale>

namespace ppucconfig::app {

namespace {

const QString kLanguageKey = QStringLiteral("appearance/language");

QString g_currentLanguage = QStringLiteral("en");

// Loads the file from the resources (see app/CMakeLists.txt) and installs it.
bool install(const QString& file)
{
    auto* translator = new QTranslator(QCoreApplication::instance());
    if (!translator->load(file, QStringLiteral(":/i18n"))) {
        delete translator;
        return false;
    }
    QCoreApplication::installTranslator(translator);
    return true;
}

} // namespace

QStringList availableLanguages()
{
    return {QStringLiteral("en"), QStringLiteral("de")};
}

QString languageName(const QString& language)
{
    QString name = QLocale(language).nativeLanguageName();
    if (!name.isEmpty()) {
        name[0] = name[0].toUpper();
    }
    return name;
}

QString loadLanguage()
{
    const QString language = QSettings().value(kLanguageKey).toString();
    return availableLanguages().contains(language) ? language : QString();
}

void saveLanguage(const QString& language)
{
    if (language.isEmpty()) {
        QSettings().remove(kLanguageKey);
    } else {
        QSettings().setValue(kLanguageKey, language);
    }
}

void installTranslations()
{
    QString language = loadLanguage();
    if (language.isEmpty()) {
        // The first of the system's languages that there is; English otherwise.
        language = QStringLiteral("en");
        for (const QString& name : QLocale::system().uiLanguages()) {
            const QString code = name.left(2).toLower();
            if (availableLanguages().contains(code)) {
                language = code;
                break;
            }
        }
    }
    if (language == QStringLiteral("en")) {
        g_currentLanguage = language;
        return;
    }
    if (install(QStringLiteral("configtool_") + language)) {
        g_currentLanguage = language;
        // Qt's own texts (standard buttons, file dialogs); built in when the Qt of the build has
        // them.
        install(QStringLiteral("qtbase_") + language);
    }
}

QString currentLanguage()
{
    return g_currentLanguage;
}

QString translated(const text::Message& message)
{
    if (message.literal) {
        return QString::fromStdString(message.pattern);
    }
    const QString pattern = QCoreApplication::translate(text::kContext, message.pattern.c_str());
    QStringList args;
    args.reserve(static_cast<qsizetype>(message.args.size()));
    for (const text::Message& arg : message.args) {
        args << translated(arg);
    }
    // As text::fill(): %1 to %9, one pass, so that a "%" in an argument is left alone.
    QString out;
    out.reserve(pattern.size());
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c == QLatin1Char('%') && i + 1 < pattern.size()) {
            const QChar digit = pattern.at(i + 1);
            const qsizetype index = digit.unicode() - u'1';
            if (digit >= QLatin1Char('1') && digit <= QLatin1Char('9') && index < args.size()) {
                out += args.at(index);
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

QStringList translated(const std::vector<text::Message>& messages)
{
    QStringList result;
    for (const text::Message& message : messages) {
        result << translated(message);
    }
    return result;
}

QString translated(const text::Message& message, const std::string& english)
{
    return message.empty() ? QString::fromStdString(english) : translated(message);
}

void keepNumbersInTheCLocale()
{
    std::setlocale(LC_NUMERIC, "C");
}

} // namespace ppucconfig::app
