#include "io/Gzip.h"

#include <array>

#include <miniz.h>

namespace ppucconfig::io {

namespace {
constexpr std::size_t kFlushEvery = 1 << 20;
constexpr std::size_t kChunk = 64 * 1024;

void putLe32(std::FILE* file, unsigned long value)
{
    const std::array<unsigned char, 4> bytes { static_cast<unsigned char>(value & 0xff),
        static_cast<unsigned char>((value >> 8) & 0xff),
        static_cast<unsigned char>((value >> 16) & 0xff),
        static_cast<unsigned char>((value >> 24) & 0xff) };
    std::fwrite(bytes.data(), 1, bytes.size(), file);
}
} // namespace

struct GzipWriter::Stream {
    mz_stream z {};
};

GzipWriter::GzipWriter() = default;

GzipWriter::~GzipWriter() { close(); }

bool GzipWriter::open(const std::filesystem::path& path)
{
    close();
#ifdef _WIN32
    m_file = _wfopen(path.c_str(), L"wb");
#else
    m_file = std::fopen(path.c_str(), "wb");
#endif
    if (!m_file) {
        return false;
    }
    m_stream = std::make_unique<Stream>();
    // Raw deflate; the gzip header and trailer are written here.
    if (mz_deflateInit2(&m_stream->z, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 9,
            MZ_DEFAULT_STRATEGY)
        != MZ_OK) {
        std::fclose(m_file);
        m_file = nullptr;
        m_stream.reset();
        return false;
    }
    // ID1 ID2, deflate, no flags, no time, no extra flags, unknown OS.
    const std::array<unsigned char, 10> header { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 255 };
    std::fwrite(header.data(), 1, header.size(), m_file);
    m_crc = MZ_CRC32_INIT;
    m_size = 0;
    m_sinceFlush = 0;
    return true;
}

void GzipWriter::pump(const unsigned char* data, std::size_t size, int flush)
{
    std::array<unsigned char, kChunk> out {};
    mz_stream& z = m_stream->z;
    z.next_in = data;
    z.avail_in = static_cast<unsigned int>(size);
    for (;;) {
        z.next_out = out.data();
        z.avail_out = static_cast<unsigned int>(out.size());
        const int status = mz_deflate(&z, flush);
        const std::size_t produced = out.size() - z.avail_out;
        if (produced > 0) {
            std::fwrite(out.data(), 1, produced, m_file);
        }
        if (status == MZ_STREAM_END || status < 0) {
            break;
        }
        // Done once the input is taken and the output did not fill up.
        if (z.avail_in == 0 && z.avail_out != 0) {
            break;
        }
    }
}

void GzipWriter::write(const char* data, std::size_t size)
{
    if (!m_file || size == 0) {
        return;
    }
    const auto* bytes = reinterpret_cast<const unsigned char*>(data);
    m_crc = mz_crc32(m_crc, bytes, size);
    m_size += static_cast<unsigned long>(size);
    m_sinceFlush += size;
    const bool flush = m_sinceFlush >= kFlushEvery;
    pump(bytes, size, flush ? MZ_SYNC_FLUSH : MZ_NO_FLUSH);
    if (flush) {
        m_sinceFlush = 0;
        std::fflush(m_file);
    }
}

void GzipWriter::close()
{
    if (!m_file) {
        return;
    }
    pump(nullptr, 0, MZ_FINISH);
    mz_deflateEnd(&m_stream->z);
    putLe32(m_file, m_crc);
    putLe32(m_file, m_size);
    std::fclose(m_file);
    m_file = nullptr;
    m_stream.reset();
}

std::optional<std::string> readGzip(const std::filesystem::path& path)
{
#ifdef _WIN32
    std::FILE* file = _wfopen(path.c_str(), L"rb");
#else
    std::FILE* file = std::fopen(path.c_str(), "rb");
#endif
    if (!file) {
        return std::nullopt;
    }
    std::vector<unsigned char> input;
    std::array<unsigned char, kChunk> buffer {};
    for (std::size_t n; (n = std::fread(buffer.data(), 1, buffer.size(), file)) > 0;) {
        input.insert(input.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(n));
    }
    std::fclose(file);
    // Only the plain header this writer and gzip without a name write.
    if (input.size() < 10 || input[0] != 0x1f || input[1] != 0x8b || input[2] != 8
        || input[3] != 0) {
        return std::nullopt;
    }
    mz_stream z {};
    if (mz_inflateInit2(&z, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) {
        return std::nullopt;
    }
    std::string out;
    z.next_in = input.data() + 10;
    z.avail_in = static_cast<unsigned int>(input.size() - 10);
    for (;;) {
        z.next_out = buffer.data();
        z.avail_out = static_cast<unsigned int>(buffer.size());
        const int status = mz_inflate(&z, MZ_NO_FLUSH);
        out.append(reinterpret_cast<const char*>(buffer.data()), buffer.size() - z.avail_out);
        if (status == MZ_STREAM_END) {
            break;
        }
        if (status == MZ_OK && z.avail_in == 0 && z.avail_out != 0) {
            // All input taken, the end missing: what came so far.
            break;
        }
        if (status != MZ_OK) {
            // The end is missing (a run that did not close): what came so far.
            if (status == MZ_BUF_ERROR && z.avail_in == 0) {
                break;
            }
            mz_inflateEnd(&z);
            return std::nullopt;
        }
    }
    mz_inflateEnd(&z);
    return out;
}

} // namespace ppucconfig::io
