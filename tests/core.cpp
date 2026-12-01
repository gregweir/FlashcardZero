#include "study.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace flashcard;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() try {
    const auto deck = parse_deck("demo.csv",
        "\xef\xbb\xbf# deckname=Test deck # reversed=1\r\n"
        "# comment\r\n"
        "\"Qué, tal?\",\"Say \"\"hello\"\"\",greeting\r\n"
        "One way,Only forward,reversed=0;other\r\n"
        "Plain,Answer\r\n"
        "Plain,Answer\r\n");
    check(deck.name == "Test deck" && deck.cards.size() == 5, "metadata and reversal");
    check(deck.cards[0].front == "Qué, tal?" && deck.cards[1].front == "Say \"hello\"", "CSV quotes");
    check(deck.cards[3].id == parse_deck("demo.csv", "Plain,Answer").cards[0].id, "stable identity");
    check(parse_deck("demo.csv", "# reversed=1\nSame,Same\n").cards.size() == 1, "self-reversal dedup");
    check(parse_deck("demo.csv", "# deckname=Two lines\n# reversed=1\nA,B\n").cards.size() == 2,
          "allow metadata on consecutive leading lines");
    bool invalid = false;
    try { parse_deck("bad.csv", "caf\xe9,coffee\n"); }
    catch (const std::runtime_error& e) { invalid = std::string(e.what()).find("UTF-8") != std::string::npos; }
    check(invalid, "reject invalid encoding");
    bool bad_quotes = false;
    try { parse_deck("bad.csv", "a,b\n\"unfinished,b\n"); }
    catch (const std::runtime_error& e) { bad_quotes = std::string(e.what()).find("line 2") != std::string::npos; }
    check(bad_quotes, "report malformed row position");

    DeckState state;
    constexpr int day = 20000;
    check(summarize(deck, state, day).fresh == 5, "count unseen cards");
    const auto* first = next_card(deck, state, day, 3);
    check(first == &deck.cards[0], "select first eligible card");
    record_grade(state, *first, Grade::again, day);
    check(state.cards.at(first->id).ease == 230 && state.cards.at(first->id).due_day == day, "again stays due");
    check(next_card(deck, state, day, 2) == &deck.cards[1], "again after unseen cards");
    check(next_card(deck, state, day, 0) == first, "retries available at daily limit");
    record_grade(state, *first, Grade::good, day);
    check(state.cards.at(first->id).interval == 1 && state.session.correct == 1, "first good grade");
    record_grade(state, *first, Grade::good, day + 1);
    check(state.cards.at(first->id).interval == 2 && state.cards.at(first->id).due_day == day + 3, "good multiplies interval");
    check(introduced_today(state, day) == 1 && introduced_today(state, day + 1) == 0, "count each first grade once");
    record_grade(state, deck.cards[1], Grade::hard, day);
    record_grade(state, deck.cards[2], Grade::easy, day);
    check(state.cards.at(deck.cards[1].id).interval == 1, "first hard grade");
    check(state.cards.at(deck.cards[2].id).interval == 4, "first easy grade");
    suspend_card(state, deck.cards[3]);
    check(summarize(deck, state, day).suspended == 1 && introduced_today(state, day) == 3, "suspension uses no new slot");
    check(next_card(deck, state, day, 3) == &deck.cards[4], "skip suspended card");
    state.session.graded = session_limit - state.session.suspended;
    check(next_card(deck, state, day, 3) == nullptr, "cap the saved session");
    return EXIT_SUCCESS;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
}
