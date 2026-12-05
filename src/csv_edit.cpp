#include "csv_edit.hpp"
#include "study.hpp"

#include <stdexcept>

namespace flashcard {
namespace {

constexpr std::string_view utf8_bom = "\xef\xbb\xbf";
constexpr std::string_view row_whitespace = " \t\r";

void append_field(std::string& row, std::string_view field, bool first = false) {
    if (field.find_first_of("\r\n") != std::string_view::npos) {
        throw std::runtime_error("Keep each card on one line.");
    }
    if (field.empty()) return;

    const bool needs_quotes = field.find_first_of(",\"") != std::string_view::npos ||
        row_whitespace.find(field.front()) != std::string_view::npos ||
        row_whitespace.find(field.back()) != std::string_view::npos ||
        (first && (field.front() == '#' || field.substr(0, utf8_bom.size()) == utf8_bom));
    if (!needs_quotes) {
        row += field;
        return;
    }

    row += '"';
    for (const char character : field) {
        if (character == '"') row += '"';
        row += character;
    }
    row += '"';
}

std::string serialize_row(const CsvCardFields& fields) {
    std::string row;
    append_field(row, fields.front, true);
    row += ',';
    append_field(row, fields.back);
    if (!fields.tags.empty()) {
        row += ',';
        append_field(row, fields.tags);
    }
    parse_deck("card.csv", row);
    return row;
}

} // namespace

std::string rewrite_csv_card(std::string_view csv, std::optional<std::size_t> source_line,
                             std::optional<CsvCardFields> replacement) {
    const std::size_t content_start = csv.substr(0, utf8_bom.size()) == utf8_bom ? utf8_bom.size() : 0;
    std::string result(csv);
    if (!source_line) {
        if (!replacement) throw std::runtime_error("Choose a card row to delete.");
        const bool empty = csv.size() == content_start;
        const auto last_newline = csv.rfind('\n');
        const bool crlf = last_newline != std::string_view::npos && last_newline > content_start &&
            csv[last_newline - 1] == '\r';
        const std::string_view line_ending = crlf ? "\r\n" : "\n";
        const bool final_newline = !empty && csv.back() == '\n';
        if (!empty && !final_newline) result += csv.back() == '\r' ? "\n" : line_ending;
        result += serialize_row(*replacement);
        if (empty || final_newline) result += line_ending;
        return result;
    }

    auto row_start = content_start;
    for (std::size_t line = 1; line < *source_line && row_start < csv.size(); ++line) {
        const auto newline = csv.find('\n', row_start);
        row_start = newline == std::string_view::npos ? csv.size() : newline + 1;
    }
    if (*source_line == 0 || row_start == csv.size()) {
        throw std::runtime_error("This card row is no longer in the CSV.");
    }

    const auto newline = csv.find('\n', row_start);
    const auto row_end = newline == std::string_view::npos ? csv.size() : newline;
    auto content_end = row_end;
    if (content_end > row_start && csv[content_end - 1] == '\r') --content_end;
    const auto row = csv.substr(row_start, content_end - row_start);
    const auto first = row.find_first_not_of(row_whitespace);
    if (first == std::string_view::npos || row[first] == '#') {
        throw std::runtime_error("This CSV line does not contain a card.");
    }

    if (replacement) {
        result.replace(row_start, row.size(), serialize_row(*replacement));
    } else {
        const auto next_row = newline == std::string_view::npos ? row_end : newline + 1;
        result.erase(row_start, next_row - row_start);
    }
    return result;
}

} // namespace flashcard
