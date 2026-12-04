#pragma once

#include <type_traits>

#include <imgui/imgui.h>

namespace ui::common
{
    inline constexpr ImU32 accent                          = IM_COL32(70, 119, 255, 255);
    inline constexpr ImU32 accent_hover                    = IM_COL32(57, 98, 209, 255);
    inline constexpr ImU32 text                            = IM_COL32(255, 255, 255, 255);
    inline constexpr ImU32 text_dimmed                     = IM_COL32(211, 211, 211, 255);
    inline constexpr ImU32 error                           = IM_COL32(252, 65, 48, 255);
    inline constexpr ImU32 panel_header                    = IM_COL32(0, 0, 0, 230);
    inline constexpr ImU32 panel_body                      = IM_COL32(0, 0, 0, 204);
    inline constexpr ImU32 settings_background             = IM_COL32(0, 0, 0, 128);
    inline constexpr ImU32 module_hover                    = IM_COL32(0, 0, 0, 217);
    inline constexpr ImU32 input_background                = IM_COL32(0, 0, 0, 92);
    inline constexpr ImU32 dropdown_background             = IM_COL32(0, 0, 0, 255);
    inline constexpr ImU32 chip_background                 = IM_COL32(0, 0, 0, 77);
    inline constexpr ImU32 chip_selected                   = IM_COL32(70, 119, 255, 31);
    inline constexpr ImU32 chip_error                      = IM_COL32(252, 65, 48, 26);
    inline constexpr ImU32 switch_track                    = IM_COL32(115, 115, 115, 255);
    inline constexpr ImU32 switch_active                   = IM_COL32(28, 48, 102, 255);
    inline constexpr ImU32 slider_track                    = IM_COL32(51, 51, 51, 255);
    inline constexpr ImU32 scrollbar                       = accent;
    inline constexpr ImU32 array_list_background           = IM_COL32(0, 0, 0, 173);
    inline constexpr ImU32 array_list_tag                  = IM_COL32(170, 170, 170, 255);
    inline constexpr ImU32 grid                            = IM_COL32(128, 128, 128, 64);
    inline constexpr ImU32 tab_background                  = IM_COL32(0, 0, 0, 217);
    inline constexpr ImU32 tab_hover                       = IM_COL32(0, 0, 0, 179);
    inline constexpr ImU32 hud_editor_zone_border          = IM_COL32(255, 255, 255, 38);
    inline constexpr ImU32 hud_editor_zone_background      = IM_COL32(255, 255, 255, 8);
    inline constexpr ImU32 hud_editor_zone_active          = IM_COL32(70, 119, 255, 46);
    inline constexpr ImU32 hud_editor_component_background = IM_COL32(70, 119, 255, 77);
    inline constexpr ImU32 hud_editor_magnetic_reference   = IM_COL32(70, 119, 255, 140);
    inline constexpr float panel_width                     = 250.0f;
    inline constexpr float header_height                   = 42.0f;
    inline constexpr float module_height                   = 34.0f;
    inline constexpr float max_panel_height                = 545.0f;
    inline constexpr float panel_grid_size                 = 10.0f;
    inline constexpr float body_size                       = 16.0f;
    inline constexpr float title_size                      = 18.0f;
    inline constexpr float setting_height                  = body_size + 2.0f;
    inline constexpr float expand_icon_size                = 12.0f;

    inline ImU32 with_alpha(ImU32 value, float opacity = 1.0f)
    {
        return ImGui::GetColorU32(value, opacity);
    }

    float scaled(float value);
    void  apply_style();

    template <typename value_type>
        requires std::is_arithmetic_v<value_type>
    inline float scaled(value_type value)
    {
        return scaled(static_cast<float>(value));
    }

    template <typename x_type, typename y_type>
        requires(std::is_arithmetic_v<x_type> && std::is_arithmetic_v<y_type>)
    inline ImVec2 scaled(x_type x, y_type y)
    {
        return {scaled(x), scaled(y)};
    }
}
