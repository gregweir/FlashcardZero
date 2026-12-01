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
        check(on_screen("0 due / 20 new / 20 total"), "show starter deck counts");
        snapshot(captures, "decks");
        press(app, keyboard, SDLK_DOWN);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("QUESTION"), "open selected deck");
        press(app, keyboard, SDLK_3);
        check(on_screen("QUESTION"), "grading requires a reveal");
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("A (Alfa)"), "reveal the Morse answer");
        snapshot(captures, "review");
        press(app, keyboard, SDLK_3);
        for (int i = 0; i < 9; ++i) {
            press(app, keyboard, SDLK_RETURN);
            press(app, keyboard, SDLK_3);
        }
        check(on_screen("Cards graded    10") && on_screen("100%"), "complete today's ten new cards");
        snapshot(captures, "summary");
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_UP);
        fs::rename(home.path / "decks/morse_characters.csv", home.path / "morse_characters.csv");
        press(app, keyboard, SDLK_n);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("Cards graded    0"), "moving a deck preserves its contribution to the daily limit");
        fs::rename(home.path / "morse_characters.csv", home.path / "decks/morse_characters.csv");
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_F1);
        check(on_screen("New cards per day"), "open settings with F1");
        snapshot(captures, "settings");
        press(app, keyboard, SDLK_RIGHT);
        press(app, keyboard, SDLK_DOWN);
        press(app, keyboard, SDLK_LEFT);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_DOWN);
        press(app, keyboard, SDLK_RETURN);
        press(app, keyboard, SDLK_SPACE);
        check(on_screen("QUESTION"), "honor Enter-only reveal");
        press(app, keyboard, SDLK_RETURN);
        check(on_screen("ANSWER"), "reveal with Enter");
        press(app, keyboard, SDLK_1);
        press(app, keyboard, SDLK_s);
        check(on_screen("Suspend this card?"), "suspension needs confirmation");
        press(app, keyboard, SDLK_ESCAPE);
        check(on_screen("QUESTION"), "cancel suspension");
        press(app, keyboard, SDLK_h);
        check(on_screen("Keyboard help"), "open help");
        press(app, keyboard, SDLK_h);
        press(app, keyboard, SDLK_x);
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
        press(restarted, keyboard, SDLK_x);
        press(restarted, keyboard, SDLK_RETURN);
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
        press(restarted, keyboard, SDLK_q);
        check(!restarted.running(), "quit from error screen");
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
