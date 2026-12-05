#include "app.hpp"
#include "keyboard.hpp"

#include "src/drivers/sdl/lv_sdl_window.h"
#include <SDL.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <signal.h>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

using namespace flashcard;
namespace fs = std::filesystem;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool on_screen(const std::string& text, lv_obj_t* obj = lv_screen_active()) {
    if (lv_obj_check_type(obj, &lv_label_class) && std::string(lv_label_get_text(obj)).find(text) != std::string::npos) {
        return true;
    }
    for (std::uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        if (on_screen(text, lv_obj_get_child(obj, static_cast<int>(i)))) return true;
    }
    return false;
}

bool has_glyph(const std::string& label, std::uint32_t codepoint, lv_obj_t* obj = lv_screen_active()) {
    if (lv_obj_check_type(obj, &lv_label_class) && lv_label_get_text(obj) == label) {
        lv_font_glyph_dsc_t glyph{};
        return lv_font_get_glyph_dsc(lv_obj_get_style_text_font(obj, LV_PART_MAIN), &glyph, codepoint, 0) &&
               !glyph.is_placeholder;
    }
    for (std::uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        if (has_glyph(label, codepoint, lv_obj_get_child(obj, static_cast<int>(i)))) return true;
    }
    return false;
}

void press(App& app, Keyboard& keyboard, SDL_Keycode code) {
    for (auto type : {SDL_KEYDOWN, SDL_KEYUP}) {
        SDL_Event event{};
        event.type = type;
        event.key.keysym.sym = code;
        SDL_PushEvent(&event);
    }
    keyboard.dispatch(app);
    lv_refr_now(nullptr);
}

void type_text(App& app, Keyboard& keyboard, const char* text) {
    SDL_Event event{};
    event.type = SDL_TEXTINPUT;
    SDL_strlcpy(event.text.text, text, sizeof(event.text.text));
    SDL_PushEvent(&event);
    keyboard.dispatch(app);
    lv_refr_now(nullptr);
}

void snapshot(const char* directory, const char* name) {
    if (!directory) return;
    auto* image = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_ARGB8888);
    check(image && image->header.w == 320 && image->header.h == 170, "capture native screen");
    auto* surface = SDL_CreateRGBSurfaceWithFormatFrom(image->data, image->header.w, image->header.h, 32,
                                                       image->header.stride, SDL_PIXELFORMAT_ARGB8888);
    check(surface != nullptr, "create capture surface");
    const auto path = fs::path(directory) / (std::string(name) + ".bmp");
    check(SDL_SaveBMP(surface, path.c_str()) == 0, "save capture");
    SDL_FreeSurface(surface);
    lv_draw_buf_destroy(image);
}

struct TempHome {
    fs::path path;
    TempHome() {
        char pattern[] = "/tmp/flashcardzero-preview-XXXXXX";
        const char* dir = mkdtemp(pattern);
        check(dir != nullptr, "create preview home");
        path = dir;
    }
    ~TempHome() { fs::remove_all(path); }
};

void init_preview() {
    lv_init();
    lv_tick_set_cb(SDL_GetTicks);
    check(lv_sdl_window_create(320, 170) != nullptr, "create SDL preview");
}

void interrupt_after_ten_grades(const fs::path& home) {
    const auto child = fork();
    check(child >= 0, "start interrupted review");
    if (child == 0) {
        init_preview();
        Keyboard keyboard;
        App app(home);
        press(app, keyboard, SDLK_F1);
        press(app, keyboard, SDLK_RIGHT);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_DOWN);
        press(app, keyboard, SDLK_RETURN);
        for (int i = 0; i < 10; ++i) {
            press(app, keyboard, SDLK_SPACE);
            press(app, keyboard, SDLK_3);
        }
        check(on_screen("10 / 20"), "pause before the eleventh answer");
        kill(getpid(), SIGKILL);
        _exit(EXIT_FAILURE);
    }
    int status = 0;
    check(waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL,
          "interrupt review without cleanup");
}

