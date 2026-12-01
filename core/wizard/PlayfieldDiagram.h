#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::wizard {

// Positions on the playfield and where the playfield is on a scanned location page, as
// config-tool's Position.php and PlayfieldDiagram.php.
//
// A device's position ("playfield" {x, y} on a switch, output or LED, as config-tool's Playfield
// X/Y) is a fraction of the playfield: x from the left edge to the right, y from the flipper end
// (0) to the top (1). A location page is a scan with margins, a title and a legend around the
// outline, possibly skewed or printed sideways, so four corners tie the two together: each is
// where a corner of the playfield is on the image, as a fraction of the image from its top left.
// The corners are named by where they are on the playfield, not on the page, so a sideways scan
// needs no orientation of its own.

struct Point {
    double x = 0.0;
    double y = 0.0;
};

struct Corners {
    // Playfield (0, 0), (1, 0), (1, 1) and (0, 1).
    Point flipperLeft;
    Point flipperRight;
    Point farRight;
    Point farLeft;
};

// The corner names, in the order the prompt and config-tool list them, with the playfield
// position each one is.
struct CornerName {
    const char* name;
    Point playfield;
};
[[nodiscard]] const std::vector<CornerName>& cornerNames();

// The location pages, by the section of the wizard's JSON whose devices each shows. Flashers
// are called out on the solenoid page, which is why there is no fourth.
struct DiagramKind {
    // The key under "diagrams" in the JSON: switches, lamps, coils.
    const char* key;
    // The page's title in a manual.
    const char* page;
    // The picture's base name under project/media/locations/ (as the content import names the
    // location pages config-tool stored): switches, lamps, solenoids.
    const char* locationName;
};
[[nodiscard]] const std::vector<DiagramKind>& diagramKinds();
[[nodiscard]] const DiagramKind* diagramKind(std::string_view key);

// Where the location pages are kept: project/media/locations/<locationName>.<extension>.
[[nodiscard]] std::string locationFolder();

// The game's field holding the corners of each location page, keyed by the page's location name:
// {"switches": {"flipperLeft": {"x": 0.21, "y": 0.93}, "flipperRight": ..., "farRight": ...,
// "farLeft": ...}, "lamps": ..., "solenoids": ...}. Editor data only; the generator does not read
// it. A page may have corners before its picture is added.
inline constexpr const char* kGameLocationCorners = "locationCorners";

// Where a playfield position falls on an image with these corners, as a fraction of the image
// from its top left (bilinear between the corners; config-tool's PlayfieldDiagram::toImage()).
[[nodiscard]] Point playfieldToImage(const Corners& corners, Point playfield);
// The playfield position at a point of the image: the inverse of playfieldToImage(). Nothing
// when the corners are degenerate (three in a line, say) or the point cannot be resolved. The
// result is not clamped: outside 0..1 is outside the playfield outline.
[[nodiscard]] std::optional<Point> imageToPlayfield(const Corners& corners, Point image);
// The corners of an upright picture that is the playfield and nothing else: the flipper end at
// the bottom edge, the top arch at the top edge. With them a position maps to (x, 1 - y).
[[nodiscard]] Corners uprightCorners();

// The corners as the game field and the JSON have them, coordinates rounded to four places.
[[nodiscard]] value::Value cornersToValue(const Corners& corners);
// Reads four corners; nothing, with `error` set, when one is missing, unknown, not a pair of
// numbers or outside the image (0..1).
// `errorText` receives the same as a message, for the window to translate.
[[nodiscard]] std::optional<Corners> cornersFromValue(const value::Value& value,
                                                      std::string* error = nullptr,
                                                      text::Message* errorText = nullptr);

// The corners stored for a location page (its location name, or the path of its picture under
// project/media/locations/); nothing when the game has none for it.
[[nodiscard]] std::optional<Corners> locationCorners(const model::Game& game,
                                                     std::string_view nameOrPath);
// Stores the corners of a location page in the game's field.
void setLocationCorners(model::Game& game, std::string_view locationName, const Corners& corners);

// A position as the "playfield" field holds it: {"x": ..., "y": ...}, four places, as
// config-tool rounded and the playfield page writes them.
[[nodiscard]] value::Value positionToValue(Point position);
// A coordinate as text: four places, no trailing zeros.
[[nodiscard]] std::string coordinateText(double value);

} // namespace ppucconfig::wizard
