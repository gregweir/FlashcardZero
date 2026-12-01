// Morse timing model adapted from CWTrainerZero (MIT).
// SPDX-FileCopyrightText: 2026 CWTrainerZero contributors
// SPDX-License-Identifier: MIT
#include "morse_audio.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>
#include <unistd.h>
#include <utility>

#if FCZ_DESKTOP
#include <SDL_audio.h>
#else
#include <dlfcn.h>
#endif

namespace flashcard {
namespace {

constexpr int sample_rate = 48000;
constexpr int tone_hz = 600;
constexpr int character_wpm = 18;
constexpr std::size_t max_text_bytes = 64;
constexpr std::size_t edge_padding = sample_rate / 20;
constexpr std::size_t ramp_samples = sample_rate / 250;
constexpr double pi = 3.14159265358979323846;
constexpr double amplitude = 6553.0;
constexpr char unavailable[] = "Morse audio unavailable";

constexpr std::array<std::string_view, 26> letters{
    ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--",
    "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.."};
constexpr std::array<std::string_view, 10> digits{
    "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."};

std::string_view morse_code(char character) {
    if (character >= 'a' && character <= 'z') return letters[character - 'a'];
    if (character >= 'A' && character <= 'Z') return letters[character - 'A'];
    if (character >= '0' && character <= '9') return digits[character - '0'];
    switch (character) {
    case '.': return ".-.-.-";
    case ',': return "--..--";
    case '?': return "..--..";
    case '/': return "-..-.";
    default: return {};
    }
}

struct MorseCharacter {
    std::string_view code;
    bool starts_word = false;
};

std::vector<std::int16_t> render_characters(const MorseCharacter* characters, std::size_t count,
                                          int effective_wpm) {
    if (count == 0) return {};

    // CWTrainerZero uses 18 character WPM and adjusts only the Farnsworth gaps.
    constexpr double dit = 1.2 * sample_rate / character_wpm;
    const auto wpm = std::clamp(effective_wpm, 5, character_wpm);
    const double gap = (60.0 * sample_rate / wpm - 31 * dit) / 19;

    static const auto wave = [] {
        std::array<double, sample_rate / tone_hz> values{};
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = amplitude * std::sin(2 * pi * i / values.size());
        }
        return values;
    }();
    static const auto envelope = [] {
        std::array<double, ramp_samples + 1> values{};
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = (1 - std::cos(pi * i / ramp_samples)) / 2;
        }
        return values;
    }();

    // Keep only the tone positions and round cumulative time so gaps do not drift.
    std::array<std::pair<std::size_t, std::size_t>, max_text_bytes * 6> tones;
    std::size_t tone_count = 0;
    double cursor = edge_padding;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& character = characters[i];
        if (i > 0) cursor += (character.starts_word ? 7 : 3) * gap;
        for (std::size_t j = 0; j < character.code.size(); ++j) {
            if (j > 0) cursor += dit;
            const auto start = static_cast<std::size_t>(std::lround(cursor));
            cursor += (character.code[j] == '-' ? 3 : 1) * dit;
            const auto end = static_cast<std::size_t>(std::lround(cursor));
            tones[tone_count++] = {start, end - start};
        }
    }

    std::vector<std::int16_t> pcm(static_cast<std::size_t>(std::lround(cursor)) + edge_padding);
    for (std::size_t i = 0; i < tone_count; ++i) {
        const auto [start, length] = tones[i];
        for (std::size_t j = 0; j < length; ++j) {
            const auto edge = std::min({j, length - 1 - j, ramp_samples});
            pcm[start + j] = static_cast<std::int16_t>(std::lround(wave[j % wave.size()] * envelope[edge]));
        }
    }
    return pcm;
}

std::string local_pulse_server() {
    const char* environment = std::getenv("XDG_RUNTIME_DIR");
    const std::string_view runtime = environment ? environment : "";
    // Pulse accepts a list of servers. Keep this a single absolute Unix socket.
    if (!runtime.empty() && runtime.front() == '/' && runtime.find_first_of(" \t\r\n\v\f") == runtime.npos) {
        return "unix:" + std::string(runtime) + "/pulse/native";
    }
    return "unix:/run/user/" + std::to_string(getuid()) + "/pulse/native";
}

} // namespace

