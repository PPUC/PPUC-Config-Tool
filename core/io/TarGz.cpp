#include "io/TarGz.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>

#include <miniz.h>

#include "io/Utf8Path.h"
#include "io/Zip.h"

namespace ppucconfig::io {

namespace {

constexpr std::size_t kBlock = 512;
constexpr std::size_t kChunk = 256 * 1024;

std::string field(const char* header, std::size_t offset, std::size_t size)
{
    const char* start = header + offset;
    return std::string(start, strnlen(start, size));
}

bool isAppleDouble(const std::string& name)
{
    const std::size_t slash = name.rfind('/');
    const std::string last = slash == std::string::npos ? name : name.substr(slash + 1);
    return last.rfind("._", 0) == 0 || name.rfind("__MACOSX/", 0) == 0;
}

// A tar number: octal text, or base-256 when the first byte has its high bit (GNU, > 8 GiB).
std::optional<uint64_t> number(const char* header, std::size_t offset, std::size_t size)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(header + offset);
    uint64_t value = 0;
    if (bytes[0] & 0x80) {
        for (std::size_t i = 1; i < size; ++i) {
            value = (value << 8) | bytes[i];
        }
        return value;
    }
    std::size_t i = 0;
    while (i < size && (bytes[i] == ' ' || bytes[i] == 0)) {
        ++i;
    }
    for (; i < size && bytes[i] >= '0' && bytes[i] <= '7'; ++i) {
        value = value * 8 + (bytes[i] - '0');
    }
    return value;
}

// The tar stream as it is inflated: headers, file data, padding.
class TarWriter {
public:
    TarWriter(std::filesystem::path target, TarGzResult& result)
        : m_target(std::move(target))
        , m_result(result)
    {
    }

    // False on an error (in m_result.error).
    bool feed(const char* data, std::size_t size)
    {
        while (size > 0 && !m_ended) {
            if (m_skip > 0) {
                const std::size_t taken = static_cast<std::size_t>(std::min<uint64_t>(m_skip, size));
                m_skip -= taken;
                data += taken;
                size -= taken;
                continue;
            }
            if (m_remaining > 0) {
                const std::size_t taken =
                    static_cast<std::size_t>(std::min<uint64_t>(m_remaining, size));
                if (m_collecting) {
                    m_collected.append(data, taken);
                } else if (m_file) {
                    m_file->write(data, static_cast<std::streamsize>(taken));
                    if (!*m_file) {
                        return fail(text::message(
                            QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"), m_name));
                    }
                }
                m_remaining -= taken;
                data += taken;
                size -= taken;
                if (m_remaining == 0 && !finishEntry()) {
                    return false;
                }
                continue;
            }
            const std::size_t taken = std::min(kBlock - m_header.size(), size);
            m_header.append(data, taken);
            data += taken;
            size -= taken;
            if (m_header.size() == kBlock && !header()) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool complete() const { return m_ended || (m_header.empty() && m_remaining == 0 && m_skip == 0); }

private:
    bool fail(text::Message message)
    {
        m_result.setError(std::move(message));
        return false;
    }

    bool header()
    {
        const std::string block = std::move(m_header);
        m_header.clear();
        if (std::all_of(block.begin(), block.end(), [](char c) { return c == 0; })) {
            m_ended = true;
            return true;
        }
        const char* h = block.data();
        std::string name = field(h, 0, 100);
        if (field(h, 257, 5) == "ustar") {
            const std::string prefix = field(h, 345, 155);
            if (!prefix.empty()) {
                name = prefix + "/" + name;
            }
        }
        if (!m_nextName.empty()) {
            name = std::move(m_nextName);
            m_nextName.clear();
        }
        const std::optional<uint64_t> size = number(h, 124, 12);
        if (!size) {
            return fail(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "the archive is damaged near %1"), name));
        }
        m_name = name;
        m_type = h[156];
        m_remaining = *size;
        // The data is padded to whole blocks.
        m_padding = (kBlock - *size % kBlock) % kBlock;
        m_collecting = m_type == 'L' || m_type == 'x';
        m_collected.clear();
        m_file.reset();

        while (name.rfind("./", 0) == 0) {
            name.erase(0, 2);
        }
        const bool directory = m_type == '5' || (!name.empty() && name.back() == '/');
        while (!name.empty() && name.back() == '/') {
            name.pop_back();
        }
        if (m_collecting || m_type == 'g') {
            // Long names and pax headers: data for the next entry, not an entry.
        } else if (name.empty()) {
        } else if (isAppleDouble(name)) {
            // macOS's tar stores extended attributes as "._<name>" entries: not the game's.
        } else if (!zipEntryIsSafe(name)) {
            m_result.skipped.push_back(name);
        } else if (directory) {
            std::error_code code;
            std::filesystem::create_directories(m_target / pathFromUtf8(name), code);
        } else if (m_type == '0' || m_type == '\0' || m_type == '7') {
            const std::filesystem::path path = m_target / pathFromUtf8(name);
            std::error_code code;
            std::filesystem::create_directories(path.parent_path(), code);
            m_file = std::make_unique<std::ofstream>(path, std::ios::binary | std::ios::trunc);
            if (!*m_file) {
                return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                          utf8FromPath(path)));
            }
        } else {
            m_result.skipped.push_back(name);
        }
        if (m_remaining == 0) {
            return finishEntry();
        }
        return true;
    }

