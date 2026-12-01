#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace flashcard {

constexpr int session_limit = 20;
constexpr int maximum_interval = 36500;

struct Card {
    std::string front;
    std::string back;
    std::string id;
    std::vector<std::string> tags;
    std::size_t source_line = 0;
    bool reversed = false;
    std::string source_tags;
    bool morse = false;
};

struct Deck {
    std::string name;
    std::vector<Card> cards;
};

struct CardState {
    int ease = 250;
    int interval = 0;
    int due_day = 0;
    int introduced = -1;
    std::uint64_t last_review = 0;
    bool suspended = false;
};

struct Session {
    int graded = 0;
    int correct = 0;
    int suspended = 0;
    bool closed = false;

    int done() const { return graded + suspended; }
};

struct GradeUndo {
    std::string card_id;
    std::optional<CardState> previous_card;
    Session previous_session;
    bool standalone_session = true;
};

enum class Grade { again = 1, hard, good, easy };

struct ReviewEvent {
    int day;
    std::string deck_file;
    std::string deck_name;
    std::string front;
    Grade grade;
    std::uint64_t sequence;
};

struct DeckActivity {
    std::string name;
    std::array<int, 4> grades{};

    int total() const;
};

using StudyActivity = std::map<int, std::map<std::string, DeckActivity>>;

struct DeckState {
    std::map<std::string, CardState> cards;
    Session session;
    std::uint64_t review_sequence = 0;
    std::optional<GradeUndo> last_grade;
    std::vector<ReviewEvent> history;
};

struct Counts {
    std::size_t due = 0;
    std::size_t fresh = 0;
    std::size_t suspended = 0;
    int next_due = -1;
};

bool valid_utf8(std::string_view text);
Deck parse_deck(std::string_view filename, std::string_view csv, bool allow_empty = false);
int today();
std::string date_string(int day);
int parse_date(const std::string& date);
bool has_tag(const Card& card, std::string_view tag);
Counts summarize(const Deck& deck, const DeckState& state, int day, std::string_view tag = {});
int introduced_today(const DeckState& state, int day);
const Card* next_card(const Deck& deck, const DeckState& state, int day, int new_remaining,
                      bool respect_session_limit = true, std::string_view tag = {});
void record_grade(DeckState& state, const Card& card, Grade grade, int day);
void undo_grade(DeckState& state);
void suspend_card(DeckState& state, const Card& card);
StudyActivity summarize_history(const std::vector<ReviewEvent>& history);

} // namespace flashcard
