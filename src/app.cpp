#include "app.hpp"
#include "assets.hpp"
#include "stats_chart.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <utility>

namespace flashcard {
namespace {

constexpr std::uint32_t background = 0x13191C;
constexpr std::uint32_t surface = 0x212B30;
constexpr std::uint32_t selection = 0x303C40;
constexpr std::uint32_t accent = 0xFFBE70;
constexpr std::uint32_t text = 0xF2F6F5;
constexpr std::uint32_t muted = 0xBED0D3;
constexpr std::uint32_t danger = 0xFFB0A7;
constexpr std::array<int, 4> limits{3, 5, 10, 20};

const char* reveal_label(Reveal reveal) {
    switch (reveal) {
        case Reveal::space: return "Space";
        case Reveal::enter: return "Enter";
        default: return "Space / Enter";
    }
}

constexpr std::string_view tone_tag = "tone";

bool has_tone_cards(const DeckEntry& entry) {
    return entry.error.empty() && std::any_of(entry.deck.cards.begin(), entry.deck.cards.end(), [](const Card& card) {
        return card.morse && has_tag(card, tone_tag);
    });
}

bool utf8_tail(char byte) {
    return (static_cast<unsigned char>(byte) & 0xc0) == 0x80;
}

} // namespace

App::App(const std::filesystem::path& home) : screen_(lv_screen_active()), home_(home), day_(today()) {
    study_font_ = lv_tiny_ttf_create_data(assets::fcz_study_font, assets::fcz_study_font_size, 20);
    text_font_ = lv_tiny_ttf_create_data(assets::fcz_study_font, assets::fcz_study_font_size, 15);
    study_fallback_ = lv_tiny_ttf_create_data(assets::fcz_cjk_font, assets::fcz_cjk_font_size, 20);
    text_fallback_ = lv_tiny_ttf_create_data(assets::fcz_cjk_font, assets::fcz_cjk_font_size, 15);
    if (study_font_) study_font_->fallback = study_fallback_;
    if (text_font_) text_font_->fallback = text_fallback_;
    refresh_decks();
    render();
}

App::~App() {
    lv_obj_clean(screen_);
    if (study_font_) lv_tiny_ttf_destroy(study_font_);
    if (text_font_) lv_tiny_ttf_destroy(text_font_);
    if (study_fallback_) lv_tiny_ttf_destroy(study_fallback_);
    if (text_fallback_) lv_tiny_ttf_destroy(text_fallback_);
}

void App::refresh_decks() {
    try {
        if (!disk_) disk_ = std::make_unique<Storage>(home_);
        disk_->install_starters();
        const auto previous = selected_ < decks_.size() ? decks_[selected_].file : std::filesystem::path{};
        auto decks = disk_->load_decks();
        auto unlisted = disk_->unlisted_introductions(decks);
        decks_ = std::move(decks);
        unlisted_introductions_ = std::move(unlisted);
        const auto found = std::find_if(decks_.begin(), decks_.end(),
            [&](const DeckEntry& deck) { return deck.file == previous; });
        selected_ = found == decks_.end() ? 0 : static_cast<std::size_t>(found - decks_.begin());
        day_ = today();
        current_ = nullptr;
        settings_error_.clear();
        try {
            settings_ = disk_->load_settings();
        } catch (const std::exception& e) {
            settings_ = {};
            settings_error_ = e.what();
        }
        page_ = Page::decks;
        refresh_stats();
    } catch (const std::exception& e) {
        error("Storage", e.what());
    }
}

void App::error(std::string name, std::string message) {
    if (page_ != Page::error) error_return_ = page_;
    error_title_ = std::move(name);
    error_message_ = std::move(message);
    page_ = Page::error;
}

void App::recover_error() {
    if (error_return_ == Page::decks || error_return_ == Page::settings || error_return_ == Page::info) {
        page_ = error_return_;
        return;
    }
    const auto previous = error_return_;
    const bool studying = previous == Page::review || previous == Page::summary || previous == Page::suspend;
    const auto deck_index = studying ? review_deck_ : selected_;
    const auto file = deck_index < decks_.size() ? decks_[deck_index].file : std::filesystem::path{};
    error_return_ = Page::decks;
    refresh_decks();
    const auto deck = std::find_if(decks_.begin(), decks_.end(), [&](const DeckEntry& entry) { return entry.file == file; });
    if (page_ != Page::decks || deck == decks_.end() || !deck->error.empty()) return;
    selected_ = static_cast<std::size_t>(deck - decks_.begin());
    if (previous == Page::restore) {
        restoring_ = 0;
        page_ = Page::restore;
    } else {
        open_deck();
    }
}

void App::go_back() {
    switch (page_) {
        case Page::decks: running_ = false; break;
        case Page::all_preview: page_ = preview_return_; break;
        case Page::summary: page_ = current_ ? Page::review : Page::decks; break;
        case Page::suspend: page_ = Page::review; break;
        case Page::error: recover_error(); break;
        case Page::review:
        case Page::settings:
        case Page::info:
        case Page::restore:
        case Page::tag_picker:
        case Page::stats:
        case Page::exported:
        case Page::deck_help:
            page_ = Page::decks;
            break;
        case Page::editor:
            if (editor_step_) {
                --editor_step_;
                editor_cursor_ = editor_fields_[editor_step_].size();
            } else {
                page_ = editor_fields_ == original_fields_ ? editor_return_ : Page::discard_edit;
            }
            editor_message_.clear();
            break;
        case Page::discard_edit:
            page_ = Page::editor;
            break;
        case Page::delete_card:
            page_ = Page::review;
            editor_message_.clear();
            break;
    }
}

int App::new_remaining(const DeckState* replacement) const {
    int remaining = settings_.daily_limit;
    const auto inactive = unlisted_introductions_.find(day_);
    if (inactive != unlisted_introductions_.end()) remaining -= inactive->second;
    for (std::size_t i = 0; i < decks_.size() && remaining > 0; ++i) {
        const auto& state = i == review_deck_ && replacement ? *replacement : decks_[i].state;
        remaining -= introduced_today(state, day_);
    }
    return std::max(0, remaining);
}

void App::open_deck() {
    if (decks_.empty()) return;
    auto& entry = decks_[selected_];
    if (!entry.error.empty()) {
        error(entry.deck.name, entry.error);
        return;
    }
    day_ = today();
    all_decks_ = false;
    review_deck_ = selected_;
    auto& state = entry.state;
    if (state.session.closed) state.session = {};
    show_card(next_card(entry.deck, state, day_, new_remaining(), true, review_tag_));
}

void App::open_tags() {
    if (decks_.empty()) return;
    std::set<std::string> unique;
    for (const auto& entry : decks_) {
        if (!entry.error.empty()) continue;
        for (const auto& card : entry.deck.cards) unique.insert(card.tags.begin(), card.tags.end());
    }
    tags_ = {""};
    tags_.insert(tags_.end(), unique.begin(), unique.end());
    tag_index_ = 0;
    page_ = Page::tag_picker;
}

void App::tag_key(Key key) {
    if (key == Key::up && tag_index_ > 0) --tag_index_;
    else if (key == Key::down && tag_index_ + 1 < tags_.size()) ++tag_index_;
    else if (key == Key::enter || key == Key::review_due) {
        review_tag_ = tags_[tag_index_];
        if (key == Key::enter) open_deck();
        else preview_all_decks();
    }
}

void App::preview_all_decks() {
    if (decks_.empty()) return;
    day_ = today();
    preview_return_ = page_;
    page_ = Page::all_preview;
}

void App::open_all_decks() {
    if (decks_.empty()) return;
    day_ = today();
    all_decks_ = true;
    mixed_session_ = {};
    mixed_undo_.reset();
    review_deck_ = selected_;
    show_card(next_mixed_card());
}

int App::review_budget() const {
    if (!all_decks_) return new_remaining();
    return std::max(0, settings_.daily_limit - introduced_today(decks_[review_deck_].state, day_));
}

const Session& App::review_session() const {
    return all_decks_ ? mixed_session_ : decks_[review_deck_].state.session;
}

const Card* App::next_mixed_card() {
    if (mixed_session_.done() >= session_limit) return nullptr;
    const Card* next = nullptr;
    auto best = std::make_pair(3, 0);
    auto best_deck = review_deck_;
    // Rotate the starting deck so equally ranked retries cannot starve another deck.
    const auto start = mixed_session_.done() ? review_deck_ + 1 : 0;
    for (std::size_t offset = 0; offset < decks_.size(); ++offset) {
        const auto index = (start + offset) % decks_.size();
        const auto& entry = decks_[index];
        if (!entry.error.empty()) continue;
        const auto& state = entry.state;
        const int budget = settings_.daily_limit - introduced_today(state, day_);
        const auto* card = next_card(entry.deck, state, day_, budget, false, review_tag_);
        if (!card) continue;
        const auto saved = state.cards.find(card->id);
        auto rank = std::make_pair(1, 0);
        if (saved != state.cards.end() && saved->second.introduced >= 0) {
            const auto& progress = saved->second;
            rank = progress.interval == 0 && progress.due_day == day_ ? std::make_pair(2, 0)
                                                                    : std::make_pair(0, progress.due_day);
        }
        if (rank < best) {
            next = card;
            best = rank;
            best_deck = index;
        }
    }
    review_deck_ = best_deck;
    return next;
}

void App::show_card(const Card* card) {
    morse_audio_.stop();
    morse_error_.clear();
    current_ = card;
    review_stage_ = ReviewStage::question;
    page_ = current_ ? Page::review : Page::summary;
    if (current_ && current_->morse) play_morse();
}

void App::play_morse() {
    const auto& front = current_->front;
    if (!front.empty() && front.size() <= 6 && front.find_first_not_of(".-") == std::string::npos) {
        morse_audio_.play_pattern(front, settings_.morse_wpm);
    } else {
        morse_audio_.play(front, settings_.morse_wpm);
    }
    morse_error_ = morse_audio_.error();
}

void App::update() {
    morse_audio_.update();
    if (!running_ || page_ != Page::review || !current_ || !current_->morse) return;
    const auto error = morse_audio_.error();
    if (!error.empty() && error != morse_error_) {
        morse_error_ = error;
        render();
    }
}

void App::continue_review(const Card* next) {
    if (next) {
        show_card(next);
    } else {
        review_stage_ = ReviewStage::finished;
        page_ = Page::summary;
    }
}

void App::save_review(DeckState state, bool keep_answer) {
    auto& entry = decks_[review_deck_];
    const auto* next = all_decks_ ? nullptr : next_card(entry.deck, state, day_, new_remaining(&state), true, review_tag_);
    int mixed_correct = 0;
    if (all_decks_) {
        if (state.last_grade) {
            mixed_correct = state.session.correct - state.last_grade->previous_session.correct;
            state.last_grade->standalone_session = false;
        }
        state.session = entry.state.session;
    } else {
        state.session.closed = next == nullptr;
    }
    try {
        disk_->save_state(entry.file, state);
        entry.state = std::move(state);
        if (entry.state.last_grade) refresh_stats();
        if (all_decks_) {
            if (entry.state.last_grade) {
                mixed_before_grade_ = mixed_session_;
                mixed_undo_ = review_deck_;
                ++mixed_session_.graded;
                mixed_session_.correct += mixed_correct;
            } else {
                ++mixed_session_.suspended;
                mixed_undo_.reset();
            }
        }
        if (keep_answer) review_stage_ = ReviewStage::again_saved;
        else continue_review(all_decks_ ? next_mixed_card() : next);
    } catch (const std::exception& e) {
        error("Save error", e.what());
    }
}

const Card* App::undo_card() const {
    if (all_decks_ && !mixed_undo_) return nullptr;
    const auto& entry = decks_[all_decks_ ? *mixed_undo_ : review_deck_];
    if (!entry.state.last_grade) return nullptr;
    const auto found = std::find_if(entry.deck.cards.begin(), entry.deck.cards.end(), [&](const Card& card) {
        return card.id == entry.state.last_grade->card_id && has_tag(card, review_tag_);
    });
    return found == entry.deck.cards.end() ? nullptr : &*found;
}

void App::undo_last_grade() {
    const auto* card = undo_card();
    if (!card) return;
    if (all_decks_) review_deck_ = *mixed_undo_;
    auto& entry = decks_[review_deck_];
    auto state = entry.state;
    const auto previous = state.last_grade->previous_card;
    undo_grade(state);
    day_ = today();
    const auto remaining = all_decks_ ? settings_.daily_limit - introduced_today(state, day_) : new_remaining(&state);
    try {
        disk_->save_state(entry.file, state);
        entry.state = std::move(state);
        refresh_stats();
        if (all_decks_) {
            mixed_session_ = mixed_before_grade_;
            mixed_undo_.reset();
        }
        if ((previous && previous->introduced >= 0) || remaining > 0) {
            show_card(card);
            review_stage_ = ReviewStage::answer;
            morse_audio_.stop();
        } else {
            show_card(all_decks_ ? next_mixed_card() : next_card(entry.deck, entry.state, day_, remaining, true, review_tag_));
        }
    } catch (const std::exception& e) {
        error("Undo save error", e.what());
    }
}

void App::review_key(Key key) {
    if (key == Key::undo) {
        undo_last_grade();
    } else if (key == Key::play_morse && current_ && current_->morse) {
        play_morse();
    } else if (key == Key::edit_card) {
        begin_edit(false);
    } else if (key == Key::delete_card && current_) {
        editing_deck_ = review_deck_;
        editing_row_ = current_->source_line;
        editor_return_ = Page::review;
        editor_message_.clear();
        page_ = Page::delete_card;
    } else if (key == Key::end || (key == Key::enter && review_stage_ == ReviewStage::finished)) {
        page_ = Page::summary;
    } else if (review_stage_ == ReviewStage::again_saved) {
        if (key == Key::space || key == Key::enter) {
            const auto& entry = decks_[review_deck_];
            day_ = today();
            continue_review(all_decks_ ? next_mixed_card() : next_card(entry.deck, entry.state, day_, new_remaining(), true, review_tag_));
        }
    } else if (review_stage_ == ReviewStage::finished) {
        return;
    } else if (key == Key::suspend) {
        page_ = Page::suspend;
    } else if (review_stage_ == ReviewStage::question) {
        if ((key == Key::enter && settings_.reveal != Reveal::space) ||
            (key == Key::space && settings_.reveal != Reveal::enter)) {
            review_stage_ = ReviewStage::answer;
            morse_audio_.stop();
        }
    } else if (key >= Key::again && key <= Key::easy) {
        auto state = decks_[review_deck_].state;
        day_ = today();
        // A session left on screen at midnight still has its current card.
        const auto grade = static_cast<Grade>(1 + static_cast<int>(key) - static_cast<int>(Key::again));
        record_grade(state, *current_, grade, day_);
        const auto& entry = decks_[review_deck_];
        state.history.push_back({day_, entry.file.filename().string(), entry.deck.name, current_->front, grade,
                                 state.review_sequence});
        save_review(std::move(state), key == Key::again);
    }
}

bool App::accepts_text() const {
    return page_ == Page::editor && !help_;
}

void App::text_input(std::string_view input) {
    if (!accepts_text() || input.find_first_of("\r\n") != std::string_view::npos || !valid_utf8(input)) return;
    auto& field = editor_fields_[editor_step_];
    if (field.size() + input.size() > 4096) return;
    field.insert(editor_cursor_, input);
    editor_cursor_ += input.size();
    editor_message_.clear();
    render();
}

void App::begin_edit(bool append) {
    if (decks_.empty() || (!append && !current_)) return;
    editing_deck_ = append ? selected_ : review_deck_;
    if (!decks_[editing_deck_].error.empty()) return;
    editor_return_ = page_;
    editing_row_.reset();
    editor_fields_ = {};
    editor_step_ = 0;
    editor_message_.clear();
    if (!append) {
        editing_row_ = current_->source_line;
        editor_fields_ = {current_->reversed ? current_->back : current_->front,
                          current_->reversed ? current_->front : current_->back, current_->source_tags};
    }
    original_fields_ = editor_fields_;
    editor_cursor_ = editor_fields_[0].size();
    page_ = Page::editor;
}

void App::editor_key(Key key) {
    auto& field = editor_fields_[editor_step_];
    if (key == Key::left || key == Key::erase_text) {
        if (editor_cursor_ != 0) {
            auto start = editor_cursor_ - 1;
            while (start != 0 && utf8_tail(field[start])) --start;
            if (key == Key::erase_text) field.erase(start, editor_cursor_ - start);
            editor_cursor_ = start;
        }
        editor_message_.clear();
    } else if (key == Key::right) {
        if (editor_cursor_ < field.size()) {
            do {
                ++editor_cursor_;
            } while (editor_cursor_ < field.size() && utf8_tail(field[editor_cursor_]));
        }
        editor_message_.clear();
    } else if (key == Key::enter) {
        if (editor_step_ == 2) {
            save_edit(false);
        } else if (editor_fields_[editor_step_].find_first_not_of(" \t") != std::string::npos) {
            ++editor_step_;
            editor_cursor_ = editor_fields_[editor_step_].size();
            editor_message_.clear();
        } else {
            editor_message_ = "Enter text for this side.";
        }
    }
}

void App::save_edit(bool remove) {
    auto& entry = decks_[editing_deck_];
    try {
        std::optional<CsvCardFields> replacement;
        if (!remove) replacement = CsvCardFields{editor_fields_[0], editor_fields_[1], editor_fields_[2]};
        disk_->edit_deck(entry, editing_row_, replacement);
    } catch (const std::exception& e) {
        editor_message_ = e.what();
        return;
    }
    if (editor_return_ == Page::decks) {
        page_ = Page::decks;
        return;
    }
    current_ = nullptr;
    day_ = today();
    show_card(all_decks_ ? next_mixed_card()
                         : next_card(entry.deck, entry.state, day_, new_remaining(), true, review_tag_));
}

void App::change_settings(Key key) {
    if (key == Key::up || key == Key::down) {
        settings_row_ = (settings_row_ + (key == Key::up ? 2 : 1)) % 3;
    } else if (key == Key::left || key == Key::right) {
        const int delta = key == Key::right ? 1 : -1;
        if (settings_row_ == 0) {
            const auto pos = std::find(limits.begin(), limits.end(), pending_.daily_limit) - limits.begin();
            const auto count = static_cast<int>(limits.size());
            pending_.daily_limit = limits[(pos + delta + count) % count];
        } else if (settings_row_ == 1) {
            pending_.reveal = static_cast<Reveal>((static_cast<int>(pending_.reveal) + delta + 3) % 3);
        } else {
            pending_.morse_wpm = std::clamp(pending_.morse_wpm + delta, 5, 18);
        }
    } else if (key == Key::enter) {
        try {
            disk_->save_settings(pending_);
            settings_ = pending_;
            page_ = Page::decks;
        } catch (const std::exception& e) {
            error("Settings save error", e.what());
        }
    }
}

void App::restore_key(Key key) {
    auto& entry = decks_[selected_];
    std::vector<const Card*> cards;
    for (const auto& card : entry.deck.cards) {
        const auto saved = entry.state.cards.find(card.id);
        if (saved != entry.state.cards.end() && saved->second.suspended) cards.push_back(&card);
    }
    if (key == Key::up && restoring_ > 0) {
        --restoring_;
    } else if (key == Key::down && restoring_ + 1 < cards.size()) {
        ++restoring_;
    } else if (key == Key::enter && !cards.empty()) {
        auto state = entry.state;
        state.cards.at(cards[restoring_]->id).suspended = false;
        try {
            disk_->save_state(entry.file, state);
            entry.state = std::move(state);
            if (restoring_ > 0 && restoring_ == cards.size() - 1) --restoring_;
            if (cards.size() == 1) page_ = Page::decks;
        } catch (const std::exception& e) {
            error("Save error", e.what());
        }
    }
}

std::vector<App::DeckAction> App::deck_actions() const {
    std::vector<DeckAction> actions;
    if (!decks_.empty()) {
        actions = {{Key::enter, "Study selected deck", "Enter"},
                   {Key::review_due, "Review all", "R"},
                   {Key::tags, "Choose a tag", "G"}};
        const auto& entry = decks_[selected_];
        if (has_tone_cards(entry)) actions.push_back({Key::play_morse, "Listen to Morse", "P"});
        if (entry.error.empty()) actions.push_back({Key::add_card, "Add a card to this deck", "A"});
    }
    actions.push_back({Key::info, "Import or reload decks", "N"});
    actions.push_back({Key::settings, "Settings", "T"});
    if (disk_) {
        actions.push_back({Key::stats, "Study stats", "V"});
        actions.push_back({Key::export_history, "Export study history", "W"});
    }
    if (!decks_.empty() && decks_[selected_].error.empty()) {
        actions.push_back({Key::restore, "Restore suspended cards", "U"});
    }
    return actions;
}

void App::deck_help_key(Key key) {
    const auto actions = deck_actions();
    if (key == Key::up && action_index_ > 0) {
        --action_index_;
    } else if (key == Key::down && action_index_ + 1 < actions.size()) {
        ++action_index_;
    } else if (key == Key::enter || std::any_of(actions.begin(), actions.end(),
                                                [&](const auto& action) { return action.key == key; })) {
        page_ = Page::decks;
        deck_key(key == Key::enter ? actions[action_index_].key : key);
    }
}

void App::deck_key(Key key) {
    switch (key) {
        case Key::up:
            if (selected_ > 0) --selected_;
            break;
        case Key::down:
            if (selected_ + 1 < decks_.size()) ++selected_;
            break;
        case Key::enter:
            review_tag_.clear();
            open_deck();
            break;
        case Key::review_due:
            review_tag_.clear();
            preview_all_decks();
            break;
        case Key::play_morse:
            if (!decks_.empty() && has_tone_cards(decks_[selected_])) {
                review_tag_ = tone_tag;
                open_deck();
            }
            break;
        case Key::tags:
            open_tags();
            break;
        case Key::stats:
            if (disk_) {
                refresh_stats();
                day_ = today();
                page_ = Page::stats;
            }
            break;
        case Key::add_card:
            begin_edit(true);
            break;
        case Key::export_history:
            if (disk_) {
                try {
                    export_count_ = disk_->export_history();
                    page_ = Page::exported;
                } catch (const std::exception& e) {
                    error("Export error", e.what());
                }
            }
            break;
        case Key::info:
            page_ = Page::info;
            break;
        case Key::quit:
            running_ = false;
            break;
        case Key::settings:
            if (!settings_error_.empty()) error("Settings", settings_error_);
            else if (disk_) {
                pending_ = settings_;
                settings_row_ = 0;
                page_ = Page::settings;
            }
            break;
        case Key::restore:
            if (!decks_.empty() && decks_[selected_].error.empty()) {
                restoring_ = 0;
                page_ = Page::restore;
            }
            break;
        default:
            break;
    }
}

void App::key(Key key) {
    if (key == Key::none) return;
    if (key == Key::home) {
        running_ = false;
        return;
    }
    if (accepts_text() && key != Key::back) {
        editor_key(key);
        render();
        return;
    }
    if (key == Key::help) {
        if (page_ == Page::decks) {
            action_index_ = 0;
            page_ = Page::deck_help;
        } else if (page_ == Page::deck_help) {
            page_ = Page::decks;
        } else {
            help_ = !help_;
        }
        render();
        return;
    }
    if (help_) {
        if (key == Key::back) {
            help_ = false;
            render();
        } else if (scroll_ && (key == Key::up || key == Key::down)) {
            lv_obj_scroll_by(scroll_, 0, key == Key::up ? 29 : -29, LV_ANIM_OFF);
        }
        return;
    }
    if (key == Key::back) {
        go_back();
        if (running_) render();
        return;
    }
    if (scroll_ && (key == Key::up || key == Key::down) &&
        page_ != Page::settings && page_ != Page::decks && page_ != Page::restore) {
        lv_obj_scroll_by(scroll_, 0, key == Key::up ? 29 : -29, LV_ANIM_OFF);
        return;
    }

    switch (page_) {
        case Page::decks:
            deck_key(key);
            break;
        case Page::deck_help:
            deck_help_key(key);
            break;
        case Page::all_preview:
            if (key == Key::enter || key == Key::review_due) open_all_decks();
            break;
        case Page::review:
            review_key(key);
            break;
        case Page::suspend:
            if (key == Key::yes) {
                auto state = decks_[review_deck_].state;
                suspend_card(state, *current_);
                day_ = today();
                save_review(std::move(state));
            }
            break;
        case Page::settings:
            change_settings(key);
            break;
        case Page::restore:
            restore_key(key);
            break;
        case Page::tag_picker:
            tag_key(key);
            break;
        case Page::stats:
            break;
        case Page::exported:
            if (key == Key::enter) page_ = Page::decks;
            break;
        case Page::editor:
            break;
        case Page::discard_edit:
            if (key == Key::yes) page_ = editor_return_;
            break;
        case Page::delete_card:
            if (key == Key::yes) save_edit(true);
            break;
        case Page::info:
        case Page::error:
            if (key == Key::enter) refresh_decks();
            else if (key == Key::quit && page_ == Page::error) running_ = false;
            break;
        case Page::summary:
            if (key == Key::enter) refresh_decks();
            else if (key == Key::undo) undo_last_grade();
            else if (key == Key::end || key == Key::edit_card) begin_edit(false);
            break;
    }
    render();
}

lv_obj_t* App::label(lv_obj_t* parent, const std::string& content, int x, int y, int width,
                     const lv_font_t* font, std::uint32_t color) const {
    auto* obj = lv_label_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, width);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, content.c_str());
    return obj;
}

