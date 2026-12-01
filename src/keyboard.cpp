// Device input discovery adapted from the CardputerZero Template (MIT).
// SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
// SPDX-FileCopyrightText: 2026 Greg Weir
// SPDX-License-Identifier: MIT
#include "keyboard.hpp"

#include <vector>

#if FCZ_DESKTOP
#include <SDL.h>
#include <mutex>
#else
#include <array>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace flashcard {
namespace {
#if FCZ_DESKTOP
Key desktop_key(SDL_Keycode key) {
    switch (key) {
        case SDLK_UP: case SDLK_f: return Key::up;
        case SDLK_DOWN: case SDLK_x: return Key::down;
        case SDLK_LEFT: case SDLK_z: return Key::left;
        case SDLK_RIGHT: case SDLK_c: return Key::right;
        case SDLK_RETURN: case SDLK_KP_ENTER: return Key::enter;
        case SDLK_SPACE: return Key::space;
        case SDLK_ESCAPE: return Key::back;
        case SDLK_h: case SDLK_HELP: return Key::help;
        case SDLK_F1: case SDLK_t: return Key::settings;
        case SDLK_n: return Key::info;
        case SDLK_q: return Key::quit;
        case SDLK_s: return Key::suspend;
        case SDLK_e: return Key::end;
        case SDLK_u: return Key::restore;
        case SDLK_b: return Key::undo;
        case SDLK_r: return Key::review_due;
        case SDLK_g: return Key::tags;
        case SDLK_v: return Key::stats;
        case SDLK_y: return Key::yes;
        case SDLK_1: case SDLK_KP_1: return Key::again;
        case SDLK_2: case SDLK_KP_2: return Key::hard;
        case SDLK_3: case SDLK_KP_3: return Key::good;
        case SDLK_4: case SDLK_KP_4: return Key::easy;
        default: return Key::none;
    }
}
#else
Key device_key(unsigned code) {
    switch (code) {
        case KEY_UP: case KEY_F: return Key::up;
        case KEY_DOWN: case KEY_X: return Key::down;
        case KEY_LEFT: case KEY_Z: return Key::left;
        case KEY_RIGHT: case KEY_C: return Key::right;
        case KEY_ENTER: case KEY_KPENTER: return Key::enter;
        case KEY_SPACE: return Key::space;
        case KEY_ESC: return Key::back;
        case KEY_HELP: case KEY_H: return Key::help;
        case KEY_F1: case KEY_T: return Key::settings;
        case KEY_N: return Key::info;
        case KEY_Q: return Key::quit;
        case KEY_S: return Key::suspend;
        case KEY_E: return Key::end;
        case KEY_U: return Key::restore;
        case KEY_B: return Key::undo;
        case KEY_R: return Key::review_due;
        case KEY_G: return Key::tags;
        case KEY_V: return Key::stats;
        case KEY_Y: return Key::yes;
        case KEY_1: case KEY_KP1: return Key::again;
        case KEY_2: case KEY_KP2: return Key::hard;
        case KEY_3: case KEY_KP3: return Key::good;
        case KEY_4: case KEY_KP4: return Key::easy;
        default: return Key::none;
    }
}
#endif
} // namespace

class Keyboard::Input {
public:
    Input() {
#if FCZ_DESKTOP
        SDL_SetEventFilter(filter, this);
#else
        if (const std::string configured = APP_KEY_INPUT_DEVICE; !configured.empty()) {
            add(configured);
            return;
        }
        std::error_code error;
        std::filesystem::directory_iterator dir("/dev/input", error), end;
        for (; !error && dir != end; dir.increment(error)) {
            if (dir->path().filename().string().rfind("event", 0) == 0) add(dir->path());
        }
#endif
    }

    ~Input() {
#if FCZ_DESKTOP
        SDL_SetEventFilter(nullptr, nullptr);
#else
        for (int fd : devices_) close(fd);
#endif
    }

    bool available() const {
#if FCZ_DESKTOP
        return true;
#else
        return !devices_.empty();
#endif
    }

    void dispatch(App& app) {
#if FCZ_DESKTOP
        std::vector<Key> pending;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending.swap(events_);
        }
        for (const auto key : pending) {
            app.key(key);
            if (!app.running()) return;
        }
#else
        for (int fd : devices_) {
            input_event event{};
            while (read(fd, &event, sizeof(event)) == sizeof(event)) {
                if (event.type == EV_KEY && event.value == 1) app.key(device_key(event.code));
                if (!app.running()) return;
            }
        }
#endif
    }

private:
#if FCZ_DESKTOP
    static int filter(void* context, SDL_Event* sdl) {
        auto& input = *static_cast<Input*>(context);
        std::lock_guard<std::mutex> lock(input.mutex_);
        if (sdl->type == SDL_KEYDOWN || sdl->type == SDL_KEYUP) {
            if (sdl->type == SDL_KEYDOWN && !sdl->key.repeat) input.events_.push_back(desktop_key(sdl->key.keysym.sym));
            return 0;
        }
        if (sdl->type == SDL_QUIT ||
            (sdl->type == SDL_WINDOWEVENT && sdl->window.event == SDL_WINDOWEVENT_CLOSE)) {
            input.events_.push_back(Key::home);
            return 0;
        }
        return 1;
    }
    std::vector<Key> events_;
    std::mutex mutex_;
#else
    void add(const std::filesystem::path& path) {
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return;
        constexpr unsigned bits = 8 * sizeof(unsigned long);
        std::array<unsigned long, KEY_MAX / bits + 1> keys{};
        const auto has = [&](unsigned key) { return keys[key / bits] & (1UL << (key % bits)); };
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys.data()) >= 0 &&
            ((has(KEY_ENTER) && has(KEY_SPACE) && has(KEY_Q)) || (has(KEY_HELP) && has(KEY_F1)))) {
            devices_.push_back(fd);
        } else {
            close(fd);
        }
    }
    std::vector<int> devices_;
#endif
};

Keyboard::Keyboard() : input_(std::make_unique<Input>()) {}
Keyboard::~Keyboard() = default;
void Keyboard::dispatch(App& app) { input_->dispatch(app); }
bool Keyboard::available() const { return input_->available(); }

} // namespace flashcard
