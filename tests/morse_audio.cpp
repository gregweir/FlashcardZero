#include "morse_audio.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace flashcard;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() try {
    const auto a = render_morse_pcm("A");
    check(a.size() == 20800, "A has a dit, an element gap, a dah, and edge silence");
    check(std::all_of(a.begin() + 5600, a.begin() + 8800, [](auto sample) { return sample == 0; }),
          "the intra-character gap is silent and lasts one dit");
    check(a[2399] == 0 && a[2400] == 0 && a[5599] == 0 && a[18400] == 0,
          "tones fade in and out within their allotted intervals");
    check(a[2900] > 6000 && a[2940] < -6000 && a[2980] == a[2900],
          "the 48 kHz waveform repeats every 80 samples at 600 Hz");
    check(render_morse_pcm("ee").size() == 25853, "15 WPM expands the inter-character gap");
    check(render_morse_pcm("E E").size() == 45389, "15 WPM expands the word gap");
    check(render_morse_pcm("EE", 18).size() == 20800, "18 WPM uses the standard three-dit letter gap");
    check(render_morse_pcm("  E  ") == render_morse_pcm("E"), "outer whitespace adds no Morse symbols");
    check(render_morse_pcm("5").size() == 33600 && render_morse_pcm("0").size() == 65600,
          "digit patterns contain five tones with the right lengths");
    check(render_morse_pcm(".,?/").size() == 253558, "built-in punctuation maps to its Morse symbols");
    check(render_morse_pcm(" ").empty() && render_morse_pcm("AB#CD").empty(),
          "empty or unsupported text reports failure without partial audio");

    MorseAudio player;
    check(!player.play_pattern(".-x") && !player.error().empty(), "malformed dot/dash input fails clearly");
    check(player.play("a1") && player.error().empty(), "SDL queues a playable mixed Morse clip");
    player.stop();
    player.update();
    check(player.play_pattern("..--.."), "the player can replay a raw Morse pattern after stopping");
    player.stop();
    return EXIT_SUCCESS;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
}
