#pragma once

#include <string>

#include "io/Yaml.h"
#include "value/Value.h"

namespace ppucconfig::io {

// The project part's entries are JSON (project/ProjectFile.h): one object per component, written
// the same way every time, two spaces per level. Strings are the scalars written as strings
// (Value::string); every other scalar is written as it is, so it has to be a JSON number, true,
// false or null.
[[nodiscard]] std::string writeJson(const value::Value& document);

// JSON is read with yaml-cpp: a JSON document is a YAML flow document, and its strings come back
// as string scalars, its numbers and flags as plain ones.
[[nodiscard]] YamlParseResult parseJson(const std::string& text);

} // namespace ppucconfig::io
