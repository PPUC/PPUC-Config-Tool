#pragma once

#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ppucconfig::io {

// Writes a gzip file (RFC 1952) as it goes, for logs that run long: a virtual machine's events
// are some 10 MB a minute as text and a tenth of that compressed. Every megabyte of input is
// flushed to the file, so a run that ends without close() can still be read up to there
// (`gzip -dc` says the end is missing and prints the rest).
class GzipWriter {
public:
    GzipWriter();
    ~GzipWriter();
    GzipWriter(const GzipWriter&) = delete;
    GzipWriter& operator=(const GzipWriter&) = delete;

    // Creates or empties the file. False when it cannot be written.
    bool open(const std::filesystem::path& path);
    [[nodiscard]] bool isOpen() const { return m_file != nullptr; }
    void write(const char* data, std::size_t size);
    // Ends the stream: the rest of the data, the checksum and the length.
    void close();

private:
    void pump(const unsigned char* data, std::size_t size, int flush);

    struct Stream;
    std::unique_ptr<Stream> m_stream;
    std::FILE* m_file = nullptr;
    unsigned long m_crc = 0;
    unsigned long m_size = 0;
    std::size_t m_sinceFlush = 0;
};

// A whole gzip file's content; nothing when it is none or damaged. A stream whose end is
// missing gives what was flushed.
[[nodiscard]] std::optional<std::string> readGzip(const std::filesystem::path& path);

} // namespace ppucconfig::io
