#include "io/Csv.h"

#include <array>
#include <cctype>
#include <cstdint>

namespace ppucconfig::io {

namespace {

// Windows-1252's characters 0x80 to 0x9F; 0 where it has none. The rest is Latin-1.
constexpr std::array<char32_t, 32> kWindows1252High = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

void appendUtf8(std::string& out, char32_t c)
{
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

std::string_view trimmed(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

bool isPassive(std::string_view line)
{
    const std::string_view text = trimmed(line);
    if (text.empty()) {
        return true;
    }
    // libaltsound's comment: '#' first after blanks and quotes.
    const std::size_t first = text.find_first_not_of('"');
    return first != std::string_view::npos && text[first] == '#';
}

std::string encodeLine(const CsvLine& line, const Csv& csv, bool header)
{
    std::string out;
    for (std::size_t i = 0; i < line.fields.size(); ++i) {
        if (i > 0) {
            out += ',';
        }
        bool quote = false;
        if (i < line.quoted.size()) {
            quote = line.quoted[i];
        } else if (!header) {
            quote = csv.quotesColumn(i);
        }
        // A comma only stays in its field inside quotes.
        if (line.fields[i].find(',') != std::string::npos) {
            quote = true;
        }
        if (quote) {
            out += '"';
        }
        out += line.fields[i];
        if (quote) {
            out += '"';
        }
    }
    return csv.windows1252 ? windows1252FromUtf8(out) : out;
}

} // namespace

const std::string& CsvLine::field(std::size_t index) const
{
    static const std::string empty;
    return index < fields.size() ? fields[index] : empty;
}

void CsvLine::set(std::size_t index, std::string value)
{
    if (index >= fields.size()) {
        if (value.empty()) {
            return;
        }
        fields.resize(index + 1);
    }
    fields[index] = std::move(value);
}

std::vector<std::size_t> Csv::rows() const
{
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!lines[i].passive) {
            result.push_back(i);
        }
    }
    return result;
}

int Csv::column(std::string_view name) const
{
    for (std::size_t i = 0; i < header.fields.size(); ++i) {
        const std::string_view field = trimmed(header.fields[i]);
        if (field.size() != name.size()) {
            continue;
        }
        bool same = true;
        for (std::size_t c = 0; c < name.size() && same; ++c) {
            same = std::tolower(static_cast<unsigned char>(field[c])) ==
                   std::tolower(static_cast<unsigned char>(name[c]));
        }
        if (same) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool Csv::quotesColumn(std::size_t index) const
{
    int quoted = 0;
    int plain = 0;
    for (const CsvLine& line : lines) {
        if (line.passive || index >= line.quoted.size()) {
            continue;
        }
        (line.quoted[index] ? quoted : plain) += 1;
    }
    return quoted > plain;
}

std::vector<std::string> splitCsvLine(std::string_view line, std::vector<bool>* quoted)
{
    std::vector<std::string> fields;
    std::string field;
    bool inQuotes = false;
    bool wasQuoted = false;
    for (const char c : trimmed(line)) {
        if (c == '"') {
            inQuotes = !inQuotes;
            wasQuoted = true;
        } else if (c == ',' && !inQuotes) {
            fields.push_back(std::move(field));
            field.clear();
            if (quoted) {
                quoted->push_back(wasQuoted);
            }
            wasQuoted = false;
        } else {
            field += c;
        }
    }
    fields.push_back(std::move(field));
    if (quoted) {
        quoted->push_back(wasQuoted);
    }
    return fields;
}

Csv parseCsv(std::string_view bytes)
{
    Csv csv;
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF") {
        csv.bom = true;
        bytes.remove_prefix(3);
    }
    csv.windows1252 = !isUtf8(bytes);
    csv.finalNewline = bytes.empty() || bytes.back() == '\n';
    bool first = true;
    std::size_t start = 0;
    while (start < bytes.size()) {
        std::size_t end = bytes.find('\n', start);
        std::string_view text =
            bytes.substr(start, end == std::string_view::npos ? std::string_view::npos
                                                              : end - start);
        if (!text.empty() && text.back() == '\r') {
            text.remove_suffix(1);
            if (first) {
                csv.crlf = true;
            }
        }
        CsvLine line;
        line.raw = std::string(text);
        const std::string decoded =
            csv.windows1252 ? utf8FromWindows1252(text) : std::string(text);
        if (!first && isPassive(decoded)) {
            line.passive = true;
        } else {
            line.fields = splitCsvLine(decoded, &line.quoted);
            line.original = line.fields;
        }
        if (first) {
            csv.header = std::move(line);
            first = false;
        } else {
            csv.lines.push_back(std::move(line));
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return csv;
}

std::string writeCsv(const Csv& csv)
{
    const std::string newline = csv.crlf ? "\r\n" : "\n";
    std::string out;
    if (csv.bom) {
        out += "\xEF\xBB\xBF";
    }
    auto write = [&](const CsvLine& line, bool header) {
        if (line.passive || !line.changed()) {
            out += line.raw;
        } else {
            out += encodeLine(line, csv, header);
        }
    };
    write(csv.header, true);
    for (const CsvLine& line : csv.lines) {
        out += newline;
        write(line, false);
    }
    if (csv.finalNewline) {
        out += newline;
    }
    return out;
}

Csv newCsv(const std::vector<std::string>& header)
{
    Csv csv;
    csv.header.fields = header;
    return csv;
}

bool isUtf8(std::string_view bytes)
{
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto c = static_cast<unsigned char>(bytes[i]);
        std::size_t extra = 0;
        if (c < 0x80) {
            extra = 0;
        } else if ((c & 0xE0) == 0xC0 && c >= 0xC2) {
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
        } else if ((c & 0xF8) == 0xF0 && c <= 0xF4) {
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= bytes.size() && extra > 0) {
            return false;
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(bytes[i + k]) & 0xC0) != 0x80) {
                return false;
            }
        }
        i += extra + 1;
    }
    return true;
}

std::string utf8FromWindows1252(std::string_view bytes)
{
    std::string out;
    out.reserve(bytes.size());
    for (const char byte : bytes) {
        const auto c = static_cast<unsigned char>(byte);
        char32_t code = c;
        if (c >= 0x80 && c < 0xA0) {
            code = kWindows1252High[c - 0x80];
            if (code == 0) {
                code = c;
            }
        }
        appendUtf8(out, code);
    }
    return out;
}

std::string windows1252FromUtf8(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto c = static_cast<unsigned char>(text[i]);
        char32_t code = c;
        std::size_t length = 1;
        if (c >= 0xF0) {
            length = 4;
            code = c & 0x07;
        } else if (c >= 0xE0) {
            length = 3;
            code = c & 0x0F;
        } else if (c >= 0xC0) {
            length = 2;
            code = c & 0x1F;
        }
        for (std::size_t k = 1; k < length && i + k < text.size(); ++k) {
            code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        }
        i += length;
        if (code < 0x80 || (code >= 0xA0 && code < 0x100)) {
            out += static_cast<char>(code);
            continue;
        }
        char mapped = '?';
        for (std::size_t k = 0; k < kWindows1252High.size(); ++k) {
            if (kWindows1252High[k] == code ||
                (kWindows1252High[k] == 0 && code == static_cast<char32_t>(0x80 + k))) {
                mapped = static_cast<char>(0x80 + k);
                break;
            }
        }
        out += mapped;
    }
    return out;
}

} // namespace ppucconfig::io
