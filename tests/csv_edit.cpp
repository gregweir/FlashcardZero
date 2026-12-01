#include "csv_edit.hpp"
#include "study.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace flashcard;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template <typename Edit>
void check_rejected(Edit edit, const char* message) {
    try {
        edit();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(message);
}

int main() try {
    const auto updated = rewrite_csv_card(
        "\xef\xbb\xbf# deckname=Practice # reversed=1\r\n"
        "\r\n"
        "A,B\r\n"
        "# preserve this comment exactly \r\n"
        "F,G\r\n", 3, CsvCardFields{"#point, here", " \"Quoted\" ", "reversed=0;tag,other"});
    check(updated == "\xef\xbb\xbf# deckname=Practice # reversed=1\r\n"
                     "\r\n"
                     "\"#point, here\",\" \"\"Quoted\"\" \",\"reversed=0;tag,other\"\r\n"
                     "# preserve this comment exactly \r\n"
                     "F,G\r\n", "replace the physical row and preserve surrounding CSV bytes");
    const auto deck = parse_deck("practice.csv", updated);
    check(deck.name == "Practice" && deck.cards.size() == 3 &&
          deck.cards[0].front == "#point, here" && deck.cards[0].back == " \"Quoted\" ",
          "quoted fields and reversal tags round-trip through the deck parser");

    check(rewrite_csv_card("\xef\xbb\xbfOne,Two\r\n# tail", 1, std::nullopt) ==
          "\xef\xbb\xbf# tail", "deleting a first and final card leaves the BOM and comment intact");
    check(rewrite_csv_card("# deckname=Only\n\nOne,Two", 3, std::nullopt) == "# deckname=Only\n\n",
          "deleting the final unterminated row preserves the preceding lines");
    check(rewrite_csv_card("A,B\r\n# tail", std::nullopt, CsvCardFields{"#Front", "Back", ""}) ==
          "A,B\r\n# tail\r\n\"#Front\",Back", "append respects CRLF and an unterminated final line");
    check(rewrite_csv_card("A,B\n", std::nullopt, CsvCardFields{"F", "G", ""}) == "A,B\nF,G\n",
          "append retains a final LF");
    check(rewrite_csv_card("\xef\xbb\xbf", std::nullopt, CsvCardFields{"F", "G", ""}) ==
          "\xef\xbb\xbf" "F,G\n", "append directly after an isolated BOM");
    check(rewrite_csv_card("\xef\xbb\xbf" "A,B\r", 1, CsvCardFields{"  F", "G\t", ""}) ==
          "\xef\xbb\xbf\"  F\",\"G\t\"\r", "replace the first row with its BOM and end bytes intact");

    check_rejected([] { rewrite_csv_card("A,B\n", 2, std::nullopt); }, "reject a missing source row");
    check_rejected([] { rewrite_csv_card("A,B\n", 0, std::nullopt); }, "reject a zero source line");
    check_rejected([] { rewrite_csv_card("# a comment\nA,B\n", 1, std::nullopt); }, "protect comments");
    check_rejected([] { rewrite_csv_card("\nA,B\n", 1, std::nullopt); }, "protect blank lines");
    check_rejected([] { rewrite_csv_card("A,B\n", std::nullopt, std::nullopt); }, "require a row to delete");
    check_rejected([] { rewrite_csv_card("", std::nullopt, CsvCardFields{"F\nG", "B", ""}); },
                   "reject a physical newline inside a field");
    check_rejected([] { rewrite_csv_card("", std::nullopt, CsvCardFields{"F", "B", "tag\rmore"}); },
                   "reject a carriage return inside tags");
    check_rejected([] { rewrite_csv_card("", std::nullopt, CsvCardFields{"   ", "B", ""}); },
                   "require meaningful card text");
    check_rejected([] { rewrite_csv_card("", std::nullopt, CsvCardFields{"F", "B", "reversed=2"}); },
                   "validate edited tags against the existing parser");
    return EXIT_SUCCESS;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
}