std::vector<std::int16_t> render_morse_pcm(std::string_view text, int effective_wpm) {
    if (text.size() > max_text_bytes) return {};
    std::array<MorseCharacter, max_text_bytes> characters;
    std::size_t count = 0;
    bool starts_word = false;
    for (const char character : text) {
        if (character == ' ') {
            starts_word = true;
            continue;
        }
        const auto code = morse_code(character);
        if (code.empty()) return {};
        characters[count++] = {code, starts_word};
        starts_word = false;
    }
    return render_characters(characters.data(), count, effective_wpm);
}

#if FCZ_DESKTOP

struct MorseAudio::Output {
    SDL_AudioDeviceID device = 0;
    bool local_pulse_configured = false;
    std::optional<std::string> previous_pulse_server;

    ~Output() { close(); }

    void close() {
        if (device) {
            SDL_CloseAudioDevice(std::exchange(device, 0));
            SDL_AudioQuit();
        }
        if (local_pulse_configured) {
            if (previous_pulse_server) setenv("PULSE_SERVER", previous_pulse_server->c_str(), 1);
            else unsetenv("PULSE_SERVER");
            local_pulse_configured = false;
            previous_pulse_server.reset();
        }
    }

    bool open(std::string& error) {
        if (device) return true;
        const char* driver = std::getenv("SDL_AUDIODRIVER");
        const bool dummy = driver && std::string_view(driver) == "dummy";
        const bool opened = dummy ? open_driver("dummy") :
                            open_driver("pipewire") || (configure_local_pulse() && open_driver("pulseaudio"));
        if (!opened) {
            error = unavailable;
            close();
        }
        return opened;
    }

    bool open_driver(const char* driver) {
        if (SDL_AudioInit(driver) < 0) return false;
        SDL_AudioSpec format{};
        format.freq = sample_rate;
        format.format = AUDIO_S16SYS;
        format.channels = 1;
        format.samples = 512;
        device = SDL_OpenAudioDevice(nullptr, 0, &format, nullptr, 0);
        if (!device) SDL_AudioQuit();
        return device != 0;
    }

    bool configure_local_pulse() {
        if (const char* server = std::getenv("PULSE_SERVER")) previous_pulse_server = server;
        // SDL initializes PulseAudio with the default server. Constrain that
        // default to the local session for as long as SDL may open a stream.
        local_pulse_configured = setenv("PULSE_SERVER", local_pulse_server().c_str(), 1) == 0;
        return local_pulse_configured;
    }

    bool play(const std::vector<std::int16_t>& pcm, std::string& error) {
        if (!open(error)) return false;
        if (SDL_QueueAudio(device, pcm.data(), pcm.size() * sizeof(pcm.front())) < 0) {
            error = unavailable;
            close();
            return false;
        }
        SDL_PauseAudioDevice(device, 0);
        return true;
    }

    void stop() {
        if (device) {
            SDL_PauseAudioDevice(device, 1);
            SDL_ClearQueuedAudio(device);
        }
    }

    void update(std::string&) {}
};

#else

