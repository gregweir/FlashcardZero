#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace flashcard {

// Mono, signed 16-bit audio at 48 kHz. An empty result means the text is unsupported.
std::vector<std::int16_t> render_morse_pcm(std::string_view text, int effective_wpm = 15);

class MorseAudio {
public:
    MorseAudio();
    ~MorseAudio();

    bool play(std::string_view text, int effective_wpm = 15);
    bool play_pattern(std::string_view pattern, int effective_wpm = 15);
    void stop();
    // Service asynchronous device playback from the UI loop.
    void update();
    std::string error() const;

private:
    struct Output;
    bool play_pcm(std::vector<std::int16_t> pcm);

    std::unique_ptr<Output> output_;
    std::string error_;
};

} // namespace flashcard
