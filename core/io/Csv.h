#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ppucconfig::io {

// A CSV file as PUP's and AltSound's own readers take it (VPX's plugins/pup/common.cpp
// parse_csv_line(), libaltsound's altsound_csv_parser.cpp), kept so that writing it again gives
// back every line nobody changed byte for byte:
//
// - a line is split at commas; a '"' switches quoting on and off and is not part of the field,
//   so a comma inside quotes stays in the field and there is no way to write a '"' in one;
// - blanks around a line are not part of it (VPX trims the line, libaltsound each field);
// - a line is kept as it was written (its quotes, its blanks) until one of its fields changes,
//   and then written anew: each field quoted as it was, a new field as its column mostly is;
// - the line ending (CRLF or LF) and whether the last line has one are kept;
// - a file that is not UTF-8 is read as Windows-1252, which VPX falls back to, and written in
//   it again. The fields are UTF-8 in memory either way.
//
// The header is the first line, as both readers take it. Blank lines and comment lines ('#'
// first, libaltsound's) are kept where they are and are no rows.
struct CsvLine {
    // The line as it was read, without its line ending; empty for a new line.
    std::string raw;
    // The fields, UTF-8.
    std::vector<std::string> fields;
    // Whether each field was quoted; a field beyond them takes its column's way.
    std::vector<bool> quoted;
    // A blank or comment line: `raw` only, never written anew.
    bool passive = false;
    // The fields as read, to tell whether the line changed.
    std::vector<std::string> original;

    [[nodiscard]] bool changed() const { return raw.empty() || fields != original; }
    [[nodiscard]] const std::string& field(std::size_t index) const;
    void set(std::size_t index, std::string value);
};

struct Csv {
    CsvLine header;
    // Every line after the header, rows and passive lines in their order.
    std::vector<CsvLine> lines;
    bool crlf = false;
    bool finalNewline = true;
    bool windows1252 = false;
    // A UTF-8 byte order mark before the header, kept.
    bool bom = false;

    // The rows (not the passive lines), in order: their indexes in `lines`.
    [[nodiscard]] std::vector<std::size_t> rows() const;
    // The header's column of that name, case ignored; -1 when there is none.
    [[nodiscard]] int column(std::string_view name) const;
    // Whether most rows quote the column (for a new field of it).
    [[nodiscard]] bool quotesColumn(std::size_t index) const;
};

[[nodiscard]] Csv parseCsv(std::string_view bytes);
[[nodiscard]] std::string writeCsv(const Csv& csv);
// A new CSV with that header and no rows (LF, UTF-8).
[[nodiscard]] Csv newCsv(const std::vector<std::string>& header);
// One line split as above, quotes taken out (UTF-8 in, UTF-8 out).
[[nodiscard]] std::vector<std::string> splitCsvLine(std::string_view line,
                                                    std::vector<bool>* quoted = nullptr);

// Whether the bytes are UTF-8; Windows-1252 to UTF-8 and back ('?' for what it lacks).
[[nodiscard]] bool isUtf8(std::string_view bytes);
[[nodiscard]] std::string utf8FromWindows1252(std::string_view bytes);
[[nodiscard]] std::string windows1252FromUtf8(std::string_view text);

} // namespace ppucconfig::io
