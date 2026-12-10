#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/style.h"
#include "components.h"
#include "ui/context.h"

namespace ui::hud
{
    namespace
    {
        struct key_definition
        {
            const char* m_label        = "";
            ImGuiKey    m_key          = ImGuiKey_None;
            int         m_mouse_button = -1;
            ImVec2      m_offset       = {};
            float       m_width        = 0;
        };

        constexpr float hud_height           = 215.0f;
        constexpr float pressed_inset        = 25.0f;
        constexpr float animation_duration   = 0.2f;
        constexpr int   corner_segment_count = 8;
        constexpr int   outline_point_count  = 4 * (corner_segment_count + 1);
        constexpr float key_height           = 50.0f;
        constexpr float hud_font_size        = 14.0f;
        constexpr float corner_rounding      = 5.0f;
        constexpr ImU32 background_color     = IM_COL32(0, 0, 0, 173);

        constexpr std::array key_definitions = std::to_array<key_definition>({
            {    "W",     ImGuiKey_W,                     -1,      {55, 0},    50},
            {    "A",     ImGuiKey_A,                     -1,      {0, 55},    50},
            {    "S",     ImGuiKey_S,                     -1,     {55, 55},    50},
            {    "D",     ImGuiKey_D,                     -1,    {110, 55},    50},
            {"Space", ImGuiKey_Space,                     -1,     {0, 110},   160},
            {  "LMB",  ImGuiKey_None,  ImGuiMouseButton_Left,     {0, 165}, 77.5f},
            {  "RMB",  ImGuiKey_None, ImGuiMouseButton_Right, {82.5f, 165}, 77.5f},
        });

        ImGuiID                                   animation_id       = 0;
        bool                                      is_initialized     = false;
        std::array<float, key_definitions.size()> insets             = {};
        float                                     keystrokes_opacity = 0;

