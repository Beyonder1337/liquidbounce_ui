#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/color.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/state_cache.h"
#include "../common/style.h"
#include "../widgets/text_input.h"
#include "renderers.h"
#include "ui/catalog.h"

namespace ui::settings
{
    namespace
    {
        struct picker_state
        {
            float         m_hue             = 0;
            float         m_saturation      = 0;
            float         m_brightness      = 0;
            float         m_alpha           = 1;
            std::uint32_t m_last_value      = 0;
            bool          m_is_initialized  = false;
            int           m_last_seen_frame = -1;
        };

        struct hex_state
        {
            std::string m_text            = {};
            bool        m_is_active       = false;
            int         m_last_seen_frame = -1;
        };

        std::unordered_map<ImGuiID, picker_state> g_picker_states = {};
        std::unordered_map<ImGuiID, hex_state>    g_hex_states    = {};

        void draw_checkerboard(ImVec2 minimum, ImVec2 maximum, float cell_size)
        {
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            int         row       = 0;
            for (float y = minimum.y; y < maximum.y; y += cell_size, ++row)
            {
                int column = 0;
                for (float x = minimum.x; x < maximum.x; x += cell_size, ++column)
                {
                    const ImU32 color = (row + column) % 2 == 0 ? IM_COL32(128, 128, 128, 255) : common::text;
                    draw_list.AddRectFilled({x, y}, {std::min(x + cell_size, maximum.x), std::min(y + cell_size, maximum.y)}, common::with_alpha(color));
                }
            }
        }

        bool vertical_control(const char* id, ImVec2 position, float height, float& value, bool is_opacity)
        {
            ImGui::SetCursorScreenPos({position.x - ui::common::scaled(5), position.y});
            ImGui::InvisibleButton(id, {ui::common::scaled(18), height});
            float next = value;
            if (ui::common::is_content_visible() && !ImGui::GetIO().AppFocusLost && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                next = std::clamp((ImGui::GetIO().MousePos.y - position.y) / height, 0.0f, 1.0f);
            }
            if (is_opacity && next != value)
            {
                next = std::round(next * 100) / 100;
            }
            const bool is_changed = next != value;
            value                 = next;
            return is_changed;
        }

