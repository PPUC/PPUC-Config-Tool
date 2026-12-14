#include "AddressSwitchView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>

#include "Translations.h"

namespace ppucconfig::app {

namespace {

// The picture's geometry, in pixels: four slide switches in a red body, as on the boards.
constexpr int kPad = 10;
constexpr int kTop = 18;
constexpr int kBottom = 18;
constexpr int kSlotWidth = 16;
constexpr int kSlotHeight = 30;
constexpr int kGap = 8;
constexpr int kBodyWidth =
    2 * kPad + model::kAddressSwitchCount * kSlotWidth + (model::kAddressSwitchCount - 1) * kGap;
constexpr int kBodyHeight = kTop + kSlotHeight + kBottom;
constexpr int kLabelHeight = 16;

} // namespace

class AddressSwitchView::Picture : public QWidget {
public:
    explicit Picture(QWidget* parent)
        : QWidget(parent)
    {
        setFixedSize(kBodyWidth + 2, kBodyHeight + kLabelHeight + 2);
    }

    std::vector<model::AddressSwitch> switches;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (switches.empty()) {
            return;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF body(1, 1, kBodyWidth, kBodyHeight);
        painter.setPen(QPen(QColor(0x7a, 0x1c, 0x14), 1));
        painter.setBrush(QColor(0xc6, 0x32, 0x28));
        painter.drawRoundedRect(body, 4, 4);

        QFont small = font();
        small.setPixelSize(10);
        small.setBold(true);
        painter.setFont(small);
        painter.setPen(Qt::white);
        // "ON" and its arrow, as printed on the switch: ON is up.
        const QRectF on(body.left() + 4, body.top() + 2, 30, kTop - 4);
        painter.drawText(on, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ON"));
        const qreal arrowX = on.left() + 24;
        QPainterPath arrow;
        arrow.moveTo(arrowX, on.top() + 1);
        arrow.lineTo(arrowX - 4, on.top() + 7);
        arrow.lineTo(arrowX + 4, on.top() + 7);
        arrow.closeSubpath();
        painter.fillPath(arrow, Qt::white);
        painter.drawLine(QPointF(arrowX, on.top() + 7), QPointF(arrowX, on.bottom()));

        for (std::size_t i = 0; i < switches.size(); ++i) {
            const model::AddressSwitch& position = switches[i];
            painter.setOpacity(position.read ? 1.0 : 0.45);
            const qreal x = body.left() + kPad + static_cast<qreal>(i) * (kSlotWidth + kGap);
            const QRectF slot(x, body.top() + kTop, kSlotWidth, kSlotHeight);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0x4a, 0x12, 0x0e));
            painter.drawRect(slot);
            const qreal knobHeight = kSlotHeight / 2.0 - 2;
            const QRectF knob(slot.left() + 2,
                              position.on ? slot.top() + 2 : slot.bottom() - 2 - knobHeight,
                              kSlotWidth - 4, knobHeight);
            painter.setBrush(QColor(0xf4, 0xf4, 0xf0));
            painter.drawRect(knob);
            painter.setPen(Qt::white);
            painter.drawText(QRectF(x, slot.bottom() + 1, kSlotWidth, kBottom - 2),
                             Qt::AlignCenter, QString::number(position.label));
        }
        painter.setOpacity(1.0);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(QRectF(body.left(), body.bottom() + 1, body.width(), kLabelHeight),
                         Qt::AlignCenter, QStringLiteral("ADDRESS"));
    }
};

AddressSwitchView::AddressSwitchView(QWidget* parent)
    : QWidget(parent)
    , m_picture(new Picture(this))
    , m_caption(new QLabel(this))
{
    setObjectName(QStringLiteral("addressSwitch"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_picture, 0, Qt::AlignTop);
    m_caption->setWordWrap(true);
    m_caption->setTextFormat(Qt::PlainText);
    layout->addWidget(m_caption, 1);
}

void AddressSwitchView::setBoard(const std::string& boardType, int64_t number, bool isVirtual)
{
    m_picture->switches = isVirtual ? std::vector<model::AddressSwitch>()
                                    : model::addressSwitches(boardType, number);
    m_picture->setVisible(!m_picture->switches.empty());
    m_picture->update();
    m_caption->setStyleSheet(QString());
    if (isVirtual) {
        m_caption->setText(tr("A virtual board is the host's: there is no address switch to set."));
        return;
    }
    if (m_picture->switches.empty()) {
        m_caption->setStyleSheet(QStringLiteral("color: #b02020;"));
        m_caption->setText(translated(model::addressRefusal(boardType, number)));
        return;
    }
    QStringList on;
    QStringList off;
    QStringList unread;
    for (const model::AddressSwitch& position : m_picture->switches) {
        (position.on ? on : off).append(QString::number(position.label));
        if (!position.read) {
            unread.append(QString::number(position.label));
        }
    }
    const QString none = tr("none");
    QString text = tr("Set the DIP switch marked ADDRESS on the board: ON %1, OFF %2.")
                       .arg(on.isEmpty() ? none : on.join(QStringLiteral(", ")),
                            off.isEmpty() ? none : off.join(QStringLiteral(", ")));
    if (!unread.isEmpty()) {
        text += QLatin1Char(' ') +
                tr("The board does not read switch %1; leave it OFF.")
                    .arg(unread.join(QStringLiteral(", ")));
    }
    m_caption->setText(text);
}

const std::vector<model::AddressSwitch>& AddressSwitchView::switches() const
{
    return m_picture->switches;
}

QString AddressSwitchView::caption() const
{
    return m_caption->text();
}

} // namespace ppucconfig::app
