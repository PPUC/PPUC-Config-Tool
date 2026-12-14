#pragma once

#include <QLabel>
#include <QPixmap>

#include <string>

namespace ppucconfig::app {

// A photo of a board of the type, small, beside the board form's type: which board this is, the
// address switch and the connectors where they are on it. A click shows it large, to zoom. A
// virtual board, or a type without a photo, shows none.
class BoardPicture : public QLabel {
    Q_OBJECT

public:
    explicit BoardPicture(QWidget* parent = nullptr);

    void setBoard(const std::string& boardType, bool isVirtual);

    // The photo of a board type (":/boards/<type>.jpg"), null when there is none.
    [[nodiscard]] static QPixmap photo(const std::string& boardType);
    // For the tests: the type whose photo is shown, empty when none is.
    [[nodiscard]] const QString& shownType() const { return m_type; }

    static constexpr int kThumbnailWidth = 220;

protected:
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QString m_type;
};

} // namespace ppucconfig::app