        bool is_held(const key_definition& key)
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.AppFocusLost)
            {
                return false;
            }
            return key.m_key != ImGuiKey_None ? io.KeysData[key.m_key - ImGuiKey_NamedKey_BEGIN].Down : io.MouseDown[key.m_mouse_button];
        }

        std::array<ImVec2, outline_point_count> rounded_outline(ImVec2 start, ImVec2 end, float rounding)
        {
            rounding                                        = std::clamp(rounding, 0.0f, std::min(end.x - start.x, end.y - start.y) * 0.5f);
            const std::array                        centers = std::to_array<ImVec2>({
                {start.x + rounding, start.y + rounding},
                {  end.x - rounding, start.y + rounding},
                {  end.x - rounding,   end.y - rounding},
                {start.x + rounding,   end.y - rounding}
            });
            std::array<ImVec2, outline_point_count> result  = {};
            for (int corner = 0; corner < 4; ++corner)
            {
                for (int segment = 0; segment <= corner_segment_count; ++segment)
                {
                    const float angle                                     = (2 + corner + static_cast<float>(segment) / corner_segment_count) * std::numbers::pi_v<float> * 0.5f;
                    result[corner * (corner_segment_count + 1) + segment] = {centers[corner].x + std::cos(angle) * rounding, centers[corner].y + std::sin(angle) * rounding};
                }
            }
            return result;
        }

        void draw_inset_fill(ImDrawList& draw_list, ImVec2 start, ImVec2 end, float thickness, float opacity)
        {
            if (thickness <= 0.0f)
            {
                return;
            }
            const float rounding  = ui::common::scaled(corner_rounding);
            const ImU32 color     = common::with_alpha(common::accent, opacity);
            const float remaining = std::min(end.x - start.x, end.y - start.y) - 2 * thickness;
            if (remaining <= 0.0f)
            {
                draw_list.AddRectFilled(start, end, color, rounding);
                return;
            }
            const ImVec2                                  inner_start    = {start.x + thickness, start.y + thickness};
            const ImVec2                                  inner_end      = {end.x - thickness, end.y - thickness};
            const float                                   inner_rounding = std::max(0.0f, rounding - thickness);
            const float                                   outer_fringe   = draw_list.Flags & ImDrawFlags_AAFill ? std::min(1.0f, thickness * 0.5f) * 0.5f : 0.0f;
            const float                                   inner_fringe   = std::min(outer_fringe, remaining * 0.25f);
            const std::array<ImVec2, outline_point_count> outer_fade     = rounded_outline({start.x - outer_fringe, start.y - outer_fringe}, {end.x + outer_fringe, end.y + outer_fringe}, rounding + outer_fringe);
            const std::array<ImVec2, outline_point_count> outer          = rounded_outline({start.x + outer_fringe, start.y + outer_fringe}, {end.x - outer_fringe, end.y - outer_fringe}, std::max(0.0f, rounding - outer_fringe));
            const std::array<ImVec2, outline_point_count> inner          = rounded_outline({inner_start.x - inner_fringe, inner_start.y - inner_fringe}, {inner_end.x + inner_fringe, inner_end.y + inner_fringe}, inner_rounding + inner_fringe);
            const std::array<ImVec2, outline_point_count> inner_fade     = rounded_outline({inner_start.x + inner_fringe, inner_start.y + inner_fringe}, {inner_end.x - inner_fringe, inner_end.y - inner_fringe}, std::max(0.0f, inner_rounding - inner_fringe));
            const ImU32                                   transparent    = color & ~IM_COL32_A_MASK;
            const ImVec2                                  uv             = ImGui::GetFontTexUvWhitePixel();
            draw_list.PrimReserve(outline_point_count * 18, outline_point_count * 4);
            const unsigned int vertex_base = draw_list._VtxCurrentIdx;
            for (int point = 0; point < outline_point_count; ++point)
            {
                draw_list.PrimWriteVtx(outer_fade[point], uv, transparent);
                draw_list.PrimWriteVtx(outer[point], uv, color);
                draw_list.PrimWriteVtx(inner[point], uv, color);
                draw_list.PrimWriteVtx(inner_fade[point], uv, transparent);
            }
            for (int point = 0; point < outline_point_count; ++point)
            {
                const unsigned int current = vertex_base + point * 4;
                const unsigned int next    = vertex_base + ((point + 1) % outline_point_count) * 4;
                for (unsigned int band = 0; band < 3; ++band)
                {
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(current + band));
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(next + band));
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(next + band + 1));
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(current + band));
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(next + band + 1));
                    draw_list.PrimWriteIdx(static_cast<ImDrawIdx>(current + band + 1));
                }
            }
        }

        void draw_key(ImDrawList& draw_list, const key_definition& key, ImVec2 origin, float inset, float opacity)
        {
            const ImVec2 start = {origin.x + ui::common::scaled(key.m_offset.x), origin.y + ui::common::scaled(key.m_offset.y)};
            const ImVec2 size  = ui::common::scaled(key.m_width, key_height);
            const ImVec2 end   = {start.x + size.x, start.y + size.y};
            draw_list.PushClipRect(start, end, true);
            draw_list.AddRectFilled(start, end, common::with_alpha(background_color, opacity), ui::common::scaled(corner_rounding));
            draw_inset_fill(draw_list, start, end, ui::common::scaled(inset), opacity);
            ImFont*      font      = ui::get_context().get_font(font_weight::medium);
            const float  font_size = ui::common::scaled(hud_font_size);
            const ImVec2 text_size = font->CalcTextSizeA(font_size, std::numeric_limits<float>::max(), 0, key.m_label);
            draw_list.AddText(font, font_size, {start.x + (size.x - text_size.x) * 0.5f, start.y + (size.y - text_size.y) * 0.5f}, common::with_alpha(common::text, opacity), key.m_label);
            draw_list.PopClipRect();
        }
    }

    void init_keystrokes()
    {
        if (animation_id != 0)
        {
            ui::common::reset_animation(animation_id, "hud_visibility", 0);
        }
        is_initialized = false;
    }

    ImVec2 prepare_keystrokes(bool is_visible)
    {
        ImGui::PushID("keystrokes");
        animation_id = ImGui::GetID("hud");
        if (!is_initialized)
        {
            ui::common::reset_animation(animation_id, "hud_visibility", 0);
        }
        keystrokes_opacity = ui::common::animate(animation_id, "hud_visibility", is_visible ? 1.0f : 0.0f, animation_duration);
        for (std::size_t index = 0; index < key_definitions.size(); ++index)
        {
            const key_definition& key = key_definitions[index];
            const ImGuiID         id  = ImGui::GetID(key.m_label);
            if (!is_initialized)
            {
                ui::common::reset_animation(id, "inset", 0);
            }
            insets[index] = ui::common::animate(id, "inset", is_held(key) ? pressed_inset : 0.0f, animation_duration);
        }
        ImGui::PopID();
        is_initialized = true;
        return {160, hud_height};
    }

    void render_keystrokes(ImVec2 origin, ImDrawList& draw_list)
    {
        if (keystrokes_opacity <= 0)
        {
            return;
        }
        origin.y += ui::common::scaled(30) * (1 - keystrokes_opacity);
        for (std::size_t index = 0; index < key_definitions.size(); ++index)
        {
            draw_key(draw_list, key_definitions[index], origin, insets[index], keystrokes_opacity);
        }
    }
}
