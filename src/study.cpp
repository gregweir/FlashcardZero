#include "study.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <numeric>
#include <optional>
#include <stdexcept>

namespace flashcard {
namespace {

std::string_view trim(std::string_view value) {
    constexpr std::string_view whitespace = " \t\r";
    const auto start = value.find_first_not_of(whitespace);
    if (start == std::string_view::npos) return {};
    return value.substr(start, value.find_last_not_of(whitespace) - start + 1);
}

std::string_view take(std::string_view& source, char delimiter) {
    const auto pos = source.find(delimiter);
    const auto value = source.substr(0, pos);
    source = pos == std::string_view::npos ? std::string_view{} : source.substr(pos + 1);
    return value;
}

std::vector<std::string> fields(std::string_view line) {
    std::vector<std::string> result;
    for (;;) {
        std::string field;
        if (!line.empty() && line.front() == '"') {
            line.remove_prefix(1);
            bool closed = false;
            while (!line.empty()) {
                const char c = line.front();
                line.remove_prefix(1);
                if (c == '"') {
                    if (line.empty() || line.front() != '"') {
                        closed = true;
                        break;
                    }
                    line.remove_prefix(1);
                }
                field += c;
            }
            if (!closed || (!line.empty() && line.front() != ',')) {
                throw std::runtime_error("check the double quotes");
            }
        } else {
            const auto part = line.substr(0, line.find(','));
            if (part.find('"') != std::string_view::npos) {
                throw std::runtime_error("put quotes around the whole field");
            }
            line.remove_prefix(part.size());
            field = trim(part);
        }
        result.push_back(std::move(field));
        if (line.empty()) return result;
        line.remove_prefix(1);
    }
}

bool reversal(std::string_view value) {
    if (value == "0") return false;
    if (value == "1") return true;
    throw std::runtime_error("reversed must be 0 or 1");
}

} // namespace

bool valid_utf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto head = static_cast<unsigned char>(text[i++]);
        if (head < 0x80) {
            if (head == 0 || (head < 0x20 && head != '\n' && head != '\r' && head != '\t')) return false;
            continue;
        }
        int left;
        if (head >= 0xc2 && head <= 0xdf) left = 1;
        else if (head >= 0xe0 && head <= 0xef) left = 2;
        else if (head >= 0xf0 && head <= 0xf4) left = 3;
        else return false;

        if (text.size() - i < static_cast<std::size_t>(left)) return false;
        const auto second = static_cast<unsigned char>(text[i]);
        if ((head == 0xe0 && second < 0xa0) || (head == 0xed && second >= 0xa0) ||
            (head == 0xf0 && second < 0x90) || (head == 0xf4 && second >= 0x90)) return false;
        while (left--) {
            if ((static_cast<unsigned char>(text[i++]) & 0xc0) != 0x80) return false;
        }
    }
    return true;
}

