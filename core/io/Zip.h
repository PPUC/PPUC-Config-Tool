#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ppucconfig::io {

// Zip archives through miniz, as ColorizingDMD writes its project files. Entry names are data:
// a name is never used to build a path without zipEntryIsSafe().

// Whether an entry name stays inside the folder it is unpacked into: relative, no "..", no
// drive letter, no backslash.
[[nodiscard]] bool zipEntryIsSafe(const std::string& name);

class ZipReader {
public:
    explicit ZipReader(const std::filesystem::path& path);
    ~ZipReader();
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] const std::filesystem::path& path() const { return m_path; }
    // The names of the file entries (directories left out), in archive order.
    [[nodiscard]] std::vector<std::string> entryNames() const;
    [[nodiscard]] bool contains(const std::string& name) const;
    [[nodiscard]] std::optional<uint64_t> entrySize(const std::string& name) const;
    // The entry unpacked into memory; for metadata and text. Media are copied with
    // ZipWriter::copyFrom() or extracted with extractTo(), which never hold them in memory.
    [[nodiscard]] std::optional<std::string> read(const std::string& name);
    // Unpacks an entry to a file, streaming.
    [[nodiscard]] bool extractTo(const std::string& name, const std::filesystem::path& file);
    [[nodiscard]] const std::string& error() const { return m_error; }

private:
    friend class ZipWriter;
    struct State;
    std::unique_ptr<State> m_state;
    std::filesystem::path m_path;
    std::string m_error;
};

class ZipWriter {
public:
    // Creates (or truncates) the file.
    explicit ZipWriter(const std::filesystem::path& path);
    ~ZipWriter();
    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;

    [[nodiscard]] bool isOpen() const;
    // Deflated at the level (0 stores it, 1 is fast, 9 small).
    [[nodiscard]] bool add(const std::string& name, const std::string& bytes, int level = 6);
    // A file from disk, streamed.
    [[nodiscard]] bool addFile(const std::string& name, const std::filesystem::path& file,
                               int level = 6);
    // An entry of another archive, copied as it is compressed: neither unpacked nor packed again.
    [[nodiscard]] bool copyFrom(ZipReader& source, const std::string& sourceName,
                                const std::string& name);
    // Writes the central directory and closes the file.
    [[nodiscard]] bool finish();
    [[nodiscard]] const std::string& error() const { return m_error; }

private:
    struct State;
    std::unique_ptr<State> m_state;
    std::string m_error;
};

} // namespace ppucconfig::io
