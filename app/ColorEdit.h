#pragma once

#include <QColor>
#include <QStringList>
#include <QWidget>

class QLineEdit;
class QToolButton;

namespace ppucconfig::app {

// An LED color as the files write it, RRGGBB or WWRRGGBB (a string with a white channel): the
// text, and a swatch that opens a color picker. The picker offers the game's colors, so that the
// same red stays the same red.
class ColorEdit : public QWidget {
    Q_OBJECT

public:
    explicit ColorEdit(QWidget* parent = nullptr);

    void setColor(const QString& text);
    [[nodiscard]] QString color() const;
    // Opens the picker, as a click on the swatch does.
    void pick();

    // The colors the picker offers besides its own: the game's, set by the window.
    static void setGameColors(const QStringList& colors);
    [[nodiscard]] static const QStringList& gameColors();

    // The RGB part of a color text; invalid when it is none.
    [[nodiscard]] static QColor toColor(const QString& text);
    // A color as RRGGBB, with the white of `previous` kept in front when it had one.
    [[nodiscard]] static QString toText(const QColor& color, const QString& previous = {});
    // A small square of the color, for tables; round, an LED's in the tree.
    [[nodiscard]] static QIcon swatch(const QString& text, int size = 14, bool round = false);

Q_SIGNALS:
    // The user changed the color, by typing a valid one or picking one.
    void colorEdited(const QString& text);

private:
    void updateSwatch();

    QLineEdit* m_text = nullptr;
    QToolButton* m_swatch = nullptr;
};

} // namespace ppucconfig::app
