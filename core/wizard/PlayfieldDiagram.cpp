#include "wizard/PlayfieldDiagram.h"

#include <cmath>
#include <cstdio>

namespace ppucconfig::wizard {

using value::Value;

const std::vector<CornerName>& cornerNames()
{
    static const std::vector<CornerName> names = {
        {"flipperLeft", {0.0, 0.0}},
        {"flipperRight", {1.0, 0.0}},
        {"farRight", {1.0, 1.0}},
        {"farLeft", {0.0, 1.0}},
    };
    return names;
}

const std::vector<DiagramKind>& diagramKinds()
{
    static const std::vector<DiagramKind> kinds = {
        {"switches", "Switch Locations", "switches"},
        {"lamps", "Lamp Locations", "lamps"},
        {"coils", "Solenoid/Flashlamp Locations", "solenoids"},
    };
    return kinds;
}

const DiagramKind* diagramKind(std::string_view key)
{
    for (const DiagramKind& kind : diagramKinds()) {
        if (key == kind.key) {
            return &kind;
        }
    }
    return nullptr;
}

std::string locationFolder()
{
    return std::string(model::kProjectMediaFolder) + "locations/";
}

namespace {

Point& cornerOf(Corners& corners, std::size_t index)
{
    switch (index) {
    case 0:
        return corners.flipperLeft;
    case 1:
        return corners.flipperRight;
    case 2:
        return corners.farRight;
    default:
        return corners.farLeft;
    }
}

const Point& cornerOf(const Corners& corners, std::size_t index)
{
    return cornerOf(const_cast<Corners&>(corners), index);
}

} // namespace

Point playfieldToImage(const Corners& corners, Point playfield)
{
    // Along the flipper edge and along the far edge, then between the two.
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    const Point near = {lerp(corners.flipperLeft.x, corners.flipperRight.x, playfield.x),
                        lerp(corners.flipperLeft.y, corners.flipperRight.y, playfield.x)};
    const Point far = {lerp(corners.farLeft.x, corners.farRight.x, playfield.x),
                       lerp(corners.farLeft.y, corners.farRight.y, playfield.x)};
    return {lerp(near.x, far.x, playfield.y), lerp(near.y, far.y, playfield.y)};
}

std::optional<Point> imageToPlayfield(const Corners& corners, Point image)
{
    // playfieldToImage() is P(u, v) = A + u (B - A) + v (D - A) + u v (A - B + C - D). Newton's
    // method solves it for (u, v): for any outline that is not folded over itself it converges
    // in a handful of steps from the middle, and it needs no case for a rectangle (where the
    // closed form's quadratic degenerates to a linear equation).
    const Point& a = corners.flipperLeft;
    const Point& b = corners.flipperRight;
    const Point& c = corners.farRight;
    const Point& d = corners.farLeft;
    const Point e = {a.x - b.x + c.x - d.x, a.y - b.y + c.y - d.y};
    double u = 0.5;
    double v = 0.5;
    for (int step = 0; step < 50; ++step) {
        const Point p = playfieldToImage(corners, {u, v});
        const double fx = p.x - image.x;
        const double fy = p.y - image.y;
        if (std::abs(fx) < 1e-12 && std::abs(fy) < 1e-12) {
            return Point{u, v};
        }
        const double dux = (b.x - a.x) + v * e.x;
        const double duy = (b.y - a.y) + v * e.y;
        const double dvx = (d.x - a.x) + u * e.x;
        const double dvy = (d.y - a.y) + u * e.y;
        const double determinant = dux * dvy - dvx * duy;
        if (std::abs(determinant) < 1e-15) {
            return std::nullopt;
        }
        u -= (fx * dvy - fy * dvx) / determinant;
        v -= (fy * dux - fx * duy) / determinant;
        if (!std::isfinite(u) || !std::isfinite(v)) {
            return std::nullopt;
        }
    }
    const Point p = playfieldToImage(corners, {u, v});
    if (std::abs(p.x - image.x) < 1e-9 && std::abs(p.y - image.y) < 1e-9) {
        return Point{u, v};
    }
    return std::nullopt;
}

Corners uprightCorners()
{
    return {{0.0, 1.0}, {1.0, 1.0}, {1.0, 0.0}, {0.0, 0.0}};
}

std::string coordinateText(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4f", value);
    std::string result = text;
    while (!result.empty() && result.back() == '0') {
        result.pop_back();
    }
    if (!result.empty() && result.back() == '.') {
        result.pop_back();
    }
    return result == "-0" ? "0" : result;
}

Value positionToValue(Point position)
{
    Value value = Value::map();
    value.set("x", Value::plain(coordinateText(position.x)));
    value.set("y", Value::plain(coordinateText(position.y)));
    return value;
}

Value cornersToValue(const Corners& corners)
{
    Value value = Value::map();
    for (std::size_t i = 0; i < cornerNames().size(); ++i) {
        value.set(cornerNames()[i].name, positionToValue(cornerOf(corners, i)));
    }
    return value;
}

std::optional<Corners> cornersFromValue(const Value& value, std::string* error,
                                        text::Message* errorText)
{
    auto fail = [&](text::Message message) -> std::optional<Corners> {
        if (error) {
            *error = text::render(message);
        }
        if (errorText) {
            *errorText = std::move(message);
        }
        return std::nullopt;
    };
    std::string names;
    for (const CornerName& corner : cornerNames()) {
        names += (names.empty() ? "" : ", ") + std::string(corner.name);
    }
    if (!value.isMap()) {
        return fail(
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "it needs the corners %1"), names));
    }
    for (const Value::Member& member : value.members()) {
        bool known = false;
        for (const CornerName& corner : cornerNames()) {
            known = known || member.first == corner.name;
        }
        if (!known) {
            return fail(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "unknown corner \"%1\"; the corners are %2"),
                member.first, names));
        }
    }
    Corners corners;
    for (std::size_t i = 0; i < cornerNames().size(); ++i) {
        const std::string name = cornerNames()[i].name;
        const Value* point = value.find(name);
        if (!point || point->isNull()) {
            return fail(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "corner %1 is missing"), name));
        }
        if (!point->isMap() || !point->find("x") || !point->find("y")) {
            return fail(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "corner %1: a position needs both x and y"),
                name));
        }
        double coordinates[2] = {0.0, 0.0};
        for (int axis = 0; axis < 2; ++axis) {
            const char* axisName = axis == 0 ? "x" : "y";
            const std::optional<double> number = point->find(axisName)->toDouble();
            if (!number || !std::isfinite(*number)) {
                return fail(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "corner %1: %2 is not a number"), name,
                    axisName));
            }
            if (*number < 0.0 || *number > 1.0) {
                char text[32];
                std::snprintf(text, sizeof(text), "%.3f", *number);
                std::string shown = text;
                while (shown.back() == '0') {
                    shown.pop_back();
                }
                if (shown.back() == '.') {
                    shown.pop_back();
                }
                return fail(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "corner %1: %2 is %3; corners are fractions of the "
                                      "image, from 0 to 1"),
                    name, axisName, shown));
            }
            coordinates[axis] = *number;
        }
        cornerOf(corners, i) = {coordinates[0], coordinates[1]};
    }
    return corners;
}

std::optional<Corners> locationCorners(const model::Game& game, std::string_view nameOrPath)
{
    // A picture's path names its page by its base name: .../locations/switches.png.
    std::string name(nameOrPath);
    if (const std::size_t slash = name.rfind('/'); slash != std::string::npos) {
        name = name.substr(slash + 1);
    }
    if (const std::size_t dot = name.rfind('.'); dot != std::string::npos && dot > 0) {
        name = name.substr(0, dot);
    }
    const Value* all = game.game().fields.find(kGameLocationCorners);
    const Value* stored = all && all->isMap() ? all->find(name) : nullptr;
    return stored ? cornersFromValue(*stored) : std::nullopt;
}

void setLocationCorners(model::Game& game, std::string_view locationName, const Corners& corners)
{
    Value& fields = game.game().fields;
    Value* all = fields.find(kGameLocationCorners);
    if (!all || !all->isMap()) {
        all = &fields.set(kGameLocationCorners, Value::map());
    }
    all->set(locationName, cornersToValue(corners));
}

} // namespace ppucconfig::wizard
