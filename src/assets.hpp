#pragma once

#include <cstdint>
#include <string_view>

namespace flashcard::assets {

extern const std::string_view morse_deck;
extern const std::string_view basics_deck;
extern "C" {
extern const unsigned char fcz_study_font[];
extern const std::uint32_t fcz_study_font_size;
extern const unsigned char fcz_cjk_font[];
extern const std::uint32_t fcz_cjk_font_size;
}

} // namespace flashcard::assets
