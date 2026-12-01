#pragma once

#include <string>

#include "value/Value.h"

namespace ppucconfig::io {

// ppuc.ini as a map of sections, each a map of keys to string scalars, in file order. Comments
// and blank lines are not kept. Keys before the first section go to the section "".
[[nodiscard]] value::Value parseIni(const std::string& text);

// Writes the sections as "[Section]" and "Key=value" lines, a blank line after each section, the
// way config-tool writes ppuc.ini. An empty section is left out.
[[nodiscard]] std::string writeIni(const value::Value& sections);

} // namespace ppucconfig::io
