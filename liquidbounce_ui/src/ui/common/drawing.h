#pragma once

#include <string>
#include <string_view>

#include <imgui/imgui.h>

#include "style.h"
#include "ui/catalog.h"

namespace ui::common
{
    float       text_width(std::string_view text);
    float       text_width(ImFont* font, float font_size, std::string_view text);
    std::string ellipsize(std::string_view text, float maximum_width);
    std::string ellipsize(ImFont* font, float font_size, std::string_view text, float maximum_width);
    void        draw_text(ImVec2 position, std::string_view text, ImU32 color = common::text, float maximum_width = 0.0f, bool is_bold = false);
    void        draw_shadow(ImDrawList& draw_list, ImVec2 minimum, ImVec2 maximum, ImU32 color, float rounding, float radius = 10.0f, float opacity = 1.0f);
    void        draw_icon(ImDrawList& draw_list, icon_id icon, ImVec2 center, float size, ImU32 tint, float angle = 0.0f);
}
