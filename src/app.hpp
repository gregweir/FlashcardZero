#pragma once

#include "storage.hpp"
#include "morse_audio.hpp"
#include "lvgl.h"

#include <memory>

namespace flashcard {

enum class Key {
    none, up, down, left, right, enter, space, back, home, help, settings,
    info, quit, suspend, end, restore, undo, review_due, tags, stats, add_card, edit_card, delete_card,
    erase_text, play_morse, export_history, yes, again, hard, good, easy
};

class App {
public:
    explicit App(const std::filesystem::path& home);
    ~App();

    void key(Key key);
    void update();
    void text_input(std::string_view text);
    bool accepts_text() const;
    bool running() const { return running_; }

private:
    enum class Page { decks, deck_help, all_preview, review, summary, settings, info, suspend, restore, tag_picker,
                      stats, editor, discard_edit, delete_card, exported, error };
    enum class ReviewStage { question, answer, again_saved, finished };
    struct DeckAction {
        Key key;
        const char* name;
        const char* shortcut;
    };

    void refresh_decks();
    void render();
    void go_back();
    void recover_error();
    void deck_key(Key key);
    void deck_help_key(Key key);
    std::vector<DeckAction> deck_actions() const;
    void open_deck();
    void preview_all_decks();
    void open_all_decks();
    void open_tags();
    void tag_key(Key key);
    const Card* next_mixed_card();
    int review_budget() const;
    const Session& review_session() const;
    void show_card(const Card* card);
    void continue_review(const Card* next);
    void review_key(Key key);
    void change_settings(Key key);
    void restore_key(Key key);
    void save_review(DeckState state, bool keep_answer = false);
    const Card* undo_card() const;
    void undo_last_grade();
    void error(std::string title, std::string message);
    int new_remaining(const DeckState* replacement = nullptr) const;

    lv_obj_t* label(lv_obj_t* parent, const std::string& text, int x, int y, int width,
                    const lv_font_t* font, std::uint32_t color) const;
    lv_obj_t* panel(int x, int y, int width, int height, std::uint32_t color) const;
    void title(const std::string& name, const std::string& detail = {});
    void footer(const std::string& text);
    lv_obj_t* body(const std::string& text, int y = 42, const lv_font_t* font = nullptr);
    void render_list();
    void render_deck_help();
    void render_all_preview();
    void render_review();
    void render_settings();
    void render_tags();
    void refresh_stats();
    void render_stats();
    void begin_edit(bool append);
    void editor_key(Key key);
    void save_edit(bool remove);
    void render_editor();
    void play_morse();
    void render_help();

    lv_obj_t* screen_ = nullptr;
    lv_obj_t* scroll_ = nullptr;
    lv_font_t* study_font_ = nullptr;
    lv_font_t* text_font_ = nullptr;
    lv_font_t* study_fallback_ = nullptr;
    lv_font_t* text_fallback_ = nullptr;
    std::filesystem::path home_;
    std::unique_ptr<Storage> disk_;
    std::vector<DeckEntry> decks_;
    std::map<int, int> unlisted_introductions_;
    Settings settings_;
    Settings pending_;
    std::string settings_error_;
    std::string error_title_;
    std::string error_message_;
    StudyActivity activity_;
    std::string stats_error_;
    Page page_ = Page::decks;
    Page error_return_ = Page::decks;
    std::size_t selected_ = 0;
    std::size_t action_index_ = 0;
    Page preview_return_ = Page::decks;
    std::size_t review_deck_ = 0;
    bool all_decks_ = false;
    Session mixed_session_;
    Session mixed_before_grade_;
    std::optional<std::size_t> mixed_undo_;
    std::string review_tag_;
    std::vector<std::string> tags_;
    std::size_t tag_index_ = 0;
    std::size_t restoring_ = 0;
    int settings_row_ = 0;
    int day_;
    const Card* current_ = nullptr;
    bool running_ = true;
    ReviewStage review_stage_ = ReviewStage::question;
    bool help_ = false;
    Page editor_return_ = Page::decks;
    std::size_t editing_deck_ = 0;
    std::size_t editor_step_ = 0;
    std::size_t editor_cursor_ = 0;
    std::optional<std::size_t> editing_row_;
    std::array<std::string, 3> editor_fields_;
    std::array<std::string, 3> original_fields_;
    std::string editor_message_;
    MorseAudio morse_audio_;
    std::string morse_error_;
    std::size_t export_count_ = 0;
};

} // namespace flashcard
