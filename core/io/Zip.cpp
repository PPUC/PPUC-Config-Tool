#include "io/Zip.h"

#include <cstring>

#include <miniz.h>

namespace ppucconfig::io {

namespace {

std::string pathString(const std::filesystem::path& path)
{
    // miniz opens files with fopen, which takes UTF-8 everywhere but Windows; there the
    // narrow string of a path outside the code page cannot be opened.
    const std::u8string utf8 = path.u8string();
    return std::string(utf8.begin(), utf8.end());
}

} // namespace

bool zipEntryIsSafe(const std::string& name)
{
    if (name.empty() || name.front() == '/' || name.find('\\') != std::string::npos ||
        name.find(':') != std::string::npos) {
        return false;
    }
    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t end = name.find('/', start);
        const std::string part =
            name.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part == "..") {
            return false;
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return true;
}

struct ZipReader::State {
    mz_zip_archive archive{};
    bool open = false;
};

ZipReader::ZipReader(const std::filesystem::path& path)
    : m_state(std::make_unique<State>()),
      m_path(path)
{
    if (!mz_zip_reader_init_file(&m_state->archive, pathString(path).c_str(), 0)) {
        m_error = "cannot open " + path.string() + " as a zip archive: " +
                  mz_zip_get_error_string(mz_zip_get_last_error(&m_state->archive));
        return;
    }
    m_state->open = true;
}

ZipReader::~ZipReader()
{
    if (m_state && m_state->open) {
        mz_zip_reader_end(&m_state->archive);
    }
}

bool ZipReader::isOpen() const
{
    return m_state->open;
}

std::vector<std::string> ZipReader::entryNames() const
{
    std::vector<std::string> names;
    if (!m_state->open) {
        return names;
    }
    const mz_uint count = mz_zip_reader_get_num_files(&m_state->archive);
    for (mz_uint i = 0; i < count; ++i) {
        if (mz_zip_reader_is_file_a_directory(&m_state->archive, i)) {
            continue;
        }
        char name[1024];
        if (mz_zip_reader_get_filename(&m_state->archive, i, name, sizeof(name)) > 0) {
            names.emplace_back(name);
        }
    }
    return names;
}

bool ZipReader::contains(const std::string& name) const
{
    return m_state->open &&
           mz_zip_reader_locate_file(&m_state->archive, name.c_str(), nullptr, 0) >= 0;
}

std::optional<uint64_t> ZipReader::entrySize(const std::string& name) const
{
    if (!m_state->open) {
        return std::nullopt;
    }
    const int index = mz_zip_reader_locate_file(&m_state->archive, name.c_str(), nullptr, 0);
    mz_zip_archive_file_stat stat;
    if (index < 0 ||
        !mz_zip_reader_file_stat(&m_state->archive, static_cast<mz_uint>(index), &stat)) {
        return std::nullopt;
    }
    return stat.m_uncomp_size;
}

std::optional<std::string> ZipReader::read(const std::string& name)
{
    if (!m_state->open) {
        return std::nullopt;
    }
    std::size_t size = 0;
    void* data = mz_zip_reader_extract_file_to_heap(&m_state->archive, name.c_str(), &size, 0);
    if (!data) {
        m_error = "cannot read " + name + " from " + m_path.string();
        return std::nullopt;
    }
    std::string bytes(static_cast<const char*>(data), size);
    mz_free(data);
    return bytes;
}

bool ZipReader::extractTo(const std::string& name, const std::filesystem::path& file)
{
    if (!m_state->open ||
        !mz_zip_reader_extract_file_to_file(&m_state->archive, name.c_str(),
                                            pathString(file).c_str(), 0)) {
        m_error = "cannot unpack " + name + " to " + file.string();
        return false;
    }
    return true;
}

struct ZipWriter::State {
    mz_zip_archive archive{};
    bool open = false;
};

ZipWriter::ZipWriter(const std::filesystem::path& path)
    : m_state(std::make_unique<State>())
{
    // Zip64 as needed: a game with its PUP pack passes 4 GB.
    if (!mz_zip_writer_init_file_v2(&m_state->archive, pathString(path).c_str(), 0,
                                    MZ_ZIP_FLAG_WRITE_ZIP64)) {
        m_error = "cannot create " + path.string();
        return;
    }
    m_state->open = true;
}

ZipWriter::~ZipWriter()
{
    if (m_state && m_state->open) {
        mz_zip_writer_end(&m_state->archive);
    }
}

bool ZipWriter::isOpen() const
{
    return m_state->open;
}

bool ZipWriter::add(const std::string& name, const std::string& bytes, int level)
{
    if (!m_state->open ||
        !mz_zip_writer_add_mem(&m_state->archive, name.c_str(), bytes.data(), bytes.size(),
                               static_cast<mz_uint>(level))) {
        m_error = "cannot add " + name;
        return false;
    }
    return true;
}

bool ZipWriter::addFile(const std::string& name, const std::filesystem::path& file, int level)
{
    if (!m_state->open ||
        !mz_zip_writer_add_file(&m_state->archive, name.c_str(), pathString(file).c_str(),
                                nullptr, 0, static_cast<mz_uint>(level))) {
        m_error = "cannot add " + file.string() + " as " + name;
        return false;
    }
    return true;
}

bool ZipWriter::copyFrom(ZipReader& source, const std::string& sourceName,
                         const std::string& name)
{
    if (!m_state->open || !source.m_state->open) {
        m_error = "cannot copy " + sourceName;
        return false;
    }
    const int index =
        mz_zip_reader_locate_file(&source.m_state->archive, sourceName.c_str(), nullptr, 0);
    if (index < 0) {
        m_error = "no " + sourceName + " in " + source.path().string();
        return false;
    }
    // miniz copies an entry under its own name only; a renamed copy is unpacked and packed.
    if (sourceName != name) {
        std::optional<std::string> bytes = source.read(sourceName);
        return bytes && add(name, *bytes);
    }
    if (!mz_zip_writer_add_from_zip_reader(&m_state->archive, &source.m_state->archive,
                                           static_cast<mz_uint>(index))) {
        m_error = "cannot copy " + sourceName + " from " + source.path().string();
        return false;
    }
    return true;
}

bool ZipWriter::finish()
{
    if (!m_state->open) {
        return false;
    }
    const bool ok = mz_zip_writer_finalize_archive(&m_state->archive) != 0;
    mz_zip_writer_end(&m_state->archive);
    m_state->open = false;
    if (!ok) {
        m_error = "cannot finish the archive";
    }
    return ok;
}

} // namespace ppucconfig::io
