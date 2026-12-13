#pragma once

// The tests are plain executables, as ColorizingDMD's: each file has a run…Tests() function that
// main.cpp calls, and the first failed expectation ends the run with a message.

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "model/Game.h"
#include "model/Schema.h"
#include "runtime/Variants.h"
#include "value/Value.h"

namespace ppucconfig::test {

[[noreturn]] inline void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    // In GitHub Actions also as an annotation, which the run's page and its API show without
    // signing in (the log itself needs a sign-in).
    if (std::getenv("GITHUB_ACTIONS")) {
        std::cout << "::error title=Test failed::" << message << std::endl;
    }
    std::exit(1);
}

inline void expect(bool condition, const std::string& message)
{
    if (!condition) {
        fail(message);
    }
}

// A fresh, empty folder for one test, removed again on destruction.
class TemporaryFolder {
public:
    TemporaryFolder()
        : m_path(std::filesystem::temp_directory_path() / ("ppuc-config-test-" + model::newUuid()))
    {
        std::filesystem::create_directories(m_path);
    }
    ~TemporaryFolder()
    {
        std::error_code code;
        std::filesystem::remove_all(m_path, code);
    }
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return m_path; }

private:
    std::filesystem::path m_path;
};

// Whether two documents say the same to a reader: maps compared by key regardless of order, lists
// in order, scalars by their text. `where` receives the path of the first difference.
bool sameDocument(const value::Value& a, const value::Value& b, std::string* where,
                  const std::string& path = "");

inline std::filesystem::path fixture(const std::string& name)
{
    return std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / name;
}

// The game's settings as its default variant runs them (runtime/Variants.h): the machine's
// fields with the variant's laid over them.
inline value::Value settingsOf(const model::Game& game)
{
    return runtime::resolveDefault(game).game().fields;
}

// One of them; the pointer holds until the next call.
inline const value::Value* settingAt(const model::Game& game, std::string_view path)
{
    static value::Value held;
    held = settingsOf(game);
    return model::fieldAt(held, path);
}

} // namespace ppucconfig::test