int main(int argc, char** argv) try {
    TempHome home;
    TempHome interrupted;
    const char* captures = argc == 2 ? argv[1] : nullptr;
    interrupt_after_ten_grades(interrupted.path);
    init_preview();
    {
        Keyboard keyboard;
        App recovered(interrupted.path);
        press(recovered, keyboard, SDLK_DOWN);
        press(recovered, keyboard, SDLK_RETURN);
        check(on_screen("10 / 20") && on_screen("-.-"), "reopen the eleventh question after process loss");
    }
    {
        Keyboard keyboard;
        App app(home.path);
        check(on_screen("0 due / 20 unseen / 20 total"), "separate unseen cards from available cards");
        check(on_screen("10 new here / 10 shared slots"), "identify the shared allowance on the deck list");
        check(on_screen("F/X Select") && on_screen("H Help"), "show how to move and find help");
        press(app, keyboard, SDLK_h);
        check(on_screen("Deck actions") && on_screen("Review all"), "help gives a list of available actions");
        snapshot(captures, "deck-actions");
        press(app, keyboard, SDLK_x);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("Review all") && on_screen("0 due / 20 new available"), "start review-all from the menu");
        snapshot(captures, "review-all");
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("H Help"), "cancel the preview before studying");
        press(app, keyboard, SDLK_x);
        check(on_screen("2/2"), "plain X selects the next deck");
        check(on_screen("P Listen to Morse"), "expose the tone exercise on the selected deck");
        snapshot(captures, "decks");
        press(app, keyboard, SDLK_p);
        check(on_screen("MORSE QUESTION"), "listen action starts audio practice directly");
        press(app, keyboard, SDLK_ESCAPE);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("QUESTION"), "open selected deck");
        check(on_screen("I Edit"), "editing has a visible review shortcut");
        press(app, keyboard, SDLK_3);
        check(on_screen("QUESTION"), "grading requires a reveal");
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("A (Alfa)"), "reveal the Morse answer");
        press(app, keyboard, SDLK_3);
        for (int i = 0; i < 9; ++i) {
            press(app, keyboard, SDLK_RETURN);
            press(app, keyboard, SDLK_3);
        }
        check(on_screen("Cards graded    10") && on_screen("100%"), "complete today's ten new cards");
        snapshot(captures, "summary");
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("0 new here / 0 shared slots"), "show when the daily limit is reached");
        press(app, keyboard, SDLK_f);
        check(on_screen("1/2"), "plain F selects the previous deck");
        fs::rename(home.path / "decks/morse_characters.csv", home.path / "morse_characters.csv");
        press(app, keyboard, SDLK_n);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("Cards graded    0"), "moving a deck preserves its contribution to the daily limit");
        fs::rename(home.path / "morse_characters.csv", home.path / "decks/morse_characters.csv");
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_t);
        check(on_screen("New cards per day"), "open settings with plain T");
        snapshot(captures, "settings");
        press(app, keyboard, SDLK_c);
        press(app, keyboard, SDLK_x);
        press(app, keyboard, SDLK_z);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_DOWN);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("QUESTION"), "honor Enter-only reveal");
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("ANSWER"), "reveal with Enter");
        press(app, keyboard, SDLK_1);
        check(on_screen("Again saved") && on_screen("K (Kilo)"), "keep the missed answer visible");
        snapshot(captures, "again");
        press(app, keyboard, SDLK_x);
        check(on_screen("Again saved"), "plain X leaves the review open");
        press(app, keyboard, SDLK_1);
        check(on_screen("1 / 11") && on_screen("K (Kilo)"), "one Again grade per reveal");
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("QUESTION"), "Space continues even with Enter-only reveal");
        press(app, keyboard, SDLK_s);
        check(on_screen("Suspend this card?"), "suspension needs confirmation");
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("QUESTION"), "cancel suspension");
        press(app, keyboard, SDLK_h);
        check(on_screen("Keyboard help"), "open help");
        press(app, keyboard, SDLK_h);
        press(app, keyboard, SDLK_e);
        check(on_screen("Session paused") && on_screen("Cards graded    1"), "save paused session");
    }
    {
        Keyboard keyboard;
        App restarted(home.path);
        press(restarted, keyboard, SDLK_DOWN);
        press(restarted, keyboard, SDLK_RETURN);
        check(on_screen("1 / 11"), "resume session after reopening");
        press(restarted, keyboard, SDLK_s);
        press(restarted, keyboard, SDLK_y);
        press(restarted, keyboard, SDLK_ESCAPE);
        check(on_screen("FlashcardZero"), "Esc returns from review to decks");
        press(restarted, keyboard, SDLK_u);
        check(on_screen("Restore suspended"), "show suspended card after save");
        press(restarted, keyboard, SDLK_RETURN);
        check(on_screen("FlashcardZero"), "restore suspended card");
        press(restarted, keyboard, SDLK_n);
        std::ofstream csv(home.path / "decks/zero_bad.csv", std::ios::binary);
        csv << "caf\xe9,coffee\n";
        csv.close();
        press(restarted, keyboard, SDLK_RETURN);
        press(restarted, keyboard, SDLK_DOWN);
        press(restarted, keyboard, SDLK_RETURN);
        check(on_screen("Save this file as UTF-8 text."), "show encoding error, isolated to its own deck");
        press(restarted, keyboard, SDLK_ESCAPE);
        check(restarted.running() && on_screen("FlashcardZero"), "Esc returns from deck error to decks");
        press(restarted, keyboard, SDLK_ESCAPE);
        check(!restarted.running(), "Esc on deck list exits the app");
    }
    {
        TempHome undo;
        fs::create_directory(undo.path / "decks");
        std::ofstream(undo.path / "decks/undo.csv") << "Question,Test answer\n";
        {
            Keyboard keyboard;
            App app(undo.path);
            press(app, keyboard, SDLK_RETURN);
            press(app, keyboard, SDLK_SPACE);
            press(app, keyboard, SDLK_4);
            check(on_screen("Cards graded    1"), "complete the one-card session");
            press(app, keyboard, SDLK_ESCAPE);
            check(on_screen("Test answer") && app.running(), "Esc from summary returns to the completed card");
            press(app, keyboard, SDLK_4);
            check(on_screen("Test answer"), "completed review keeps the saved card read-only");
        }
        {
            Keyboard keyboard;
            App reopened(undo.path);
            check(on_screen("0 new here / 9 shared slots"), "first grade consumes a slot");
            press(reopened, keyboard, SDLK_RETURN);
            press(reopened, keyboard, SDLK_b);
            check(on_screen("Test answer") && on_screen("0 / 1"), "undo on reopening restores the card for grading");
            press(reopened, keyboard, SDLK_h);
            press(reopened, keyboard, SDLK_ESCAPE);
            check(on_screen("Test answer"), "Esc closes help first");
            press(reopened, keyboard, SDLK_e);
            check(on_screen("Session paused"), "E opens the paused summary");
            press(reopened, keyboard, SDLK_ESCAPE);
            check(on_screen("Test answer"), "Esc from paused summary resumes the review");
            press(reopened, keyboard, SDLK_ESCAPE);
            check(on_screen("1 new here / 10 shared slots"), "undo releases the daily slot");
            press(reopened, keyboard, SDLK_ESCAPE);
            check(!reopened.running(), "leave the app from the deck list");
        }
    }
    {
        TempHome retry;
        fs::create_directory(retry.path / "decks");
        std::ofstream(retry.path / "decks/retry.csv") << "First prompt,First answer\nSecond prompt,Second answer\n";
        Keyboard keyboard;
        App app(retry.path);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_SPACE);
        press(app, keyboard, SDLK_1);
        check(on_screen("First answer") && fs::is_regular_file(retry.path / "decks/.state/retry.json"),
              "save Again before the learner continues");
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("Second prompt"), "continue to another available card");
        press(app, keyboard, SDLK_SPACE);
        press(app, keyboard, SDLK_3);
        check(on_screen("First prompt"), "retry when other cards are done");
        press(app, keyboard, SDLK_SPACE);
        press(app, keyboard, SDLK_1);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("First prompt"), "retry immediately when it is the only card left");
    }
    {
        TempHome mixed;
        fs::create_directory(mixed.path / "decks");
        const auto first = mixed.path / "decks/first.csv";
        const auto second = mixed.path / "decks/second.csv";
        std::ofstream(first) << "# deckname=First deck\nFirst question,First answer,one\n";
        std::ofstream(second) << "# deckname=Second deck\nSecond question,Second answer,two\n";
        std::ofstream(mixed.path / "decks/zzz-empty.csv") << "# deckname=Empty deck\n";
        {
            Keyboard keyboard;
            App app(mixed.path);
            press(app, keyboard, SDLK_x);
            press(app, keyboard, SDLK_x);
            check(on_screen("0 new here / 10 shared slots"), "available new cards follow the highlighted deck");
            press(app, keyboard, SDLK_f);
            press(app, keyboard, SDLK_f);
            press(app, keyboard, SDLK_g);
            check(on_screen("All cards") && on_screen("one") && on_screen("two"), "tag picker shows the union");
            press(app, keyboard, SDLK_x);
            press(app, keyboard, SDLK_x);
            press(app, keyboard, SDLK_r);
            check(on_screen("0 due / 1 new available") && on_screen("Tag: two"), "preview the selected tag only");
            press(app, keyboard, SDLK_ESCAPE);
            check(on_screen("Choose a review tag"), "back from the preview returns to the tag picker");
            press(app, keyboard, SDLK_r);
            press(app, keyboard, SDLK_RETURN);
            check(on_screen("Second question") && !on_screen("First question"), "scope an all-deck review by tag");
            press(app, keyboard, SDLK_ESCAPE);
            press(app, keyboard, SDLK_g);
            press(app, keyboard, SDLK_x);
            press(app, keyboard, SDLK_RETURN);
            check(on_screen("First question"), "scope a single-deck review by tag");
        }
        {
            Keyboard keyboard;
            App app(mixed.path);
            press(app, keyboard, SDLK_r);
            check(on_screen("0 due / 2 new available"), "preview both decks");
            press(app, keyboard, SDLK_RETURN);
            check(on_screen("First deck") && on_screen("First question"), "start a mixed-deck session");
            press(app, keyboard, SDLK_SPACE);
            press(app, keyboard, SDLK_3);
            check(on_screen("Second deck") && on_screen("Second question"), "switch deck within one session");
            press(app, keyboard, SDLK_b);
            check(on_screen("First answer"), "undo goes back to the deck actually graded");
            press(app, keyboard, SDLK_3);
            press(app, keyboard, SDLK_SPACE);
            press(app, keyboard, SDLK_3);
            check(on_screen("Cards graded    2"), "mixed summary includes both decks");
        }
        Storage disk(mixed.path);
        check(disk.load_state(first).cards.size() == 1 && disk.load_state(second).cards.size() == 1,
              "mixed grades use the original per-deck state files");
        check(disk.load_state(first).session.done() == 0 && disk.load_state(second).session.done() == 0,
              "mixed grades leave standalone session counters alone");
        const auto history = disk.study_history();
        check(history.size() == 2 && history[0].deck_name == "First deck" &&
              history[1].deck_name == "Second deck", "history keeps both grades and removes an undone grade");
    }
    {
        TempHome budget;
        const auto a = budget.path / "decks/alpha.csv";
        const auto b = budget.path / "decks/beta.csv";
        {
            Storage disk(budget.path);
            disk.save_settings({3, Reveal::both});
            for (const auto& file : {a, b}) {
                std::ofstream(file) << "A,Answer A\nB,Answer B\nC,Answer C\nD,Answer D\n";
            }
            std::ofstream(b, std::ios::app) << "Due prompt,Due answer\n";
            DeckState state;
            const auto due = parse_deck("beta.csv", "Due prompt,Due answer");
            record_grade(state, due.cards.front(), Grade::good, today() - 1);
            disk.save_state(b, state);
        }
        {
            Keyboard keyboard;
            App app(budget.path);
            press(app, keyboard, SDLK_r);
            check(on_screen("1 due / 6 new available"), "show due and new cards under separate deck allowances");
            press(app, keyboard, SDLK_RETURN);
            check(on_screen("Due prompt"), "scheduled reviews come before new cards in other decks");
            for (int i = 0; i < 7; ++i) {
                press(app, keyboard, SDLK_SPACE);
                press(app, keyboard, SDLK_3);
            }
            check(on_screen("Cards graded    7"), "mixed review respects the separate budgets");
        }
        Storage disk(budget.path);
        check(introduced_today(disk.load_state(a), today()) == 3 &&
              introduced_today(disk.load_state(b), today()) == 3, "each deck uses at most three new slots");
        check(disk.load_state(b).session.graded == 1, "a paused standalone session keeps its original action count");
    }
    {
        TempHome stats;
        fs::create_directory(stats.path / "decks");
        std::ofstream(stats.path / "decks/stats.csv") << "# deckname=Sample deck\n\"Prompt, \"\"quoted\"\"\",Answer\n";
        {
            Keyboard keyboard;
            App app(stats.path);
            press(app, keyboard, SDLK_RETURN);
            press(app, keyboard, SDLK_SPACE);
            press(app, keyboard, SDLK_4);
        }
        std::ofstream(stats.path / ".config/flashcardzero/stats.json") << "{";
        Keyboard keyboard;
        App reopened(stats.path);
        press(reopened, keyboard, SDLK_v);
        check(on_screen("Streak 1   Total reviews 1") && on_screen("100%   Sample deck"), "rebuild stats from saved grades");
        check(fs::is_regular_file(stats.path / ".config/flashcardzero/stats.json"), "write stats projection");
        press(reopened, keyboard, SDLK_ESCAPE);
        press(reopened, keyboard, SDLK_w);
        check(on_screen("1 review saved"), "confirm the exported history");
        std::ifstream export_file(stats.path / "decks/.stats/export.csv");
        const std::string text((std::istreambuf_iterator<char>(export_file)), std::istreambuf_iterator<char>());
        check(text == "date,deck,front,grade\n" + date_string(today()) +
                      ",\"Sample deck\",\"Prompt, \"\"quoted\"\"\",4\n", "quote exported fronts correctly");
        const auto state_file = stats.path / "decks/.state/stats.json";
        std::ifstream progress(state_file);
        std::string broken((std::istreambuf_iterator<char>(progress)), std::istreambuf_iterator<char>());
        const auto grade = broken.find("\"grade\": 4");
        check(grade != std::string::npos, "test history contains grade");
        broken[grade + 9] = '5';
        std::ofstream(state_file) << broken;
        press(reopened, keyboard, SDLK_ESCAPE);
        press(reopened, keyboard, SDLK_w);
        check(on_screen("Export error"), "reject a partial export when a history file is damaged");
        std::ifstream previous(stats.path / "decks/.stats/export.csv");
        check(std::string((std::istreambuf_iterator<char>(previous)), std::istreambuf_iterator<char>()) == text,
              "preserve previous export on error");
    }
    if (captures) {
        TempHome samples;
        {
            Storage disk(samples.path);
            const auto day = today();
            const auto seed = [&](const std::string& name, const std::string& file, int offset) {
                DeckState state;
                for (int i = 29; i >= 0; --i) {
                    const int grades = i % (4 + offset) == 3 ? 0 : (i * (offset + 3) % 7) + offset;
                    for (int j = 0; j < grades; ++j) {
                        state.history.push_back({day - i, file, name, "Example", j % 5 == 4 ? Grade::again : Grade::good,
                                                 ++state.review_sequence});
                    }
                }
                disk.save_state(samples.path / "decks" / file, state);
            };
            seed("Morse Characters", "morse.csv", 2);
            seed("Master your Cardputer", "basics.csv", 1);
        }
        Keyboard keyboard;
        App app(samples.path);
        press(app, keyboard, SDLK_v);
        snapshot(captures, "stats");
    }
    {
        TempHome editing;
        fs::create_directory(editing.path / "decks");
        const auto file = editing.path / "decks/edit.csv";
        std::ofstream(file, std::ios::binary) << "\xef\xbb\xbf# deckname=Editable\r\n# keep this\r\nOld front,Old answer,tag\r\n";
        Keyboard keyboard;
        App app(editing.path);
        press(app, keyboard, SDLK_a);
        check(on_screen("Add card") && on_screen("Front"), "open add from deck list");
        type_text(app, keyboard, "Aé");
        press(app, keyboard, SDLK_LEFT);
        type_text(app, keyboard, "d");
        check(on_screen("Ad|é"), "insert without splitting a UTF-8 character");
        press(app, keyboard, SDLK_c);
        type_text(app, keyboard, "c");
        check(on_screen("Adc|é"), "typing c does not move the cursor");
        press(app, keyboard, SDLK_RIGHT);
        check(on_screen("Adcé|"), "right moves past a whole UTF-8 character");
        press(app, keyboard, SDLK_BACKSPACE);
        check(on_screen("Adc|"), "backspace erases the whole character before the cursor");
        type_text(app, keyboard, "é");
        press(app, keyboard, SDLK_LEFT);
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("Discard changes?"), "leaving a changed editor asks before discarding");
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("Adc|é"), "back from confirmation preserves the draft");
        press(app, keyboard, SDLK_ESCAPE);
        press(app, keyboard, SDLK_y);
        check(on_screen("FlashcardZero") && on_screen("1 total"), "discard does not save the draft");
        press(app, keyboard, SDLK_a);
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("H Help"), "leave an untouched editor without a discard prompt");
        press(app, keyboard, SDLK_a);
        type_text(app, keyboard, "Added, front");
        snapshot(captures, "editor");
        press(app, keyboard, SDLK_RETURN);
        type_text(app, keyboard, "Added \"answer\"");
        press(app, keyboard, SDLK_RETURN);
        type_text(app, keyboard, "tag;other");
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("2 total"), "add card through all three text steps");
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_e);
        check(on_screen("Session paused"), "E still opens the summary");
        press(app, keyboard, SDLK_e);
        check(on_screen("Changed text starts a fresh schedule"), "second E edits with a schedule warning");
        press(app, keyboard, SDLK_BACKSPACE);
        type_text(app, keyboard, "t!");
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("Old front!"), "edit the original card");
        press(app, keyboard, SDLK_d);
        check(on_screen("Delete card row?"), "deletion needs confirmation");
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("Old front!"), "cancel deletion");
        press(app, keyboard, SDLK_d);
        press(app, keyboard, SDLK_y);
        check(on_screen("Added, front"), "delete only the reviewed CSV row");
        std::ifstream saved(file, std::ios::binary);
        const std::string csv((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
        check(csv == "\xef\xbb\xbf# deckname=Editable\r\n# keep this\r\n\"Added, front\",\"Added \"\"answer\"\"\",tag;other\r\n",
              "editor preserves comments and writes standard CSV quotes");
    }
    {
        TempHome morse;
        fs::create_directory(morse.path / "decks");
        std::ofstream(morse.path / "decks/audio.csv") << "# deckname=Audio # type=morse\nE,Letter Echo\n";
        Keyboard keyboard;
        App app(morse.path);
        press(app, keyboard, SDLK_RETURN);
        app.update();
        check(on_screen("MORSE QUESTION") && on_screen("Listen to the Morse tones"), "Morse prompts play on entry");
        snapshot(captures, "review");
        press(app, keyboard, SDLK_p);
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("Letter Echo"), "Morse reveal uses the normal key");
        press(app, keyboard, SDLK_3);
        check(on_screen("Cards graded    1"), "Morse uses the ordinary scheduler");
    }
    {
        TempHome multilingual;
        fs::create_directory(multilingual.path / "decks");
        std::ofstream(multilingual.path / "decks/language.csv") << "あ,日本語\n";
        Keyboard keyboard;
        App app(multilingual.path);
        press(app, keyboard, SDLK_RETURN);
        check(has_glyph("あ", 0x3042), "draw a hiragana question glyph");
        press(app, keyboard, SDLK_SPACE);
        check(has_glyph("日本語", 0x65e5), "draw a CJK answer glyph");
    }
    lv_deinit();
    return EXIT_SUCCESS;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
}
