#pragma once

#include "study.hpp"
#include "csv_edit.hpp"

#include <filesystem>

namespace flashcard {

enum class Reveal { both, space, enter };

struct Settings {
    int daily_limit = 10;
    Reveal reveal = Reveal::both;
    int morse_wpm = 15;
};

struct DeckEntry {
    std::filesystem::path file;
    Deck deck;
    DeckState state;
    std::string error;
    std::string csv;
};

class Storage {
public:
    explicit Storage(const std::filesystem::path& home);
    ~Storage();
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;

    void install_starters();
    std::vector<DeckEntry> load_decks() const;
    std::map<int, int> unlisted_introductions(const std::vector<DeckEntry>& decks) const;
    DeckState load_state(const std::filesystem::path& deck) const;
    void save_state(const std::filesystem::path& deck, const DeckState& state) const;
    Settings load_settings() const;
    void save_settings(const Settings& settings) const;
    std::vector<ReviewEvent> study_history() const;
    void save_stats(const StudyActivity& activity) const;
    std::size_t export_history() const;
    void edit_deck(DeckEntry& entry, std::optional<std::size_t> row,
                   std::optional<CsvCardFields> replacement) const;

private:
    std::filesystem::path decks_;
    std::filesystem::path state_;
    std::filesystem::path config_;
    int lock_ = -1;
};

} // namespace flashcard