    bool finishEntry()
    {
        if (m_file) {
            m_file->close();
            if (!*m_file) {
                return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                          m_name));
            }
            m_file.reset();
        }
        if (m_collecting) {
            if (m_type == 'L') {
                m_nextName = std::string(m_collected.c_str());
            } else {
                // pax: records "<length> <key>=<value>\n"; only the path matters here.
                std::size_t pos = 0;
                while (pos < m_collected.size()) {
                    const std::size_t space = m_collected.find(' ', pos);
                    if (space == std::string::npos) {
                        break;
                    }
                    const std::size_t length = std::strtoull(m_collected.c_str() + pos, nullptr, 10);
                    if (length == 0 || pos + length > m_collected.size()) {
                        break;
                    }
                    const std::string record = m_collected.substr(space + 1, pos + length - space - 2);
                    if (record.rfind("path=", 0) == 0) {
                        m_nextName = record.substr(5);
                    }
                    pos += length;
                }
            }
            m_collecting = false;
        }
        m_skip = m_padding;
        m_padding = 0;
        return true;
    }

    std::filesystem::path m_target;
    TarGzResult& m_result;
    std::string m_header;
    std::string m_name;
    std::string m_nextName;
    char m_type = 0;
    uint64_t m_remaining = 0;
    uint64_t m_padding = 0;
    uint64_t m_skip = 0;
    bool m_collecting = false;
    std::string m_collected;
    std::unique_ptr<std::ofstream> m_file;
    bool m_ended = false;
};

// The size of the gzip header at the start of `data`, or 0 when it is none (RFC 1952).
std::size_t gzipHeaderSize(const unsigned char* data, std::size_t size)
{
    if (size < 10 || data[0] != 0x1f || data[1] != 0x8b || data[2] != 8) {
        return 0;
    }
    const unsigned char flags = data[3];
    std::size_t pos = 10;
    if (flags & 4) {
        if (pos + 2 > size) {
            return 0;
        }
        pos += 2 + (data[pos] | (data[pos + 1] << 8));
    }
    for (const unsigned char bit : {8, 16}) {
        if (flags & bit) {
            while (pos < size && data[pos] != 0) {
                ++pos;
            }
            ++pos;
        }
    }
    if (flags & 2) {
        pos += 2;
    }
    return pos <= size ? pos : 0;
}

} // namespace

