#pragma once

#include <string_view>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>

#include "layout.h"

namespace ui::common
{
    inline constexpr int   animation_ease       = iam_ease_out_quad;
    inline constexpr float expansion_duration   = 0.28f;
    inline constexpr float interaction_duration = 0.12f;

    constexpr ImGuiID animation_channel_id(std::string_view channel)
    {
        return string_id(channel);
    }

    void   begin_animation_frame();
    void   clear_animation_state();
    void   collect_animation_state();
    double animation_time();
    float  animate(ImGuiID id, const char* channel, float target, float duration = 0.2f, float initial = 0.0f);
    void   reset_animation(ImGuiID id, const char* channel, float value);
    void   reset_color_animation(ImGuiID id, const char* channel, ImU32 value);
    float  slide_progress(ImGuiID id, bool is_open, bool is_mounting = false, float duration = expansion_duration);
    ImVec4 animate_color(ImGuiID id, const char* channel, ImVec4 target, ImVec4 initial, float duration = 0.2f);
    ImU32  animate_color(ImGuiID id, const char* channel, ImU32 target, ImU32 initial, float duration = 0.2f);
}
