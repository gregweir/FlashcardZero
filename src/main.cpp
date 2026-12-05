// Display setup adapted from the CardputerZero Template (MIT).
// SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
// SPDX-FileCopyrightText: 2026 Greg Weir
// SPDX-License-Identifier: MIT
#include "app.hpp"
#include "keyboard.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

#if FCZ_DESKTOP
#include "src/drivers/sdl/lv_sdl_window.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif

namespace {

std::uint32_t ticks() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now() - start).count());
}

lv_display_t* open_display() {
#if FCZ_DESKTOP
    auto* display = lv_sdl_window_create(320, 170);
    if (display) {
        lv_sdl_window_set_title(display, "FlashcardZero");
        lv_sdl_window_set_zoom(display, 2);
        lv_sdl_window_set_resizeable(display, false);
    }
#else
    auto* display = lv_linux_fbdev_create();
    if (display && lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }
#endif
    return display;
}

} // namespace

int main() {
    lv_init();
    lv_tick_set_cb(ticks);
    if (!open_display()) {
        std::cerr << "FlashcardZero: could not open the display.\n";
        lv_deinit();
        return EXIT_FAILURE;
    }
    int result = EXIT_SUCCESS;
    {
        flashcard::Keyboard keyboard;
        if (keyboard.available()) {
            const char* home = std::getenv("HOME");
            flashcard::App app(home ? home : "");
            while (app.running()) {
                lv_timer_handler();
                keyboard.dispatch(app);
                app.update();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        } else {
            std::cerr << "FlashcardZero: could not open an evdev keyboard.\n";
            result = EXIT_FAILURE;
        }
    }
    lv_deinit();
    return result;
}
