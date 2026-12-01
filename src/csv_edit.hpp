#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace flashcard {

struct CsvCardFields {
    std::string_view front;
    std::string_view back;
    std::string_view tags;
};

// Omit the one-based source line to append, or omit the fields to delete a row.
std::string rewrite_csv_card(std::string_view csv, std::optional<std::size_t> source_line,
                             std::optional<CsvCardFields> replacement);

} // namespace flashcard
