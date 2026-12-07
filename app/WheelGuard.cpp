#include "WheelGuard.h"

#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QScrollBar>

namespace ppucconfig::app {

namespace {

// The field a wheel event over `object` would change: a number box, a list or
// a slider, or the one whose line edit it is. Scroll bars are what the wheel is
// for, and stay as they are.
QWidget* guardedField(QObject* object)
{
    auto* widget = qobject_cast<QWidget*>(object);
    for (int depth = 0; widget != nullptr && depth < 2; ++depth, widget = widget->parentWidget()) {
        if (qobject_cast<QScrollBar*>(widget)) {
            return nullptr;
        }
        if (qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QComboBox*>(widget) ||
            qobject_cast<QAbstractSlider*>(widget)) {
            return widget;
        }
    }
    return nullptr;
}

class WheelGuard : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Polish) {
            // A field does not take the focus from the wheel, only from a click
            // or Tab.
            if (QWidget* field = guardedField(watched);
                field == watched && field->focusPolicy() == Qt::WheelFocus) {
                field->setFocusPolicy(Qt::StrongFocus);
            }
        } else if (event->type() == QEvent::Wheel) {
            if (QWidget* field = guardedField(watched); field != nullptr && !field->hasFocus()) {
                // Not delivered to the field; ignored, it goes on to the page
                // around it, which scrolls.
                event->ignore();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

void installWheelGuard()
{
    static WheelGuard* guard = nullptr;
    if (guard == nullptr && qApp != nullptr) {
        guard = new WheelGuard(qApp);
        qApp->installEventFilter(guard);
    }
}

} // namespace ppucconfig::app
