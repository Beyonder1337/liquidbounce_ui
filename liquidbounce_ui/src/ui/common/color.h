#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <imgui/imgui.h>

namespace ui::common
{
    ImU32       argb_to_imgui_color(std::uint32_t color);
    std::string color_to_hex(std::uint32_t color);
    bool        parse_color(std::string_view text, std::uint32_t& color);
}
