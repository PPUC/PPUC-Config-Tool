// config-tool's downloads (.tar.gz): unpacking them in each tar format, telling a game folder
// from a content export, and what a hostile or damaged archive cannot do.

#include <fstream>
#include <optional>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

#include "TestSupport.h"
#include "import/Archive.h"
#include "io/Gzip.h"
#include "io/TarGz.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "runtime/Packs.h"
#include "project/ProjectFile.h"

using namespace ppucconfig;
using test::expect;

namespace {

uint32_t crc32(const std::string& data)
{
    uint32_t crc = 0xffffffffu;
    for (const unsigned char c : data) {
        crc ^= c;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void appendLittle(std::string& out, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i) {
        out += static_cast<char>((value >> (8 * i)) & 0xff);
    }
}

// gzip of stored (uncompressed) deflate blocks: no compressor needed to write one.
std::string gzipStored(const std::string& data)
{
    std::string out = {'\x1f', '\x8b', '\x08', '\0', '\0', '\0', '\0', '\0', '\0', '\x03'};
    std::size_t pos = 0;
    do {
        const std::size_t length = std::min<std::size_t>(65535, data.size() - pos);
        out += static_cast<char>(pos + length == data.size() ? 1 : 0);
        appendLittle(out, static_cast<uint32_t>(length), 2);
        appendLittle(out, static_cast<uint32_t>(~length & 0xffff), 2);
        out.append(data, pos, length);
        pos += length;
    } while (pos < data.size());
    appendLittle(out, crc32(data), 4);
    appendLittle(out, static_cast<uint32_t>(data.size()), 4);
    return out;
}

// One tar entry: a ustar header with the checksum, the data padded to blocks.
std::string tarEntry(const std::string& name, const std::string& data, char type = '0')
{
    std::array<char, 512> header{};
    std::copy(name.begin(), name.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(name.size(), 100)),
              header.begin());
    const auto octal = [&header](std::size_t offset, std::size_t width, uint64_t value) {
        std::string text(width - 1, '0');
        for (std::size_t i = width - 1; i-- > 0 && value > 0; value /= 8) {
            text[i] = static_cast<char>('0' + value % 8);
        }
        std::copy(text.begin(), text.end(), header.begin() + static_cast<std::ptrdiff_t>(offset));
    };
    octal(100, 8, 0644);
    octal(124, 12, data.size());
    octal(136, 12, 0);
    header[156] = type;
    const std::string magic = "ustar";
    std::copy(magic.begin(), magic.end(), header.begin() + 257);
    header[263] = '0';
    header[264] = '0';
    std::fill(header.begin() + 148, header.begin() + 156, ' ');
    uint32_t sum = 0;
    for (const char c : header) {
        sum += static_cast<unsigned char>(c);
    }
    octal(148, 7, sum);
    std::string out(header.begin(), header.end());
    out += data;
    out.append((512 - data.size() % 512) % 512, '\0');
    return out;
}

void writeFile(const std::filesystem::path& path, const std::string& bytes)
{
    expect(io::writeTextFile(path, bytes), "writes " + path.string());
}

void gameFolderDownloads()
{
    const std::filesystem::path downloads = PPUC_CONFIG_DOWNLOADS_DIR;
    const project::OpenResult reference = project::openProject(test::fixture("minimal-game"));
    expect(reference.game.has_value(), "the minimal game opens");
    for (const char* format : {"paxr", "gnutar", "pax"}) {
        const std::filesystem::path archive =
            downloads / (std::string("minimal-") + format + ".tar.gz");
        expect(io::isTarGz(archive), "a .tar.gz is a download");
        test::TemporaryFolder target;
        const archive::Unpacked unpacked = archive::unpack(archive, target.path());
        expect(unpacked.holds == archive::Holds::GameFolder,
               std::string("the ") + format + " download holds a game folder");
        expect(unpacked.folder ==
                   target.path() / "PPUC_Game_Folder_Minimal_0000" / "ppuc",
               "the game folder is the archive's ppuc folder");
        const project::OpenResult opened = project::openProject(unpacked.folder);
        expect(opened.game.has_value(), "the unpacked game folder imports");
        expect(opened.game->components().size() == reference.game->components().size(),
               std::string("the ") + format + " download has the minimal game's components");
        expect(opened.game->assets().size() == reference.game->assets().size(),
               "and its assets");
    }
}

void contentDownload()
{
#ifdef PPUC_CONFIG_FLASH_ARCHIVE
    test::TemporaryFolder target;
    const archive::Unpacked unpacked = archive::unpack(PPUC_CONFIG_FLASH_ARCHIVE, target.path());
    expect(unpacked.holds == archive::Holds::Content, "Flash's download is a content export");
    expect(unpacked.folder == target.path() / "content", "in its content folder");
    std::cout << "checked: Flash's download\n";
#else
    std::cout << "skipped: Flash's download (no ppuc_games/flash)\n";
#endif
}

void hostileAndDamaged()
{
    test::TemporaryFolder folder;
    const std::string longName =
        "game/ppuc/pinmame/altsound/a_folder_name_long_enough_that_the_whole_path_does_not_fit/"
        "into_the_hundred_characters_of_a_header.txt";
    const std::string tar = tarEntry("../escaped.txt", "out") +
                            tarEntry("game/../../escaped2.txt", "out") +
                            tarEntry("/absolute.txt", "out") +
                            tarEntry("game/link", "", '2') +
                            tarEntry("././@LongLink", longName + '\0', 'L') +
                            tarEntry("ignored-short-name", "long") +
                            tarEntry("game/._io-boards.yaml", "mac") +
                            tarEntry("game/ppuc/io-boards.yaml", "boards: []\n") +
                            std::string(1024, '\0');
    const std::filesystem::path archive = folder.path() / "download.tar.gz";
    writeFile(archive, gzipStored(tar));
    const std::filesystem::path target = folder.path() / "out" / "inside";
    const io::TarGzResult result = io::extractTarGz(archive, target);
    expect(result.ok, "the archive unpacks: " + result.error);
    expect(!std::filesystem::exists(folder.path() / "out" / "escaped.txt") &&
               !std::filesystem::exists(folder.path() / "escaped2.txt") &&
               !std::filesystem::exists(target / "absolute.txt"),
           "no entry leaves the target");
    expect(result.skipped.size() == 4, "the three escapes and the link are reported, not " +
                                           std::to_string(result.skipped.size()));
    expect(io::readTextFile(target / io::pathFromUtf8(longName)) == std::string("long"),
           "a GNU long name names the entry after it");
    expect(!std::filesystem::exists(target / "game" / "._io-boards.yaml"),
           "macOS's ._ entries are left out");
    expect(std::filesystem::exists(target / "game" / "ppuc" / "io-boards.yaml"), "the game");

    // A changed byte fails the CRC; a cut archive is incomplete.
    std::string damaged = gzipStored(tar);
    damaged[200] = static_cast<char>(damaged[200] ^ 0x55);
    writeFile(archive, damaged);
    expect(!io::extractTarGz(archive, folder.path() / "damaged").ok, "a damaged archive fails");
    writeFile(archive, gzipStored(tar).substr(0, 900));
    expect(!io::extractTarGz(archive, folder.path() / "cut").ok, "a cut archive fails");
    writeFile(archive, tar);
    const io::TarGzResult plain = io::extractTarGz(archive, folder.path() / "plain");
    expect(!plain.ok && plain.error.find("not a gzip") != std::string::npos,
           "an uncompressed tar is named for what it is not");

    const archive::Unpacked nothing = [&] {
        writeFile(archive, gzipStored(tarEntry("readme.txt", "hello") + std::string(1024, '\0')));
        return archive::unpack(archive, folder.path() / "nothing");
    }();
    expect(nothing.holds == archive::Holds::Nothing && !nothing.messages.empty(),
           "an archive without a game says so");
}

std::filesystem::path makeZip(const std::filesystem::path& file,
                              const std::vector<std::pair<std::string, std::string>>& entries)
{
    io::ZipWriter writer(file);
    for (const auto& [name, bytes] : entries) {
        expect(writer.add(name, bytes), "zip entry " + name);
    }
    expect(writer.finish(), "zip written");
    return file;
}

void packs()
{
    using runtime::PackKind;
    // AltSound: into pinmame/altsound/<rom>/, a wrapper folder unwrapped, macOS's files out.
    runtime::PackPlan plan = runtime::planPack(
        PackKind::AltSound, "flash_l1",
        {"Flash Sounds/altsound.csv", "Flash Sounds/jingle/a.ogg", "__MACOSX/Flash Sounds/._a.ogg",
         "Flash Sounds/.DS_Store", "Flash Sounds/"});
    expect(plan.error.empty(), "an AltSound pack is planned: " + plan.error);
    expect(plan.folder == "pinmame/altsound/flash_l1/" && plan.files.size() == 2 &&
               plan.files[1].second == "pinmame/altsound/flash_l1/jingle/a.ogg",
           "unwrapped into the ROM's folder");
    plan = runtime::planPack(PackKind::AltSound, "flash_l1", {"altsound.csv", "jingle/a.ogg"});
    expect(plan.files[0].second == "pinmame/altsound/flash_l1/altsound.csv", "or as it is");

    // PUP: the pack's own folder name, else the ROM's.
    plan = runtime::planPack(PackKind::Pup, "flash_l1", {"Flash/screens.pup", "Flash/1/a.mp4"});
    expect(plan.folder == "pup/pupvideos/Flash/" &&
               plan.files[1].second == "pup/pupvideos/Flash/1/a.mp4",
           "a PUP pack keeps its folder's name");
    plan = runtime::planPack(PackKind::Pup, "flash_l1", {"screens.pup", "1/a.mp4"});
    expect(plan.folder == "pup/pupvideos/flash_l1/", "or takes the ROM's");

    // Refused whole.
    expect(!runtime::planPack(PackKind::Pup, "flash_l1", {"a.mp4", "../evil.sh"}).error.empty(),
           "an entry leaving the folder refuses the archive");
    expect(!runtime::planPack(PackKind::AltSound, "", {"a.ogg"}).error.empty(),
           "no ROM, no AltSound folder");

    // From a zip on disk: copied from it on save; from memory: unpacked.
    test::TemporaryFolder folder;
    const std::filesystem::path zip = makeZip(
        folder.path() / "pack.zip", {{"pack/altsound.csv", "csv"}, {"pack/a.ogg", "ogg"}});
    const runtime::PackResult fromZip = runtime::packFromZip(PackKind::AltSound, "minimal", zip);
    expect(fromZip.error.empty() && fromZip.assets.size() == 2 &&
               fromZip.assets[0].sourceZip == zip,
           "assets read from the zip");
    const std::optional<std::string> bytes = io::readTextFile(zip);
    const runtime::PackResult fromBytes =
        runtime::packFromBytes(PackKind::AltSound, "minimal", *bytes);
    expect(fromBytes.error.empty() && fromBytes.assets.size() == 2 && fromBytes.assets[1].bytes &&
               *fromBytes.assets[1].bytes == "ogg",
           "assets unpacked from memory");
    std::cout << "checked: packs\n";
}

} // namespace