namespace {

// Minimal libpulse playback ABI, loaded at runtime because the BSP supplies
// libpulse.so.0 but does not provide the development headers.
struct pa_mainloop;
struct pa_mainloop_api;
struct pa_context;
struct pa_spawn_api;
struct pa_stream;
struct pa_channel_map;
struct pa_cvolume;
struct pa_operation;
struct pa_sample_spec { int format; std::uint32_t rate; std::uint8_t channels; };
struct pa_buffer_attr { std::uint32_t maxlength, tlength, prebuf, minreq, fragsize; };
using StreamDone = void (*)(pa_stream*, int, void*);

constexpr int pulse_context_ready = 4;
constexpr int pulse_context_failed = 5;
constexpr int pulse_stream_ready = 2;
constexpr int pulse_stream_failed = 3;
constexpr int pulse_no_autospawn = 0x0001;
constexpr int pulse_adjust_latency = 0x2000;
constexpr int pulse_s16le = 3;
constexpr int pulse_seek_relative = 0;

struct PulseApi {
    void* library = nullptr;
    pa_mainloop* (*pa_mainloop_new)() = nullptr;
    void (*pa_mainloop_free)(pa_mainloop*) = nullptr;
    pa_mainloop_api* (*pa_mainloop_get_api)(pa_mainloop*) = nullptr;
    int (*pa_mainloop_iterate)(pa_mainloop*, int, int*) = nullptr;
    pa_context* (*pa_context_new)(pa_mainloop_api*, const char*) = nullptr;
    void (*pa_context_unref)(pa_context*) = nullptr;
    int (*pa_context_connect)(pa_context*, const char*, int, const pa_spawn_api*) = nullptr;
    void (*pa_context_disconnect)(pa_context*) = nullptr;
    int (*pa_context_get_state)(const pa_context*) = nullptr;
    pa_stream* (*pa_stream_new)(pa_context*, const char*, const pa_sample_spec*, const pa_channel_map*) = nullptr;
    void (*pa_stream_unref)(pa_stream*) = nullptr;
    int (*pa_stream_connect_playback)(pa_stream*, const char*, const pa_buffer_attr*, int,
                                      const pa_cvolume*, pa_stream*) = nullptr;
    int (*pa_stream_get_state)(const pa_stream*) = nullptr;
    std::size_t (*pa_stream_writable_size)(const pa_stream*) = nullptr;
    int (*pa_stream_write)(pa_stream*, const void*, std::size_t, void (*)(void*), std::int64_t, int) = nullptr;
    pa_operation* (*pa_stream_drain)(pa_stream*, StreamDone, void*) = nullptr;
    void (*pa_operation_cancel)(pa_operation*) = nullptr;
    void (*pa_operation_unref)(pa_operation*) = nullptr;

    ~PulseApi() { if (library) dlclose(library); }

    template<typename Function>
    bool resolve(Function& function, const char* name) {
        function = reinterpret_cast<Function>(dlsym(library, name));
        return function != nullptr;
    }

    bool load() {
        if (library) return true;
        library = dlopen("libpulse.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!library) return false;
#define FCZ_PULSE_SYMBOL(function) resolve(function, #function)
        const bool ready =
            FCZ_PULSE_SYMBOL(pa_mainloop_new) && FCZ_PULSE_SYMBOL(pa_mainloop_free) &&
            FCZ_PULSE_SYMBOL(pa_mainloop_get_api) && FCZ_PULSE_SYMBOL(pa_mainloop_iterate) &&
            FCZ_PULSE_SYMBOL(pa_context_new) && FCZ_PULSE_SYMBOL(pa_context_unref) &&
            FCZ_PULSE_SYMBOL(pa_context_connect) && FCZ_PULSE_SYMBOL(pa_context_disconnect) &&
            FCZ_PULSE_SYMBOL(pa_context_get_state) &&
            FCZ_PULSE_SYMBOL(pa_stream_new) && FCZ_PULSE_SYMBOL(pa_stream_unref) &&
            FCZ_PULSE_SYMBOL(pa_stream_connect_playback) && FCZ_PULSE_SYMBOL(pa_stream_get_state) &&
            FCZ_PULSE_SYMBOL(pa_stream_writable_size) &&
            FCZ_PULSE_SYMBOL(pa_stream_write) && FCZ_PULSE_SYMBOL(pa_stream_drain) &&
            FCZ_PULSE_SYMBOL(pa_operation_cancel) && FCZ_PULSE_SYMBOL(pa_operation_unref);
#undef FCZ_PULSE_SYMBOL
        if (!ready) {
            dlclose(library);
            library = nullptr;
        }
        return ready;
    }
};

} // namespace

struct MorseAudio::Output {
    PulseApi api;
    pa_mainloop* loop = nullptr;
    pa_context* context = nullptr;
    pa_stream* stream = nullptr;
    pa_operation* drain = nullptr;
    std::vector<std::int16_t> pcm;
    std::size_t sent = 0;
    int drained = 0;

    ~Output() { stop(); }

    bool open() {
        if (!api.load()) return false;
        loop = api.pa_mainloop_new();
        if (!loop) return false;
        context = api.pa_context_new(api.pa_mainloop_get_api(loop), "FlashcardZero");
        const auto server = local_pulse_server();
        if (!context || api.pa_context_connect(context, server.c_str(), pulse_no_autospawn, nullptr) < 0) {
            stop();
            return false;
        }
        return true;
    }

