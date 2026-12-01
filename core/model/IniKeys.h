#pragma once

#include <string_view>
#include <vector>

namespace ppucconfig::model {

// The keys of ppuc.ini, from ppuc's annotated reference (examples/ppuc-pinmame.ini), generated
// into IniKeys.cpp by tools/generate-ini-keys.py. The example is the reference's value: often
// ppuc's default, sometimes only an example (ConfigFile). A key the project does not set is not
// written, and ppuc uses its built-in default.

enum class IniKind {
    // true or false.
    Flag,
    // 1 or 0 (libdmdutil's device sections).
    Bool01,
    Integer,
    Decimal,
    Text,
};

struct IniSection {
    std::string_view name;
    std::string_view description;
};

struct IniKey {
    std::string_view section;
    std::string_view key;
    std::string_view example;
    IniKind kind = IniKind::Text;
    // The values it takes, when the reference lists them.
    std::vector<std::string_view> choices;
    // The reference's comment, in English.
    std::string_view description;
    // False for a key ppuc reads that its reference does not list yet (the generator's
    // SUPPLEMENT, with config-tool's default and description).
    bool documented = true;
};

[[nodiscard]] const std::vector<IniSection>& iniSections();
[[nodiscard]] const std::vector<IniKey>& iniKeys();

} // namespace ppucconfig::model