// The virtual machine's event log: written compressed as it goes, read back whole; a run that
// ended without closing it still gives what was flushed.
void gzipLog()
{
    test::TemporaryFolder folder;
    std::string text;
    for (int i = 0; i < 60000; ++i) {
        text += "{\"seq\":" + std::to_string(i) + ",\"ev\":\"frame\",\"type\":\"noChange\"}\n";
    }
    const std::filesystem::path path = folder.path() / "events.jsonl.gz";
    {
        io::GzipWriter writer;
        expect(writer.open(path), "the log opens");
        for (std::size_t at = 0; at < text.size(); at += 997) {
            writer.write(text.data() + at, std::min<std::size_t>(997, text.size() - at));
        }
    }
    const std::optional<std::string> back = io::readGzip(path);
    expect(back && *back == text, "it reads back as written");
    expect(std::filesystem::file_size(path) * 5 < text.size(), "and is much smaller");

    // Cut after the first flush (a megabyte of input): the flushed part reads back.
    const std::string whole = [&] {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }();
    std::filesystem::path cut = folder.path() / "cut.gz";
    {
        std::ofstream out(cut, std::ios::binary);
        out.write(whole.data(), static_cast<std::streamsize>(whole.size() - 8 - 64));
    }
    const std::optional<std::string> part = io::readGzip(cut);
    expect(part && part->size() >= (1u << 20) && text.compare(0, part->size(), *part) == 0,
        "a log without its end gives what was flushed");
}

void runArchiveTests()
{
    gzipLog();
    gameFolderDownloads();
    contentDownload();
    hostileAndDamaged();
    packs();
    std::cout << "checked: config-tool downloads (.tar.gz)\n";
}