    bool play(std::vector<std::int16_t> samples, std::string& error) {
        if (!open()) {
            error = unavailable;
            return false;
        }
        pcm = std::move(samples);
        return true;
    }

    void stop() {
        if (drain) {
            api.pa_operation_cancel(drain);
            api.pa_operation_unref(drain);
            drain = nullptr;
        }
        // Disconnecting the context also cancels a stream that is still opening.
        if (context) api.pa_context_disconnect(context);
        if (stream) api.pa_stream_unref(std::exchange(stream, nullptr));
        if (context) api.pa_context_unref(std::exchange(context, nullptr));
        if (loop) api.pa_mainloop_free(std::exchange(loop, nullptr));
        pcm.clear();
        sent = 0;
        drained = 0;
    }

    bool open_stream() {
        constexpr pa_sample_spec format{pulse_s16le, sample_rate, 1};
        constexpr auto default_buffer = std::numeric_limits<std::uint32_t>::max();
        constexpr auto bytes_per_ms = sample_rate * sizeof(std::int16_t) / 1000;
        constexpr pa_buffer_attr buffer{80 * bytes_per_ms, 50 * bytes_per_ms, default_buffer,
                                        10 * bytes_per_ms, default_buffer};
        stream = api.pa_stream_new(context, "Morse practice", &format, nullptr);
        return stream && api.pa_stream_connect_playback(stream, nullptr, &buffer, pulse_adjust_latency,
                                                        nullptr, nullptr) >= 0;
    }

    static void drain_done(pa_stream*, int success, void* userdata) {
        static_cast<Output*>(userdata)->drained = success ? 1 : -1;
    }

    bool write_ready() {
        constexpr auto frame_bytes = sizeof(std::int16_t);
        const auto writable = api.pa_stream_writable_size(stream);
        if (writable == std::numeric_limits<std::size_t>::max()) return false;
        const auto frames = std::min(writable / frame_bytes, pcm.size() - sent);
        if (frames && api.pa_stream_write(stream, pcm.data() + sent, frames * frame_bytes,
                                          nullptr, 0, pulse_seek_relative) < 0) return false;
        sent += frames;
        if (sent != pcm.size()) return true;
        drain = api.pa_stream_drain(stream, drain_done, this);
        return drain != nullptr;
    }

    void update(std::string& error) {
        if (!context) return;
        const auto iterations = api.pa_mainloop_iterate(loop, 0, nullptr);
        const auto state = api.pa_context_get_state(context);
        if (iterations < 0 || state >= pulse_context_failed) {
            error = unavailable;
            stop();
            return;
        }
        if (pcm.empty() || state != pulse_context_ready) return;
        if (!stream && !open_stream()) {
            error = unavailable;
            stop();
            return;
        }
        const auto status = api.pa_stream_get_state(stream);
        if (status >= pulse_stream_failed || drained < 0 ||
            (status == pulse_stream_ready && !drain && !write_ready())) {
            error = unavailable;
            stop();
        } else if (drained > 0) {
            stop();
        }
    }
};

#endif

MorseAudio::MorseAudio() = default;
MorseAudio::~MorseAudio() = default;

bool MorseAudio::play(std::string_view text, int effective_wpm) {
    return play_pcm(render_morse_pcm(text, effective_wpm));
}

bool MorseAudio::play_pattern(std::string_view pattern, int effective_wpm) {
    if (pattern.empty() || pattern.size() > 6 || pattern.find_first_not_of(".-") != pattern.npos) return play_pcm({});
    const MorseCharacter character{pattern};
    return play_pcm(render_characters(&character, 1, effective_wpm));
}

bool MorseAudio::play_pcm(std::vector<std::int16_t> pcm) {
    stop();
    if (pcm.empty()) {
        error_ = "Unsupported Morse text";
        return false;
    }
    if (!output_) output_ = std::make_unique<Output>();
    return output_->play(std::move(pcm), error_);
}

void MorseAudio::stop() {
    if (output_) output_->stop();
    error_.clear();
}

void MorseAudio::update() {
    if (output_) output_->update(error_);
}

std::string MorseAudio::error() const { return error_; }

} // namespace flashcard
