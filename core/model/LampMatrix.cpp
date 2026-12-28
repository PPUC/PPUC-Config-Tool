#include "model/LampMatrix.h"

#include <algorithm>
#include <array>
#include <string>

#include "model/BoardTypes.h"
#include "model/Schema.h"

namespace ppucconfig::model {

namespace {

constexpr int kColumns = 8;

struct Counting {
    std::string_view platform;
    int rows;
    enum { WpcTens, ByColumn, ByRow } order;
    // The board has a socket for the machine's column connector, and it ends at the first column.
    bool fromHi8 = false;
};

// The manuals' lamp matrix charts: 18 V columns by ground rows. A Whitestar and a SAM count along
// the rows (1 to 8 are the first row), the others along the columns.
constexpr std::array<Counting, 9> kCountings = {{
    {"WPC", 8, Counting::WpcTens, true},
    {"SYS3", 8, Counting::ByColumn},
    {"SYS4", 8, Counting::ByColumn},
    {"SYS6", 8, Counting::ByColumn},
    {"SYS7", 8, Counting::ByColumn},
    {"SYS11", 8, Counting::ByColumn},
    {"DE", 8, Counting::ByColumn},
    {"WHITESTAR", 10, Counting::ByRow},
    {"SAM", 10, Counting::ByRow, true},
}};

const Counting* countingOf(std::string_view platform)
{
    const auto it = std::find_if(kCountings.begin(), kCountings.end(),
                                 [&](const Counting& c) { return c.platform == platform; });
    return it == kCountings.end() ? nullptr : &*it;
}

} // namespace

std::optional<int> lampMatrixRows(std::string_view platform)
{
    const Counting* counting = countingOf(platform);
    return counting ? std::optional<int>(counting->rows) : std::nullopt;
}

std::string_view lampMatrixColumns(std::string_view platform)
{
    const Counting* counting = countingOf(platform);
    return counting && counting->fromHi8 ? "hi8" : "hi1";
}

std::string lampMatrixColumns(const Game& game, const Component& matrix)
{
    const std::string own = textField(matrix.fields, "columns");
    return own.empty() ? std::string(lampMatrixColumns(lampMatrixPlatform(game))) : own;
}

std::optional<int64_t> lampMatrixPosition(std::string_view platform, int64_t number, int rows,
                                          std::string_view columns)
{
    const Counting* counting = countingOf(platform);
    if (!counting || number < 1) {
        return std::nullopt;
    }
    int64_t column = 0;
    int64_t row = 0;
    switch (counting->order) {
    case Counting::WpcTens:
        column = number / 10 - 1;
        row = number % 10 - 1;
        break;
    case Counting::ByColumn:
        column = (number - 1) / counting->rows;
        row = (number - 1) % counting->rows;
        break;
    case Counting::ByRow:
        column = (number - 1) % kColumns;
        row = (number - 1) / kColumns;
        break;
    }
    if (column < 0 || column >= kColumns || row < 0 || row >= counting->rows || row >= rows) {
        return std::nullopt;
    }
    if (columns == "hi8") {
        column = kColumns - 1 - column;
    }
    return column * rows + row;
}

std::string lampMatrixPlatform(const Game& game)
{
    const value::Value* name = fieldAt(game.game().fields, "ioBoards.platform");
    return name && name->isScalar() ? name->text() : std::string();
}

std::optional<int64_t> lampMatrixPosition(const Game& game, const Component& lamp)
{
    const Component* matrix = lamp.kind == ComponentKind::MatrixLamp
                                  ? game.find(textField(lamp.fields, "matrix"))
                                  : nullptr;
    const Component* board = matrix ? game.find(textField(matrix->fields, "board")) : nullptr;
    if (!board) {
        return std::nullopt;
    }
    const int rows = static_cast<int>(intField(matrix->fields, "rows"));
    if (matrixPositions(textField(board->fields, "type"), true, rows) == 0) {
        return std::nullopt;
    }
    return lampMatrixPosition(lampMatrixPlatform(game), intField(lamp.fields, "number"), rows,
                              lampMatrixColumns(game, *matrix));
}

int misplacedLamps(const Game& game, const Component& matrix)
{
    int count = 0;
    for (const Component* lamp : game.childrenOf(matrix.id, ComponentKind::MatrixLamp)) {
        const std::optional<int64_t> position = lampMatrixPosition(game, *lamp);
        if (isEnabled(lamp->fields) && position &&
            *position != intField(lamp->fields, "port", -1)) {
            ++count;
        }
    }
    return count;
}

void followLampNumber(const Game& game, const Component& before, const Game& now,
                      Component& after)
{
    const std::optional<int64_t> was = lampMatrixPosition(game, before);
    if (was && *was != intField(before.fields, "port", -1)) {
        return;
    }
    if (const std::optional<int64_t> position = lampMatrixPosition(now, after)) {
        after.fields.set("port", value::Value::integer(*position));
    }
}

} // namespace ppucconfig::model
