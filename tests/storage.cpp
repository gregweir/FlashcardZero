#include "storage.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unistd.h>

using namespace flashcard;
namespace fs = std::filesystem;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct TempHome {
    fs::path path;
    TempHome() {
        char pattern[] = "/tmp/flashcardzero-test-XXXXXX";
        const char* dir = mkdtemp(pattern);
        if (!dir) throw std::runtime_error("Could not create test home");
        path = dir;
    }
    ~TempHome() { fs::remove_all(path); }
};

int main() try {
    TempHome home;
    const auto file = home.path / "decks/one.csv";
    {
        Storage disk(home.path);
        disk.install_starters();
        const auto starters = disk.load_decks();
        check(starters.size() == 2 && starters[0].deck.cards.size() == 20 &&
              starters[1].deck.cards.size() == 48, "install both starter decks with eight audio cards");
        check(std::count_if(starters[1].deck.cards.begin(), starters[1].deck.cards.end(),
                           [](const Card& card) { return card.morse; }) == 8, "mark the eight audio cards");
        std::ofstream(file) << "Question,Answer\n";
        auto deck = parse_deck("one.csv", "Question,Answer\n");
        DeckState state;
        record_grade(state, deck.cards[0], Grade::easy, 20000);
        disk.save_state(file, state);
        disk.save_settings({5, Reveal::enter, 12});
        bool locked = false;
        try { Storage concurrent(home.path); }
        catch (const std::runtime_error&) { locked = true; }
        check(locked, "prevent two writers for the same home");
    }
    {
        Storage reopened(home.path);
        check(reopened.load_settings().daily_limit == 5 && reopened.load_settings().reveal == Reveal::enter,
              "settings survive reopening");
        check(reopened.load_settings().morse_wpm == 12, "save Morse speed");
        const auto state = reopened.load_state(file);
        check(state.session.graded == 1 && state.session.correct == 1 &&
              state.cards.begin()->second.due_day == 20004 && state.cards.begin()->second.introduced == 20000,
              "grade and session counters survive reopening");
        const auto deck = parse_deck("one.csv", "Question,Answer\n");
        auto regraded = state;
        record_grade(regraded, deck.cards[0], Grade::again, 20004);
        reopened.save_state(file, regraded);
        auto undone = reopened.load_state(file);
        undo_grade(undone);
        const auto& card = undone.cards.at(deck.cards[0].id);
        check(card.ease == 265 && card.interval == 4 && card.due_day == 20004 &&
              card.introduced == 20000 && card.last_review == 1 &&
              undone.session.graded == 1 && undone.session.correct == 1,
              "undo restores the prior card schedule and accuracy from disk");
        reopened.save_state(file, undone);
        check(!reopened.load_state(file).last_grade, "a grade can only be undone once");
        const auto legacy_file = home.path / "decks/legacy.csv";
        std::ofstream(home.path / "decks/.state/legacy.json") << R"({
            "version": 1,
            "review_sequence": 1,
            "session": {"graded": 1, "correct": 1, "suspended": 0, "closed": true},
            "cards": {"Front\nBack": {
                "ease_percent": 250, "interval_days": 1, "introduced": "2026-12-01",
                "due_date": "2026-12-02", "last_review": 1, "suspended": false
            }}
        })";
        const auto legacy = reopened.load_state(legacy_file);
        check(!legacy.last_grade && legacy.session.closed && legacy.session.graded == 1 &&
              legacy.cards.at("Front\nBack").due_day == parse_date("2026-12-02"),
              "read older progress files without an undo record");
        std::ofstream(home.path / "decks/.state/one.json.tmp") << "{";
        check(reopened.load_state(file).session.graded == 1, "ignore interrupted temp file");
        std::ofstream(home.path / "decks/.state/one.json") << "{";
        const auto decks = reopened.load_decks();
        check(decks.size() == 3 && !decks.back().error.empty(), "report corrupt state on its own deck");
    }
    TempHome custom;
    fs::create_directory(custom.path / "decks");
    std::ofstream(custom.path / "decks/my.csv") << "Q,A\n";
    Storage disk(custom.path);
    disk.install_starters();
    check(disk.load_decks().size() == 1, "preserve a pre-existing deck folder");
    fs::remove(custom.path / "decks/my.csv");
    disk.install_starters();
    check(disk.load_decks().empty(), "seed on first run only");
    return EXIT_SUCCESS;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
}
