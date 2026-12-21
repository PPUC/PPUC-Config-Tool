#include "ColorEdit.h"

#include <QColorDialog>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpressionValidator>
#include <QToolButton>

namespace ppucconfig::app {

namespace {

QStringList& colorsOfTheGame()
{
    static QStringList colors;
    return colors;
}

bool isColorText(const QString& text)
{
    static const QRegularExpression pattern(QStringLiteral("^([0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})$"));
    return pattern.match(text).hasMatch();
}

} // namespace

ColorEdit::ColorEdit(QWidget* parent)
    : QWidget(parent)
    , m_text(new QLineEdit(this))
    , m_swatch(new QToolButton(this))
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_swatch->setObjectName(QStringLiteral("colorSwatch"));
    m_swatch->setToolTip(tr("Pick a color"));
    m_swatch->setIconSize(QSize(18, 18));
    m_text->setObjectName(QStringLiteral("colorText"));
    m_text->setPlaceholderText(tr("RRGGBB, or WWRRGGBB on a string with white"));
    m_text->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[0-9A-Fa-f]{0,8}")), m_text));
    m_text->setMaxLength(8);
    layout->addWidget(m_swatch);
    layout->addWidget(m_text, 1);
    setFocusProxy(m_text);

    connect(m_swatch, &QToolButton::clicked, this, &ColorEdit::pick);
    connect(m_text, &QLineEdit::textEdited, this, [this](const QString& text) {
        updateSwatch();
        if (isColorText(text)) {
            Q_EMIT colorEdited(text.toUpper());
        }
    });
    updateSwatch();
}

void ColorEdit::setColor(const QString& text)
{
    m_text->setText(text);
    updateSwatch();
}

QString ColorEdit::color() const
{
    return m_text->text().toUpper();
}

void ColorEdit::pick()
{
    // The game's colors as the dialog's custom colors (it has 16 places).
    const QStringList& colors = colorsOfTheGame();
    for (int i = 0; i < QColorDialog::customCount(); ++i) {
        const QColor color = i < colors.size() ? toColor(colors[i]) : QColor(Qt::white);
        QColorDialog::setCustomColor(i, color.isValid() ? color : QColor(Qt::white));
    }
    QColor initial = toColor(m_text->text());
    const QColor chosen = QColorDialog::getColor(initial.isValid() ? initial : QColor(Qt::white),
                                                 this, tr("LED Color"));
    if (!chosen.isValid()) {
        return;
    }
    const QString text = toText(chosen, m_text->text());
    if (text != color()) {
        m_text->setText(text);
        updateSwatch();
        Q_EMIT colorEdited(text);
    }
}

void ColorEdit::setGameColors(const QStringList& colors)
{
    colorsOfTheGame() = colors;
}

const QStringList& ColorEdit::gameColors()
{
    return colorsOfTheGame();
}

QColor ColorEdit::toColor(const QString& text)
{
    if (!isColorText(text)) {
        return {};
    }
    return QColor(QLatin1Char('#') + text.right(6));
}

QString ColorEdit::toText(const QColor& color, const QString& previous)
{
    QString rgb = color.name(QColor::HexRgb).mid(1).toUpper();
    if (previous.size() == 8 && isColorText(previous)) {
        rgb.prepend(previous.left(2).toUpper());
    }
    return rgb;
}

QIcon ColorEdit::swatch(const QString& text, int size, bool round)
{
    // At twice the size, sharp on a Retina screen; a circle needs it.
    constexpr int kScale = 2;
    QPixmap pixmap(size * kScale, size * kScale);
    pixmap.setDevicePixelRatio(kScale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, round);
    const QColor color = toColor(text);
    painter.setPen(QColor(0x80, 0x80, 0x80));
    if (color.isValid()) {
        painter.setBrush(color);
    } else {
        painter.setBrush(Qt::NoBrush);
    }
    if (round) {
        painter.drawEllipse(QRectF(0.5, 0.5, size - 1, size - 1));
    } else {
        painter.drawRect(0, 0, size - 1, size - 1);
    }
    if (!color.isValid()) {
        // Within the circle: from corner to corner of the square inside it.
        const qreal inset = round ? (size - 1) * 0.15 : 0;
        painter.drawLine(QPointF(inset, size - 1 - inset), QPointF(size - 1 - inset, inset));
    }
    return QIcon(pixmap);
}

void ColorEdit::updateSwatch()
{
    m_swatch->setIcon(swatch(m_text->text(), 18));
}

} // namespace ppucconfig::app
