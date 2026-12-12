#include "Appearance.h"

#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPalette>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace ppucconfig::app {

namespace {

const QString kThemeKey = QStringLiteral("appearance/theme");

// What the application looked like before a theme was applied, to go back to.
struct Original {
    QString styleName;
    QPalette palette;
};

const Original& original()
{
    static const Original value{QApplication::style()->name(), QApplication::palette()};
    return value;
}

// Whether a palette of our own is set, which then has to go again.
bool g_paletteSet = false;

void setStyleNamed(const QString& name)
{
    if (QApplication::style()->name().compare(name, Qt::CaseInsensitive) == 0) {
        return;
    }
    if (QStyle* style = QStyleFactory::create(name)) {
        QApplication::setStyle(style);
    }
}

QPalette darkPalette()
{
    QPalette palette;
    const QColor window(45, 45, 48);
    const QColor base(30, 30, 32);
    const QColor text(225, 225, 225);
    const QColor disabledText(127, 127, 127);
    const QColor highlight(42, 130, 218);
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::ToolTipBase, window);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::PlaceholderText, disabledText);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, window);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, highlight);
    palette.setColor(QPalette::Highlight, highlight);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Light, window.lighter(150));
    palette.setColor(QPalette::Midlight, window.lighter(125));
    palette.setColor(QPalette::Mid, window.darker(120));
    palette.setColor(QPalette::Dark, window.darker(150));
    palette.setColor(QPalette::Shadow, Qt::black);
    for (const QPalette::ColorRole role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        palette.setColor(QPalette::Disabled, role, disabledText);
    }
    palette.setColor(QPalette::Disabled, QPalette::Highlight, window.lighter(130));
    return palette;
}

void restoreOriginalPalette()
{
    // Only a palette set here goes: setting one at all would stop the application following
    // the system's changes.
    if (g_paletteSet) {
        QApplication::setPalette(original().palette);
        g_paletteSet = false;
    }
}

} // namespace

Theme loadTheme()
{
    const QString value = QSettings().value(kThemeKey).toString();
    if (value == QStringLiteral("light")) {
        return Theme::Light;
    }
    if (value == QStringLiteral("dark")) {
        return Theme::Dark;
    }
    return Theme::System;
}

void saveTheme(Theme theme)
{
    QSettings().setValue(kThemeKey, theme == Theme::Light  ? QStringLiteral("light")
                                    : theme == Theme::Dark ? QStringLiteral("dark")
                                                           : QStringLiteral("system"));
}

bool isDarkThemeShown()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

void applyTheme(Theme theme)
{
    (void)original();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    const Qt::ColorScheme wanted = theme == Theme::Light  ? Qt::ColorScheme::Light
                                   : theme == Theme::Dark ? Qt::ColorScheme::Dark
                                                          : Qt::ColorScheme::Unknown;
    QGuiApplication::styleHints()->setColorScheme(wanted);
    const bool platformFollows = QGuiApplication::styleHints()->colorScheme() == wanted;
#else
    // Before Qt 6.8 (Ubuntu 24.04 has 6.4) an application cannot ask the platform for a scheme:
    // a theme other than the system's is always Fusion with a palette of its own.
    const bool platformFollows = false;
#endif
    if (theme == Theme::System || platformFollows) {
        // The platform's palette follows the scheme.
        setStyleNamed(original().styleName);
        restoreOriginalPalette();
        return;
    }
    // The platform did not take the request: Fusion with a palette of its own.
    setStyleNamed(QStringLiteral("Fusion"));
    QApplication::setPalette(theme == Theme::Dark ? darkPalette()
                                                  : QApplication::style()->standardPalette());
    g_paletteSet = true;
}

namespace {

// Turns a group box's title into a heading inside it, once, when the box is first shown.
class SectionHeadings : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Polish) {
            if (auto* box = qobject_cast<QGroupBox*>(watched)) {
                convert(box);
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    static void convert(QGroupBox* box)
    {
        if (box->title().isEmpty() || box->isCheckable() || !box->layout()) {
            return;
        }
        auto* heading = new QLabel(box->title(), box);
        heading->setObjectName(QStringLiteral("sectionHeading"));
        QFont font = heading->font();
        font.setBold(true);
        font.setPointSizeF(font.pointSizeF() * 1.25);
        heading->setFont(font);
        heading->setToolTip(box->toolTip());
        auto* boxLayout = qobject_cast<QBoxLayout*>(box->layout());
        if (boxLayout && (boxLayout->direction() == QBoxLayout::LeftToRight ||
                          boxLayout->direction() == QBoxLayout::RightToLeft)) {
            // Side by side: the parts move into a row of their own, the heading above it.
            auto* row = new QHBoxLayout;
            row->setDirection(boxLayout->direction());
            row->setContentsMargins(0, 0, 0, 0);
            row->setSpacing(boxLayout->spacing());
            while (QLayoutItem* item = boxLayout->takeAt(0)) {
                row->addItem(item);
            }
            const QMargins margins = boxLayout->contentsMargins();
            delete boxLayout;
            auto* column = new QVBoxLayout(box);
            column->setContentsMargins(margins);
            column->addWidget(heading);
            column->addLayout(row);
        } else if (boxLayout) {
            boxLayout->insertWidget(0, heading);
        } else if (auto* form = qobject_cast<QFormLayout*>(box->layout())) {
            form->insertRow(0, heading);
        } else {
            // A grid or another layout: left with its title.
            delete heading;
            return;
        }
        // Kept for whoever asks the box what it is (accessibility, tests).
        box->setProperty("sectionTitle", box->title());
        box->setTitle(QString());
    }
};

} // namespace

void installSectionHeadings()
{
    static SectionHeadings* filter = nullptr;
    if (!filter && qApp) {
        filter = new SectionHeadings(qApp);
        qApp->installEventFilter(filter);
    }
}

} // namespace ppucconfig::app