        void color_picker(ImGuiID animation_id, std::uint32_t& value)
        {
            picker_state& state     = g_picker_states[animation_id];
            state.m_last_seen_frame = ImGui::GetFrameCount();
            if (!state.m_is_initialized || state.m_last_value != value)
            {
                const ImVec4 rgba = ImGui::ColorConvertU32ToFloat4(ui::common::argb_to_imgui_color(value));
                ImGui::ColorConvertRGBtoHSV(rgba.x, rgba.y, rgba.z, state.m_hue, state.m_saturation, state.m_brightness);
                state.m_alpha          = rgba.w;
                state.m_last_value     = value;
                state.m_is_initialized = true;
                ui::common::reset_animation(animation_id, "hue_position", state.m_hue);
                ui::common::reset_animation(animation_id, "saturation_position", state.m_saturation);
                ui::common::reset_animation(animation_id, "brightness_position", state.m_brightness);
                ui::common::reset_animation(animation_id, "alpha_position", state.m_alpha);
            }
            ui::common::space(8);
            const ImVec2 start         = ImGui::GetCursorScreenPos();
            const float  width         = ImGui::GetContentRegionAvail().x;
            const float  height        = ui::common::scaled(8 * ui::common::body_size);
            const float  bar_width     = ui::common::scaled(8);
            const float  gap           = ui::common::scaled(0.75f * ui::common::body_size);
            const float  palette_width = std::max(1.0f, width - 2 * (gap + bar_width));
            const ImVec2 hue_start     = {start.x + palette_width + gap, start.y};
            const ImVec2 alpha_start   = {hue_start.x + bar_width + gap, start.y};
            ImGui::InvisibleButton("saturation_brightness", {palette_width, height});
            const float previous_saturation = state.m_saturation;
            const float previous_brightness = state.m_brightness;
            if (ui::common::is_content_visible() && !ImGui::GetIO().AppFocusLost && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                state.m_saturation = std::clamp((ImGui::GetIO().MousePos.x - start.x) / palette_width, 0.0f, 1.0f);
                state.m_brightness = 1 - std::clamp((ImGui::GetIO().MousePos.y - start.y) / height, 0.0f, 1.0f);
            }
            bool is_changed         = state.m_saturation != previous_saturation || state.m_brightness != previous_brightness;
            is_changed             |= vertical_control("hue", hue_start, height, state.m_hue, false);
            is_changed             |= vertical_control("alpha", alpha_start, height, state.m_alpha, true);
            const float hue         = ui::common::animate(animation_id, "hue_position", state.m_hue, ui::common::interaction_duration, state.m_hue);
            const float saturation  = ui::common::animate(animation_id, "saturation_position", state.m_saturation, ui::common::interaction_duration, state.m_saturation);
            const float brightness  = ui::common::animate(animation_id, "brightness_position", state.m_brightness, ui::common::interaction_duration, state.m_brightness);
            const float alpha       = ui::common::animate(animation_id, "alpha_position", state.m_alpha, ui::common::interaction_duration, state.m_alpha);
            float       red         = 0;
            float       green       = 0;
            float       blue        = 0;
            ImGui::ColorConvertHSVtoRGB(hue, saturation, brightness, red, green, blue);
            const ImU32 selected  = ImGui::GetColorU32({red, green, blue, alpha});
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            const auto  ring      = [&](ImVec2 center, ImU32 fill)
            {
                draw_list.AddCircleFilled(center, ui::common::scaled(7), fill);
                draw_list.AddCircle(center, ui::common::scaled(8), common::with_alpha(common::text), 0, ui::common::scaled(2));
            };
            ImGui::ColorConvertHSVtoRGB(hue, 1, 1, red, green, blue);
            const ImU32 hue_color = ImGui::GetColorU32({red, green, blue, 1});
            const ImU32 white     = ImGui::GetColorU32({1, 1, 1, 1});
            draw_list.AddRectFilledMultiColor(start, {start.x + palette_width, start.y + height}, white, hue_color, hue_color, white);
            const ImU32 black = ImGui::GetColorU32({0, 0, 0, 1});
            draw_list.AddRectFilledMultiColor(start, {start.x + palette_width, start.y + height}, 0, 0, black, black);
            ring({start.x + palette_width * saturation, start.y + height * (1 - brightness)}, selected);
            for (int index = 0; index < 6; ++index)
            {
                ImGui::ColorConvertHSVtoRGB(static_cast<float>(index) / 6, 1, 1, red, green, blue);
                const ImU32 top = ImGui::GetColorU32({red, green, blue, 1});
                ImGui::ColorConvertHSVtoRGB(static_cast<float>(index + 1) / 6, 1, 1, red, green, blue);
                const ImU32 bottom = ImGui::GetColorU32({red, green, blue, 1});
                draw_list.AddRectFilledMultiColor({hue_start.x, start.y + height * index / 6}, {hue_start.x + bar_width, start.y + height * (index + 1) / 6}, top, top, bottom, bottom);
            }
            ImGui::ColorConvertHSVtoRGB(hue, 1, 1, red, green, blue);
            ring({hue_start.x + bar_width * 0.5f, start.y + height * hue}, ImGui::GetColorU32({red, green, blue, 1}));
            draw_checkerboard(alpha_start, {alpha_start.x + bar_width, start.y + height}, bar_width * 0.5f);
            draw_list.AddRectFilledMultiColor(alpha_start, {alpha_start.x + bar_width, start.y + height}, 0, 0, common::with_alpha(IM_COL32(0, 0, 0, 255)), common::with_alpha(IM_COL32(0, 0, 0, 255)));
            ring({alpha_start.x + bar_width * 0.5f, start.y + height * alpha}, ImGui::GetColorU32({0, 0, 0, alpha}));
            if (is_changed)
            {
                ImGui::ColorConvertHSVtoRGB(state.m_hue, state.m_saturation, state.m_brightness, red, green, blue);
                const auto byte = [](float channel)
                {
                    return static_cast<std::uint32_t>(std::clamp(channel * 255, 0.0f, 255.0f));
                };
                value              = (byte(state.m_alpha) << 24) | (byte(red) << 16) | (byte(green) << 8) | byte(blue);
                state.m_last_value = value;
            }
            ui::common::finish_row(start, width, height + ui::common::scaled(2));
        }
    }

