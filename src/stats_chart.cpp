#include "stats_chart.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace flashcard {

void draw_stats_chart(lv_obj_t* parent, const std::array<int, 30>& daily,
                      int x, int y, int width, int height) {
    if (width <= 0 || height <= 0) return;

    auto* chart = lv_chart_create(parent);
    lv_obj_remove_style_all(chart);
    lv_obj_remove_flag(chart, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_set_pos(chart, x, y);
    lv_obj_set_size(chart, width, height);
    lv_obj_set_style_bg_color(chart, lv_color_hex(0x212B30), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_hex(0x506167), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_column(chart, width >= 120 ? 3 : 0, LV_PART_MAIN);

    lv_chart_set_type(chart, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(chart, daily.size());
    lv_chart_set_div_line_count(chart, 3, 0);
    const int peak = std::max(1, *std::max_element(daily.begin(), daily.end()));
    // LVGL multiplies each series value by the chart height in 32 bits.
    const int axis_max = std::min(peak, std::numeric_limits<std::int32_t>::max() / height);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, axis_max);

    auto* series = lv_chart_add_series(chart, lv_color_hex(0xFFBE70), LV_CHART_AXIS_PRIMARY_Y);
    std::array<std::int32_t, 30> values{};
    std::transform(daily.begin(), daily.end(), values.begin(), [peak, axis_max](int count) {
        return static_cast<std::int64_t>(std::max(0, count)) * axis_max / peak;
    });
    lv_chart_set_series_values(chart, series, values.data(), values.size());
}

} // namespace flashcard