lv_obj_t* App::panel(int x, int y, int width, int height, std::uint32_t color) const {
    auto* obj = lv_obj_create(screen_);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 7, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

void App::title(const std::string& name, const std::string& detail) {
    const auto& font = text_font_ ? *text_font_ : lv_font_montserrat_16;
    auto* heading = label(screen_, name, 10, detail.empty() ? 7 : 10, detail.empty() ? 300 : 225,
                          detail.empty() ? &lv_font_montserrat_20 : &font, text);
    lv_obj_set_height(heading, detail.empty() ? 25 : 19);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
    if (!detail.empty()) {
        auto* count = label(screen_, detail, 237, 10, 73, &lv_font_montserrat_14, muted);
        lv_obj_set_style_text_align(count, LV_TEXT_ALIGN_RIGHT, 0);
    }
}

void App::footer(const std::string& text_line) {
    label(screen_, text_line, 10, 150, 302, &lv_font_montserrat_14, muted);
}

lv_obj_t* App::body(const std::string& content, int y, const lv_font_t* font) {
    scroll_ = panel(8, y, 304, 142 - y, surface);
    lv_obj_add_flag(scroll_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(scroll_, lv_color_hex(accent), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(scroll_, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(scroll_, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(scroll_, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(scroll_, 8, 0);
    if (!font) font = text_font_ ? text_font_ : &lv_font_montserrat_16;
    auto* content_label = label(scroll_, content, 10, 6, 280, font, text);
    lv_obj_set_style_text_line_space(content_label, 3, 0);
    return content_label;
}

void App::render_list() {
    day_ = today();
    title("FlashcardZero");
    const int slots = new_remaining();
    const auto budget = static_cast<std::size_t>(slots);
    std::size_t available = 0;
    if (!decks_.empty()) {
        const auto& entry = decks_[selected_];
        if (entry.error.empty()) available = std::min(budget, summarize(entry.deck, entry.state, day_).fresh);
    }
    label(screen_, std::to_string(available) + " new here / " + std::to_string(slots) +
                       (slots == 1 ? " shared slot" : " shared slots"), 10, 32, 230, &lv_font_montserrat_14, muted);
    if (decks_.empty()) {
        body("No decks in ~/decks/.\nPress N for help adding a CSV.", 53);
    } else {
        const auto first = (selected_ / 2) * 2;
        for (std::size_t i = first; i < std::min(first + 2, decks_.size()); ++i) {
            const auto& entry = decks_[i];
            auto* row = panel(8, 53 + 45 * (i - first), 304, 42, i == selected_ ? selection : surface);
            if (i == selected_) {
                lv_obj_set_style_border_color(row, lv_color_hex(accent), 0);
                lv_obj_set_style_border_width(row, 1, 0);
            }
            const bool listen = i == selected_ && has_tone_cards(entry);
            auto* name = label(row, entry.deck.name, 9, 3, listen ? 150 : 282,
                               text_font_ ? text_font_ : &lv_font_montserrat_16, i == selected_ ? accent : text);
            lv_obj_set_height(name, 19);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            if (listen) {
                auto* action = label(row, "P Listen to Morse", 156, 4, 135, &lv_font_montserrat_14, accent);
                lv_obj_set_style_text_align(action, LV_TEXT_ALIGN_RIGHT, 0);
            }
            const auto counts = summarize(entry.deck, entry.state, day_);
            const auto summary = entry.error.empty()
                ? std::to_string(counts.due) + " due / " + std::to_string(counts.fresh) + " unseen / " +
                    std::to_string(entry.deck.cards.size()) + " total"
                : "Open to see deck error";
            label(row, summary, 9, 22, 282, &lv_font_montserrat_14, entry.error.empty() ? muted : danger);
        }
        auto* index = label(screen_, std::to_string(selected_ + 1) + "/" + std::to_string(decks_.size()),
                            240, 32, 70, &lv_font_montserrat_14, muted);
        lv_obj_set_style_text_align(index, LV_TEXT_ALIGN_RIGHT, 0);
    }
    footer("F/X Select   Enter Study   H Help");
}

void App::render_deck_help() {
    const auto actions = deck_actions();
    title("Deck actions", std::to_string(action_index_ + 1) + "/" + std::to_string(actions.size()));
    const auto first = (action_index_ / 4) * 4;
    for (std::size_t i = first; i < std::min(first + 4, actions.size()); ++i) {
        const bool active = i == action_index_;
        auto* row = panel(8, 36 + 26 * (i - first), 304, 24, active ? selection : surface);
        label(row, actions[i].name, 8, 3, 229, &lv_font_montserrat_14, active ? accent : text);
        auto* shortcut = label(row, actions[i].shortcut, 240, 3, 55, &lv_font_montserrat_14, muted);
        lv_obj_set_style_text_align(shortcut, LV_TEXT_ALIGN_RIGHT, 0);
    }
    footer("F/X Select   Enter Choose   Esc Back");
}

void App::render_all_preview() {
    title("Review all");
    std::size_t due = 0;
    std::size_t fresh = 0;
    for (const auto& entry : decks_) {
        if (!entry.error.empty()) continue;
        const auto counts = summarize(entry.deck, entry.state, day_, review_tag_);
        const int allowance = std::max(0, settings_.daily_limit - introduced_today(entry.state, day_));
        due += counts.due;
        fresh += std::min(counts.fresh, static_cast<std::size_t>(allowance));
    }
    body(std::to_string(due) + " due / " + std::to_string(fresh) + " new available\n" +
         (review_tag_.empty() ? std::string("All tags") : "Tag: " + review_tag_) +
         "\nNew-card limit applies per deck.\nUp to " + std::to_string(session_limit) + " actions per session.");
    footer("Enter or R Start   Esc Back");
}

void App::render_review() {
    const auto& entry = decks_[review_deck_];
    const int done = review_session().done();
    const auto counts = summarize(entry.deck, entry.state, day_, review_tag_);
    const int remaining = static_cast<int>(counts.due + std::min(counts.fresh, static_cast<std::size_t>(review_budget())));
    const bool closed = all_decks_ ? done >= session_limit || review_stage_ == ReviewStage::finished
                                   : entry.state.session.closed;
    const int total = closed ? done : all_decks_ ? session_limit : std::min(session_limit, done + std::max(1, remaining));
    title(entry.deck.name, std::to_string(done) + " / " + std::to_string(total));
    auto* progress = lv_bar_create(screen_);
    lv_obj_set_pos(progress, 9, 31);
    lv_obj_set_size(progress, 302, 5);
    lv_obj_set_style_bg_color(progress, lv_color_hex(selection), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress, lv_color_hex(accent), LV_PART_INDICATOR);
    lv_bar_set_range(progress, 0, total);
    lv_bar_set_value(progress, done, LV_ANIM_OFF);
    const bool question = review_stage_ == ReviewStage::question;
    const bool again = review_stage_ == ReviewStage::again_saved;
    const bool finished = review_stage_ == ReviewStage::finished;
    const char* heading = question ? (current_->morse ? "MORSE QUESTION" : "QUESTION")
                                   : again ? "Again saved" : finished ? "Session complete" : "ANSWER";
    label(screen_, heading, 12, 44, 175, &lv_font_montserrat_14, accent);
    auto* actions = label(screen_, undo_card() ? "I Edit   B Undo" : "I Edit", 175, 44, 133,
                          &lv_font_montserrat_14, muted);
    lv_obj_set_style_text_align(actions, LV_TEXT_ALIGN_RIGHT, 0);
    if (question && current_->morse) {
        body(morse_error_.empty() ? "Listen to the Morse tones.\nP plays them again."
                                  : morse_error_ + "\n" + current_->front, 64);
    } else {
        body(question ? current_->front : current_->back, 64,
             study_font_ ? study_font_ : &lv_font_montserrat_20);
    }
    if (finished) footer("Enter Summary   Esc Decks");
    else if (question) footer(std::string(reveal_label(settings_.reveal)) +
                             (current_->morse ? " Reveal   P Play   E Pause" : " Reveal   S Suspend   E Pause"));
    else if (again) footer(closed ? "Space / Enter Summary" : "Space / Enter Next   E Pause");
    else footer("1 Again    2 Hard    3 Good    4 Easy");
}

void App::render_settings() {
    title("Settings");
    const auto row = [&](int index, const std::string& name, const std::string& value) {
        auto* box = panel(8, 36 + index * 35, 304, 32, index == settings_row_ ? selection : surface);
        label(box, name, 10, 8, 161, &lv_font_montserrat_14, text);
        auto* choice = label(box, value, 169, 8, 124, &lv_font_montserrat_14, accent);
        lv_obj_set_style_text_align(choice, LV_TEXT_ALIGN_RIGHT, 0);
    };
    row(0, "New cards per day", "<  " + std::to_string(pending_.daily_limit) + "  >");
    row(1, "Reveal key", "< " + std::string(reveal_label(pending_.reveal)) + " >");
    row(2, "Morse speed", "< " + std::to_string(pending_.morse_wpm) + " WPM >");
    footer("F/X Select   Z/C Adjust   Enter Save");
}

void App::render_tags() {
    title("Choose a review tag");
    const auto first = (tag_index_ / 4) * 4;
    for (auto index = first; index < std::min(first + 4, tags_.size()); ++index) {
        auto* row = panel(8, 36 + 26 * (index - first), 304, 24, index == tag_index_ ? selection : surface);
        auto* name = label(row, tags_[index].empty() ? "All cards" : tags_[index], 7, 2, 288,
                           text_font_ ? text_font_ : &lv_font_montserrat_16, index == tag_index_ ? accent : text);
        lv_obj_set_height(name, 19);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    }
    footer("F/X Select   Enter This deck   R All decks");
}

void App::refresh_stats() {
    try {
        activity_ = summarize_history(disk_->study_history());
        disk_->save_stats(activity_);
        stats_error_.clear();
    } catch (const std::exception& e) {
        stats_error_ = e.what();
    }
}

void App::render_stats() {
    title("Study stats");
    std::array<int, 30> days{};
    std::map<std::string, DeckActivity> recent;
    int total = 0;
    for (const auto& [date, entries] : activity_) {
        const int day_offset = date - (day_ - 29);
        for (const auto& [id, deck] : entries) {
            total += deck.total();
            if (day_offset < 0 || day_offset >= 30) continue;
            days[day_offset] += deck.total();
            auto& aggregate = recent[id];
            aggregate.name = deck.name;
            for (std::size_t i = 0; i < deck.grades.size(); ++i) aggregate.grades[i] += deck.grades[i];
        }
    }
    int streak = 0;
    int cursor = activity_.count(day_) ? day_ : day_ - 1;
    while (activity_.count(cursor--)) ++streak;
    label(screen_, "Streak " + std::to_string(streak) + "   Total reviews " + std::to_string(total),
          10, 33, 300, &lv_font_montserrat_14, text);
    draw_stats_chart(screen_, days, 8, 55, 304, 44);
    label(screen_, "Deck accuracy, last 30 days", 10, 101, 300, &lv_font_montserrat_14, muted);
    std::string rows = stats_error_.empty() ? "" : "Stats save failed\n";
    for (const auto& [id, deck] : recent) {
        const int correct = deck.total() - deck.grades[0];
        rows += std::to_string(100LL * correct / deck.total()) + "%   " + deck.name + '\n';
    }
    if (rows.empty()) rows = "No reviews in the last 30 days";
    else rows.pop_back();
    body(rows, 119);
    lv_obj_set_style_pad_bottom(scroll_, 1, 0);
    footer("F/X Scroll decks   Esc Back");
}

void App::render_editor() {
    constexpr const char* fields[] = {"Front", "Back", "Tags"};
    title(editing_row_ ? "Edit card" : "Add card");
    const std::string field_name = editor_step_ == 2 ? "Tags (optional)" : fields[editor_step_];
    label(screen_, field_name + "   " + std::to_string(editor_step_ + 1) + " / 3",
          10, 37, 163, &lv_font_montserrat_14, accent);
    auto* keys = label(screen_, "Fn+Z/C Cursor", 172, 37, 138, &lv_font_montserrat_14, muted);
    lv_obj_set_style_text_align(keys, LV_TEXT_ALIGN_RIGHT, 0);
    const auto hint = editing_row_ ? "Changed text starts a fresh schedule." : "Separate tags with semicolons.";
    label(screen_, editor_message_.empty() ? hint : editor_message_, 10, 57, 300, &lv_font_montserrat_14,
          editor_message_.empty() ? muted : danger);
    auto preview = editor_fields_[editor_step_];
    preview.insert(editor_cursor_, 1, '|');
    const auto index = std::count_if(preview.begin(), preview.begin() + editor_cursor_, [](char byte) {
        return !utf8_tail(byte);
    });
    auto* content = body(preview, editor_message_.empty() ? 80 : 97);
    lv_obj_update_layout(scroll_);
    lv_point_t position{};
    lv_label_get_letter_pos(content, static_cast<std::uint32_t>(index), &position);
    const int line_height = lv_font_get_line_height(lv_obj_get_style_text_font(content, LV_PART_MAIN));
    lv_obj_scroll_to_y(scroll_, std::max(0, position.y + line_height + 8 - lv_obj_get_height(scroll_)), LV_ANIM_OFF);
    if (editor_step_ == 2) footer("Enter Save   Backspace Erase   Esc Back");
    else footer(editor_step_ == 0 ? "Enter Next   Backsp Erase   Esc Cancel"
                                  : "Enter Next   Backspace Erase   Esc Back");
}

void App::render_help() {
    title("Keyboard help");
    switch (page_) {
        case Page::review:
            body(std::string(reveal_label(settings_.reveal)) + "   Reveal the answer\n"
                 "1 Again  2 Hard  3 Good  4 Easy\nSpace / Enter   Continue after Again\n"
                 "B Undo   S Suspend   I Edit\nD Delete   E Summary   P Morse\nIn summary: E Edit current\nF / X Scroll   Esc Back to decks");
            break;
        case Page::settings:
            body("F / X   Select a setting\nZ / C   Change its value\n"
                 "Enter   Save\nEsc   Cancel");
            break;
        case Page::summary:
            body("Enter   Return to decks\nE / I   Edit the current card\nB   Undo the last grade\nEsc   Go back");
            break;
        default:
            body("F / X   Scroll text\nEsc   Close this help");
            break;
    }
    footer("H or Esc Close");
}

void App::render() {
    if (page_ != Page::review || help_) morse_audio_.stop();
    lv_obj_clean(screen_);
    scroll_ = nullptr;
    lv_obj_remove_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(background), 0);
    if (help_) {
        render_help();
        return;
    }
    switch (page_) {
        case Page::decks:
            render_list();
            break;
        case Page::deck_help:
            render_deck_help();
            break;
        case Page::all_preview:
            render_all_preview();
            break;
        case Page::review:
            render_review();
            break;
        case Page::settings:
            render_settings();
            break;
        case Page::tag_picker:
            render_tags();
            break;
        case Page::stats:
            render_stats();
            break;
        case Page::exported:
            title("Study history exported");
            body(std::to_string(export_count_) + (export_count_ == 1 ? " review saved" : " reviews saved") +
                 "\n~/decks/.stats/export.csv");
            footer("Enter or Esc Back");
            break;
        case Page::editor:
            render_editor();
            break;
        case Page::discard_edit:
            title("Discard changes?");
            body("Your draft has changes.\nPress Esc to keep editing.");
            footer("Y Discard   Esc Keep editing");
            break;
        case Page::delete_card:
            title("Delete card row?");
            body(editor_message_.empty() ? "This removes the CSV row and any reversed card it creates." : editor_message_);
            footer("Y Delete   Esc Cancel");
            break;
        case Page::info:
            title("Add a deck");
            body("Save a UTF-8 CSV in ~/decks/.\nOne front,back[,tags] per line.\n"
                 "From your computer with SSH set up:\nscp deck.csv zero:~/decks/\n"
                 "For Morse by ear: CWTrainerZero, Store code CWTZ.");
            footer("Enter Reload decks    Esc Back");
            break;
        case Page::suspend:
            title("Suspend this card?");
            body("This card will stay out of review. Press U from the deck list to restore it.");
            footer("Y Suspend     Esc Cancel");
            break;
        case Page::restore: {
            const auto& entry = decks_[selected_];
            const auto count = summarize(entry.deck, entry.state, day_).suspended;
            title("Restore suspended", count == 0 ? "" : std::to_string(restoring_ + 1) + " / " + std::to_string(count));
            if (count == 0) {
                body("This deck has no suspended cards.");
                footer("Esc Back");
                break;
            }
            std::size_t index = 0;
            for (const auto& card : entry.deck.cards) {
                const auto saved = entry.state.cards.find(card.id);
                if (saved != entry.state.cards.end() && saved->second.suspended && index++ == restoring_) {
                    body(card.front);
                    break;
                }
            }
            footer("Arrows Select   Enter Restore   Esc Back");
            break;
        }
        case Page::summary: {
            const auto& session = review_session();
            int next_day = -1;
            for (std::size_t i = 0; i < decks_.size(); ++i) {
                if (!all_decks_ && i != review_deck_) continue;
                const auto& entry = decks_[i];
                if (!entry.error.empty()) continue;
                const auto counts = summarize(entry.deck, entry.state, day_, review_tag_);
                const auto budget = all_decks_ ? settings_.daily_limit - introduced_today(entry.state, day_)
                                               : new_remaining();
                int candidate = counts.next_due;
                if (counts.fresh) {
                    const int first = day_ + (budget <= 0 ? 1 : 0);
                    if (candidate < 0 || first < candidate) candidate = first;
                }
                if (candidate >= 0 && (next_day < 0 || candidate < next_day)) next_day = candidate;
            }
            const auto accuracy = session.graded ? std::to_string(100 * session.correct / session.graded) + "%" : "—";
            std::string due = "No reviews scheduled";
            if (next_day >= 0) due = next_day <= day_ ? "Today" : date_string(next_day);
            title(session.closed || !current_ || review_stage_ == ReviewStage::finished ? "Review summary" : "Session paused");
            auto details = "Cards graded    " + std::to_string(session.graded) + "\nAccuracy         " + accuracy +
                           "\nNext due         " + due;
            if (session.suspended) details += "\nSuspended      " + std::to_string(session.suspended);
            body(details);
            footer(undo_card() ? "Enter Decks   Esc Back   B Undo grade" : "Enter Decks   Esc Back");
            break;
        }
        case Page::error:
            title(error_title_);
            body(error_message_);
            footer("Enter Reload    Esc Back");
            break;
    }
}

} // namespace flashcard
