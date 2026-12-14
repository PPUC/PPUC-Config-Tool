#include "BoardPicture.h"

#include <QDialog>
#include <QMouseEvent>
#include <QVBoxLayout>

#include "ZoomPicture.h"
#include "model/BoardTypes.h"

namespace ppucconfig::app {

BoardPicture::BoardPicture(QWidget* parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("boardPicture"));
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tr("Click to see the board large."));
    hide();
}

QPixmap BoardPicture::photo(const std::string& boardType)
{
    // An empty type is an IO_16_8_1, as libppuc judges it.
    const model::BoardType* type = model::boardType(boardType);
    if (!type) {
        return {};
    }
    return QPixmap(QStringLiteral(":/boards/%1.jpg").arg(QString::fromStdString(type->name)));
}

void BoardPicture::setBoard(const std::string& boardType, bool isVirtual)
{
    const QPixmap full = isVirtual ? QPixmap() : photo(boardType);
    if (full.isNull()) {
        m_type.clear();
        clear();
        hide();
        return;
    }
    m_type = QString::fromStdString(model::boardType(boardType)->name);
    const qreal ratio = devicePixelRatioF();
    QPixmap thumbnail = full.scaledToWidth(qRound(kThumbnailWidth * ratio), Qt::SmoothTransformation);
    thumbnail.setDevicePixelRatio(ratio);
    setPixmap(thumbnail);
    show();
}

void BoardPicture::mouseReleaseEvent(QMouseEvent* event)
{
    QLabel::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton || m_type.isEmpty()) {
        return;
    }
    auto* dialog = new QDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(m_type);
    auto* layout = new QVBoxLayout(dialog);
    auto* picture = new ZoomPicture(dialog);
    picture->setLeftButtonPans(true);
    picture->setPicture(photo(m_type.toStdString()));
    layout->addWidget(picture);
    dialog->resize(900, 720);
    dialog->show();
}

} // namespace ppucconfig::app