bool isTarGz(const std::filesystem::path& path)
{
    std::string name = utf8FromPath(path.filename());
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto endsWith = [&name](const std::string& suffix) {
        return name.size() > suffix.size() &&
               name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    return endsWith(".tar.gz") || endsWith(".tgz");
}

TarGzResult extractTarGz(const std::filesystem::path& archive, const std::filesystem::path& target)
{
    TarGzResult result;
    std::ifstream in(archive, std::ios::binary);
    if (!in) {
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot read %1"),
                                      utf8FromPath(archive)));
        return result;
    }
    std::error_code code;
    std::filesystem::create_directories(target, code);

    std::vector<unsigned char> input(kChunk);
    std::vector<unsigned char> output(kChunk);
    in.read(reinterpret_cast<char*>(input.data()), static_cast<std::streamsize>(input.size()));
    std::size_t available = static_cast<std::size_t>(in.gcount());
    const std::size_t headerSize = gzipHeaderSize(input.data(), available);
    if (headerSize == 0) {
        result.setError(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not a gzip-compressed archive"),
            utf8FromPath(archive.filename())));
        return result;
    }

    mz_stream stream{};
    // Raw deflate: the gzip header is read above and its trailer checked below.
    if (mz_inflateInit2(&stream, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
        result.setError(
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot start decompressing")));
        return result;
    }
    TarWriter writer(target, result);
    stream.next_in = input.data() + headerSize;
    stream.avail_in = static_cast<unsigned int>(available - headerSize);
    mz_ulong crc = MZ_CRC32_INIT;
    uint64_t total = 0;
    bool finished = false;
    while (!finished) {
        if (stream.avail_in == 0) {
            in.read(reinterpret_cast<char*>(input.data()), static_cast<std::streamsize>(input.size()));
            available = static_cast<std::size_t>(in.gcount());
            if (available == 0) {
                break;
            }
            stream.next_in = input.data();
            stream.avail_in = static_cast<unsigned int>(available);
        }
        stream.next_out = output.data();
        stream.avail_out = static_cast<unsigned int>(output.size());
        const int status = mz_inflate(&stream, MZ_NO_FLUSH);
        if (status != MZ_OK && status != MZ_STREAM_END && status != MZ_BUF_ERROR) {
            mz_inflateEnd(&stream);
            result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is damaged"),
                                          utf8FromPath(archive.filename())));
            return result;
        }
        const std::size_t produced = output.size() - stream.avail_out;
        crc = mz_crc32(crc, output.data(), produced);
        total += produced;
        if (!writer.feed(reinterpret_cast<const char*>(output.data()), produced)) {
            mz_inflateEnd(&stream);
            return result;
        }
        finished = status == MZ_STREAM_END;
    }
    // The trailer: CRC-32 and size modulo 2^32, after the deflate data.
    std::array<unsigned char, 8> trailer{};
    std::size_t have = std::min<std::size_t>(stream.avail_in, trailer.size());
    std::memcpy(trailer.data(), stream.next_in, have);
    if (have < trailer.size()) {
        in.read(reinterpret_cast<char*>(trailer.data() + have),
                static_cast<std::streamsize>(trailer.size() - have));
        have += static_cast<std::size_t>(in.gcount());
    }
    mz_inflateEnd(&stream);
    const auto little = [&trailer](std::size_t offset) {
        return static_cast<uint32_t>(trailer[offset]) | (static_cast<uint32_t>(trailer[offset + 1]) << 8) |
               (static_cast<uint32_t>(trailer[offset + 2]) << 16) |
               (static_cast<uint32_t>(trailer[offset + 3]) << 24);
    };
    if (!finished || have < trailer.size() || little(0) != static_cast<uint32_t>(crc) ||
        little(4) != static_cast<uint32_t>(total & 0xffffffffu) || !writer.complete()) {
        result.setError(
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is incomplete or damaged"),
                          utf8FromPath(archive.filename())));
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace ppucconfig::io
