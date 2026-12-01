#pragma once

#include <filesystem>
#include <string>

namespace ppucconfig::io {

// A path from UTF-8 text (an entry name, a command line argument), and back. std::filesystem's
// own narrow strings are in the system code page on Windows, where a name outside it would not
// survive; u8path() does this too but is deprecated in C++20.
[[nodiscard]] inline std::filesystem::path pathFromUtf8(const std::string& text)
{
    return std::filesystem::path(
        std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

[[nodiscard]] inline std::string utf8FromPath(const std::filesystem::path& path)
{
    const std::u8string text = path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

} // namespace ppucconfig::io