Deck parse_deck(std::string_view filename, std::string_view csv, bool allow_empty) {
    if (!valid_utf8(csv)) throw std::runtime_error("Save this file as UTF-8 text.");
    if (csv.substr(0, 3) == "\xef\xbb\xbf") csv.remove_prefix(3);
    Deck deck{std::string(filename.substr(0, filename.find_last_of('.'))), {}};
    bool reversed = false;
    bool morse_deck = false;
    bool in_header = true;
    std::map<std::string, std::size_t> seen;
    const auto add = [&](const std::string& front, const std::string& back, const std::vector<std::string>& tags,
                         std::size_t line, bool reverse, const std::string& source_tags, bool morse) {
        // A literal newline cannot occur inside a field, so the pair is unambiguous.
        auto id = front + '\n' + back;
        const auto [entry, inserted] = seen.try_emplace(id, deck.cards.size());
        if (inserted) {
            deck.cards.push_back({front, back, std::move(id), tags, line, reverse, source_tags, morse});
        } else {
            auto& existing = deck.cards[entry->second];
            existing.morse = existing.morse || morse;
            for (const auto& tag : tags) if (!has_tag(existing, tag)) existing.tags.push_back(tag);
        }
    };
    for (int line_number = 1; !csv.empty(); ++line_number) {
        auto line = take(csv, '\n');
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        try {
            if (trim(line).empty()) continue;
            if (trim(line).front() == '#') {
                if (in_header) {
                    line = trim(line);
                    while (!line.empty()) {
                        const auto entry = trim(take(line, '#'));
                        if (entry.substr(0, 9) == "deckname=") {
                            const auto name = trim(entry.substr(9));
                            if (name.empty()) throw std::runtime_error("deckname is empty");
                            deck.name = name;
                        } else if (entry.substr(0, 9) == "reversed=") {
                            reversed = reversal(trim(entry.substr(9)));
                        } else if (entry == "type=morse") {
                            morse_deck = true;
                        }
                    }
                }
                continue;
            }
            in_header = false;
            auto row = fields(line);
            if (row.size() < 2 || row.size() > 3 || trim(row[0]).empty() || trim(row[1]).empty()) {
                throw std::runtime_error("expected front,back[,tags]");
            }
            if (row[0].size() > 4096 || row[1].size() > 4096) {
                throw std::runtime_error("keep each card side under 4097 bytes");
            }
            if (line.find('\r') != std::string_view::npos) {
                throw std::runtime_error("keep each card on one line");
            }
            bool reverse_row = reversed;
            bool morse = morse_deck;
            std::vector<std::string> card_tags;
            if (row.size() == 3) {
                std::string_view tags = row[2];
                while (!tags.empty()) {
                    const auto tag = trim(take(tags, ';'));
                    if (tag.substr(0, 9) == "reversed=") reverse_row = reversal(tag.substr(9));
                    else if (tag == "morse=1") morse = true;
                    else if (!tag.empty() &&
                             std::find(card_tags.begin(), card_tags.end(), tag) == card_tags.end()) {
                        card_tags.emplace_back(tag);
                    }
                }
            }
            const std::string source_tags = row.size() == 3 ? row[2] : std::string{};
            add(row[0], row[1], card_tags, line_number, false, source_tags, morse);
            if (reverse_row) add(row[1], row[0], card_tags, line_number, true, source_tags, morse);
        } catch (const std::runtime_error& e) {
            throw std::runtime_error("CSV line " + std::to_string(line_number) + ": " + e.what());
        }
    }
    if (deck.cards.empty() && !allow_empty) throw std::runtime_error("This deck has no cards.");
    return deck;
}

int today() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    return static_cast<int>(timegm(&local) / 86400);
}

std::string date_string(int day) {
    const std::time_t midnight = static_cast<std::time_t>(day) * 86400;
    std::tm date{};
    gmtime_r(&midnight, &date);
    char result[24]{};
    std::strftime(result, sizeof(result), "%Y-%m-%d", &date);
    return result;
}

int parse_date(const std::string& value) {
    std::tm date{};
    const char* end = strptime(value.c_str(), "%Y-%m-%d", &date);
    if (!end || *end) throw std::runtime_error("Invalid saved date.");
    const auto day = static_cast<int>(timegm(&date) / 86400);
    if (day < 0 || date_string(day) != value) throw std::runtime_error("Invalid saved date.");
    return day;
}

bool has_tag(const Card& card, std::string_view tag) {
    return tag.empty() || std::find(card.tags.begin(), card.tags.end(), tag) != card.tags.end();
}

Counts summarize(const Deck& deck, const DeckState& state, int day, std::string_view tag) {
    Counts counts;
    for (const auto& card : deck.cards) {
        if (!has_tag(card, tag)) continue;
        const auto it = state.cards.find(card.id);
        if (it != state.cards.end() && it->second.suspended) {
            ++counts.suspended;
        } else if (it == state.cards.end() || it->second.introduced < 0) {
            ++counts.fresh;
        } else {
            const int due = it->second.due_day;
            if (due <= day) ++counts.due;
            if (counts.next_due < 0 || due < counts.next_due) counts.next_due = due;
        }
    }
    return counts;
}

