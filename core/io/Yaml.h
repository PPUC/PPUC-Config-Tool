#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "value/Value.h"

namespace ppucconfig::io {

struct YamlParseResult {
    value::Value document;
    // Empty when the text parsed; otherwise what yaml-cpp said, with line and column.
    std::string error;
};

// Parses YAML text with yaml-cpp, the parser libppuc and ppuc read the files with. Comments are
// not kept: yaml-cpp does not report them.
[[nodiscard]] YamlParseResult parseYaml(const std::string& text);
[[nodiscard]] YamlParseResult readYamlFile(const std::filesystem::path& path);

// Writes a document in block style, two spaces per level, list items as "- ". The same document
// always gives the same text, so that a save without a change leaves a file untouched in git.
// `header` is written first as comment lines ("# ..."), one per line of it.
[[nodiscard]] std::string writeYaml(const value::Value& document,
                                    const std::string& header = {});

// Reads a whole file; nothing when it cannot be read.
[[nodiscard]] std::optional<std::string> readTextFile(const std::filesystem::path& path);
// Writes a whole file through a temporary file beside it, so that a failed write leaves the
// previous file in place. Returns false, with `error` set, when it fails.
bool writeTextFile(const std::filesystem::path& path, const std::string& text,
                   std::string* error = nullptr);

} // namespace ppucconfig::io
