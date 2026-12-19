#include "animation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>

#include "state_cache.h"

namespace ui::common
{
    namespace
    {
        template <typename value_type>
        struct tween_state
        {
            value_type m_from            = {};
            value_type m_target          = {};
            float      m_duration        = 0;
            double     m_started_at      = 0;
            int        m_last_seen_frame = -1;
        };

        using slide_state = tween_state<float>;

        std::unordered_map<std::uint64_t, tween_state<float>>  float_states           = {};
        std::unordered_map<std::uint64_t, tween_state<ImVec4>> color_states           = {};
        std::unordered_map<ImGuiID, slide_state>               slide_states           = {};
        double                                                 current_animation_time = 0;
        const ImGuiContext*                                    animation_context      = nullptr;
        int                                                    animation_frame        = -1;

        std::uint64_t animation_key(ImGuiID id, const char* channel)
        {
            return (static_cast<std::uint64_t>(id) << 32) | animation_channel_id(channel);
        }

        template <typename value_type>
        float progress(const tween_state<value_type>& state)
        {
            const float time = state.m_duration > 0 ? std::clamp(static_cast<float>((current_animation_time - state.m_started_at) / state.m_duration), 0.0f, 1.0f) : 1.0f;
            return iam_eval_preset(animation_ease, time);
        }

        float evaluate(const tween_state<float>& state)
        {
            return std::lerp(state.m_from, state.m_target, progress(state));
        }

        ImVec4 evaluate(const tween_state<ImVec4>& state)
        {
            const float factor = progress(state);
            return factor >= 1 ? state.m_target : iam_get_blended_color(state.m_from, state.m_target, factor, iam_col_srgb);
        }
    }

    void begin_animation_frame()
    {
        const ImGuiContext* context = ImGui::GetCurrentContext();
        const int           frame   = ImGui::GetFrameCount();
        if (animation_context == context && animation_frame == frame)
        {
            return;
        }
        animation_context = context;
        animation_frame   = frame;
        iam_update_begin_frame();
        iam_clip_update(ImGui::GetIO().DeltaTime);
        current_animation_time += ImGui::GetIO().DeltaTime * iam_get_global_time_scale();
        collect_animation_state();
    }

    void clear_animation_state()
    {
        float_states.clear();
        color_states.clear();
        slide_states.clear();
    }

    void collect_animation_state()
    {
        ui::common::collect_unused_states(float_states);
        ui::common::collect_unused_states(color_states);
        ui::common::collect_unused_states(slide_states);
    }

    double animation_time()
    {
        return current_animation_time;
    }

    float slide_progress(ImGuiID id, bool is_open, bool is_mounting, float duration)
    {
        slide_state& state = slide_states[id];
        if (is_mounting)
        {
            state = {};
        }
        state.m_last_seen_frame = ImGui::GetFrameCount();
        const float target      = is_open ? 1.0f : 0.0f;
        if (state.m_target != target)
        {
            state.m_from       = evaluate(state);
            state.m_target     = target;
            state.m_duration   = duration * std::abs(target - state.m_from);
            state.m_started_at = current_animation_time;
        }
        return evaluate(state);
    }

    float animate(ImGuiID id, const char* channel, float target, float duration, float initial)
    {
        const auto          entry = float_states.try_emplace(animation_key(id, channel), tween_state<float>{.m_from = initial, .m_target = initial}).first;
        tween_state<float>& state = entry->second;
        state.m_last_seen_frame   = ImGui::GetFrameCount();
        const float current       = evaluate(state);
        if (std::abs(state.m_target - target) > 1e-6f)
        {
            state.m_from       = current;
            state.m_target     = target;
            state.m_duration   = std::max(duration, 1e-6f);
            state.m_started_at = current_animation_time;
        }
        return current;
    }

    void reset_animation(ImGuiID id, const char* channel, float value)
    {
        float_states[animation_key(id, channel)] = {.m_from = value, .m_target = value, .m_last_seen_frame = ImGui::GetFrameCount()};
    }

    void reset_color_animation(ImGuiID id, const char* channel, ImU32 value)
    {
        const ImVec4 color                         = ImGui::ColorConvertU32ToFloat4(value);
        color_states[animation_key(id, channel)]   = {.m_from = color, .m_target = color, .m_last_seen_frame = ImGui::GetFrameCount()};
    }

    ImVec4 animate_color(ImGuiID id, const char* channel, ImVec4 target, ImVec4 initial, float duration)
    {
        const auto           entry = color_states.try_emplace(animation_key(id, channel), tween_state<ImVec4>{.m_from = initial, .m_target = initial}).first;
        tween_state<ImVec4>& state = entry->second;
        state.m_last_seen_frame    = ImGui::GetFrameCount();
        const ImVec4 current       = evaluate(state);
        if (std::abs(state.m_target.x - target.x) + std::abs(state.m_target.y - target.y) + std::abs(state.m_target.z - target.z) + std::abs(state.m_target.w - target.w) > 1e-6f)
        {
            state.m_from       = current;
            state.m_target     = target;
            state.m_duration   = std::max(duration, 1e-6f);
            state.m_started_at = current_animation_time;
        }
        return current;
    }

    ImU32 animate_color(ImGuiID id, const char* channel, ImU32 target, ImU32 initial, float duration)
    {
        const ImVec4 result = animate_color(id, channel, ImGui::ColorConvertU32ToFloat4(target), ImGui::ColorConvertU32ToFloat4(initial), duration);
        return ImGui::GetColorU32(result);
    }
}
