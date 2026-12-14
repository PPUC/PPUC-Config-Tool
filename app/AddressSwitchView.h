#pragma once

#include <QWidget>

#include <cstdint>
#include <string>
#include <vector>

#include "model/BoardTypes.h"

class QLabel;

namespace ppucconfig::app {

// The address DIP switch of a board as it must be set for its number (model::addressSwitches()):
// the four switches with their PCB labels 1 to 4 and ON at the top, as on the board, and a line
// that says it in words. A number the switch cannot be set to is said in red instead; a virtual
// board has no switch to set.
class AddressSwitchView : public QWidget {
    Q_OBJECT

public:
    explicit AddressSwitchView(QWidget* parent = nullptr);

    void setBoard(const std::string& boardType, int64_t number, bool isVirtual);

    // For the tests: the switches drawn (empty when none is) and the line beside them.
    [[nodiscard]] const std::vector<model::AddressSwitch>& switches() const;
    [[nodiscard]] QString caption() const;

private:
    class Picture;
    Picture* m_picture = nullptr;
    QLabel* m_caption = nullptr;
};

} // namespace ppucconfig::app
