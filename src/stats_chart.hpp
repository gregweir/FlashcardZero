#pragma once

#include "lvgl.h"

#include <array>

namespace flashcard {

// Read-only 30-day activity chart. The first value is the oldest day.
void draw_stats_chart(lv_obj_t* parent, const std::array<int, 30>& daily,
                      int x, int y, int width, int height);

} // namespace flashcard
