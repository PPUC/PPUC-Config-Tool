#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ppucconfig::io {

// Runs another program and waits for it, without a shell: the arguments reach it as they are,
// whatever blanks or quotes they hold. The core has no Qt, so this is the system's own process
// API (posix_spawn, CreateProcessW). For tools the core drives itself (ffmpeg for PUP packs).
struct ProcessResult {
    // Whether the program could be started at all.
    bool started = false;
    // Its exit code; -1 when it did not start or was ended by a signal.
    int exitCode = -1;
    // What it wrote to its standard output and standard error, together, in order.
    std::string output;

    [[nodiscard]] bool succeeded() const { return started && exitCode == 0; }
};

// `program` is a path, or a name looked up in PATH. Arguments are UTF-8.
[[nodiscard]] ProcessResult runProcess(const std::filesystem::path& program,
                                       const std::vector<std::string>& arguments);

// The program of that name in PATH ("ffmpeg"; ".exe" is added on Windows); empty when there is
// none.
[[nodiscard]] std::filesystem::path findProgram(const std::string& name);

} // namespace ppucconfig::io