    void render_color(ui::color_setting& value)
    {
        const ImGuiID picker_id = ImGui::GetID("hsv");
        hex_state&    state     = g_hex_states[ImGui::GetID("hex")];
        if (!value.m_is_mounted)
        {
            state = {};
            g_picker_states.erase(picker_id);
            ui::common::reset_animation(ImGui::GetID("picker"), "reveal", value.m_is_expanded ? 1.0f : 0.0f);
        }
        state.m_last_seen_frame = ImGui::GetFrameCount();
        if (!state.m_is_active)
        {
            state.m_text = ui::common::color_to_hex(value.m_value);
        }
        const ImVec2 start        = ImGui::GetCursorScreenPos();
        const float  width        = ImGui::GetContentRegionAvail().x;
        const float  button_width = ui::common::scaled(30);
        const float  input_width  = ui::common::scaled(70);
        const float  left         = start.x + width - button_width - ui::common::scaled(15) - input_width;
        ui::common::draw_text(start, value.m_name, common::text, std::max(1.0f, left - start.x - ui::common::scaled(5)));
        const float indent = std::max(0.0f, input_width - ui::common::text_width(state.m_text) - ui::common::scaled(1));
        if (indent > 0)
        {
            ImGui::SetCursorScreenPos({left, start.y});
            if (ImGui::InvisibleButton("hex_padding", {indent, ui::common::scaled(ui::common::body_size)}))
            {
                ImGui::SetKeyboardFocusHere();
            }
        }
        ImGui::SetCursorScreenPos({left + indent, start.y});
        if (widgets::text_input("hex", state.m_text, "", input_width - indent, true))
        {
            ui::common::parse_color(state.m_text, value.m_value);
        }
        state.m_is_active   = ImGui::IsItemActive();
        const ImVec2 button = {start.x + width - button_width, start.y - ui::common::scaled(2)};
        ImGui::SetCursorScreenPos(button);
        if (ImGui::InvisibleButton("color", {button_width, ui::common::scaled(18)}))
        {
            value.m_is_expanded = !value.m_is_expanded;
        }
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        draw_list.AddRectFilled(button, {button.x + button_width, button.y + ui::common::scaled(18)}, common::with_alpha(ui::common::argb_to_imgui_color(value.m_value)), ui::common::scaled(3));
        draw_list.AddRect(button, {button.x + button_width, button.y + ui::common::scaled(18)}, common::with_alpha(common::accent), ui::common::scaled(3));
        ui::common::finish_row(start, width, ui::common::scaled(18));
        const ui::common::reveal_block block = ui::common::begin_reveal("picker", value.m_is_expanded, width, ui::common::scaled(ui::common::body_size * 8 + 10), ui::common::expansion_duration);
        if (block.m_is_visible)
        {
            ui::common::content_scope visibility = ui::common::content_scope(value.m_is_expanded);
            color_picker(picker_id, value.m_value);
        }
        ui::common::end_reveal(block);
    }

    void clear_color_renderer_state()
    {
        g_picker_states.clear();
        g_hex_states.clear();
    }

    void collect_color_renderer_state()
    {
        ui::common::collect_unused_states(g_picker_states);
        ui::common::collect_unused_states(g_hex_states);
    }
}