int introduced_today(const DeckState& state, int day) {
    return static_cast<int>(std::count_if(state.cards.begin(), state.cards.end(),
        [day](const auto& entry) { return entry.second.introduced == day; }));
}

const Card* next_card(const Deck& deck, const DeckState& state, int day, int new_remaining,
                      bool respect_session_limit, std::string_view tag) {
    if (respect_session_limit && state.session.done() >= session_limit) return nullptr;
    const Card* due = nullptr;
    const Card* fresh = nullptr;
    const Card* retry = nullptr;
    int earliest = 0;
    std::uint64_t oldest_review = 0;
    for (const auto& card : deck.cards) {
        if (!has_tag(card, tag)) continue;
        const auto it = state.cards.find(card.id);
        if (it != state.cards.end() && it->second.suspended) continue;
        if (it == state.cards.end() || it->second.introduced < 0) {
            if (!fresh && new_remaining > 0) fresh = &card;
            continue;
        }
        const auto& saved = it->second;
        if (saved.due_day > day) continue;
        if (saved.interval == 0 && saved.due_day == day) {
            if (!retry || saved.last_review < oldest_review) {
                retry = &card;
                oldest_review = saved.last_review;
            }
        } else if (!due || saved.due_day < earliest) {
            due = &card;
            earliest = saved.due_day;
        }
    }
    if (due) return due;
    if (fresh) return fresh;
    return retry;
}

void record_grade(DeckState& state, const Card& card, Grade grade, int day) {
    const auto [entry, inserted] = state.cards.try_emplace(card.id);
    auto& saved = entry->second;
    state.last_grade = GradeUndo{card.id, inserted ? std::optional<CardState>{} : saved, state.session};
    if (saved.introduced < 0) saved.introduced = day;
    const int prior = saved.interval;
    switch (grade) {
        case Grade::again:
            saved.ease = std::max(130, saved.ease - 20);
            saved.interval = 0;
            break;
        case Grade::hard:
            saved.ease = std::max(130, saved.ease - 15);
            saved.interval = std::max(prior + 1, (prior * 120 + 50) / 100);
            break;
        case Grade::good:
            saved.interval = prior == 0 ? 1 : (prior * saved.ease + 50) / 100;
            break;
        case Grade::easy:
            saved.ease = std::min(350, saved.ease + 15);
            saved.interval = prior == 0 ? 4 : (prior * (saved.ease + 30) + 50) / 100;
            break;
    }
    if (grade != Grade::again) saved.interval = std::clamp(saved.interval, prior + 1, maximum_interval + 1);
    saved.interval = std::min(saved.interval, maximum_interval);
    saved.due_day = day + saved.interval;
    saved.last_review = ++state.review_sequence;
    ++state.session.graded;
    if (grade != Grade::again) ++state.session.correct;
}

void undo_grade(DeckState& state) {
    if (!state.last_grade) return;
    if (!state.history.empty() && state.history.back().sequence == state.review_sequence) state.history.pop_back();
    const auto& undo = *state.last_grade;
    if (undo.previous_card) state.cards.insert_or_assign(undo.card_id, *undo.previous_card);
    else state.cards.erase(undo.card_id);
    if (undo.standalone_session) state.session = undo.previous_session;
    state.last_grade.reset();
}

int DeckActivity::total() const {
    return std::accumulate(grades.begin(), grades.end(), 0);
}

StudyActivity summarize_history(const std::vector<ReviewEvent>& history) {
    StudyActivity result;
    for (const auto& event : history) {
        auto& deck = result[event.day][event.deck_file];
        deck.name = event.deck_name;
        ++deck.grades.at(static_cast<std::size_t>(event.grade) - 1);
    }
    return result;
}

void suspend_card(DeckState& state, const Card& card) {
    state.cards[card.id].suspended = true;
    ++state.session.suspended;
    state.last_grade.reset();
}

} // namespace flashcard
