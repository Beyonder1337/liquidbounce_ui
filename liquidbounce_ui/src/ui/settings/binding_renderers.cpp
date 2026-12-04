#include <algorithm>
#include <array>
#include <cstddef>
#include <numbers>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/state_cache.h"
#include "../common/style.h"
#include "../widgets/binding.h"
#include "renderers.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::settings
{
    namespace
    {
        struct action_state
        {
            int    m_previous        = 0;
            int    m_outgoing        = 0;
            double m_started_at      = 0;
            int    m_last_seen_frame = -1;
        };

        std::unordered_map<ImGuiID, action_state> g_action_states = {};
        constexpr std::array                      action_names    = std::to_array<const char*>({"Toggle", "Hold", "Smart"});

        void draw_centered(ImVec2 start, float width, float y, std::string_view text, ImU32 color)
        {
            ui::common::draw_text({start.x + std::max(0.0f, (width - ui::common::text_width(text)) * 0.5f), start.y + ui::common::scaled(y)}, text, color, width);
        }

        void render_bind_action_selector(ui::bind_setting& value, ImDrawList& draw_list, ImVec2 start, float width, float action_width, bool& is_clicked)
        {
            const ImGuiID action_id = ImGui::GetID("action");
            action_state& state     = g_action_states[action_id];
            if (!value.m_is_mounted || state.m_last_seen_frame < 0)
            {
                state.m_previous   = static_cast<int>(value.m_action);
                state.m_outgoing   = state.m_previous;
                state.m_started_at = ui::common::animation_time() - 0.2;
            }
            state.m_last_seen_frame = ImGui::GetFrameCount();
            const ImVec2 action     = {start.x + width - action_width - ui::common::scaled(4), start.y + ui::common::scaled(4)};
            ImGui::SetCursorScreenPos(action);
            if (ImGui::InvisibleButton("action", {action_width, ui::common::scaled(ui::common::body_size)}))
            {
                value.m_action = static_cast<ui::bind_action>((static_cast<int>(value.m_action) + 1) % 3);
            }
            if (ImGui::IsItemActive())
            {
                widgets::mark_key_capture_interaction();
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            {
                is_clicked = false;
            }
            const int action_index = static_cast<int>(value.m_action);
            if (state.m_previous != action_index)
            {
                state.m_outgoing   = state.m_previous;
                state.m_previous   = action_index;
                state.m_started_at = ui::common::animation_time();
            }
            const float elapsed = static_cast<float>(ui::common::animation_time() - state.m_started_at);
            const float exit    = iam_eval_preset(ui::common::animation_ease, std::clamp(elapsed / 0.1f, 0.0f, 1.0f));
            const float enter   = iam_eval_preset(ui::common::animation_ease, std::clamp((elapsed - 0.1f) / 0.1f, 0.0f, 1.0f));
            const float jiggle  = elapsed < 0.1f ? exit : 1 - enter;
            draw_list.PushClipRect(action, {action.x + action_width, action.y + ui::common::scaled(ui::common::body_size)}, true);
            draw_list.AddText(ImGui::GetFont(), ui::common::scaled(ui::common::body_size), {action.x - ui::common::scaled(5) * exit, action.y}, common::with_alpha(common::text, 1 - exit), action_names[state.m_outgoing]);
            draw_list.AddText(ImGui::GetFont(), ui::common::scaled(ui::common::body_size), {action.x + ui::common::scaled(5) * (1 - enter), action.y}, common::with_alpha(common::text, enter), action_names[action_index]);
            draw_list.PopClipRect();
            ui::common::draw_icon(draw_list, ui::icon_id::icon_settings_expand, {action.x + action_width - ui::common::scaled(5) + ui::common::scaled(2) * jiggle, action.y + ui::common::scaled(ui::common::body_size * 0.5f - 1)}, ui::common::scaled(14), common::with_alpha(common::text), -std::numbers::pi_v<float> * 0.5f);
        }
    }

    void clear_binding_renderer_state()
    {
        g_action_states.clear();
    }

    void collect_binding_renderer_state()
    {
        ui::common::collect_unused_states(g_action_states);
    }

    void render_bind(ui::bind_setting& value)
    {
        const ImVec2   start         = ImGui::GetCursorScreenPos();
        const float    width         = ImGui::GetContentRegionAvail().x;
        const float    height        = ui::common::scaled(ui::common::body_size * 2 + 8);
        const float    bottom_height = ui::common::scaled(ui::common::body_size + 2);
        const ImGuiKey key           = value.m_bound_key;
        const float    action_width  = key != ImGuiKey_None ? std::max({ui::common::text_width(action_names[0]), ui::common::text_width(action_names[1]), ui::common::text_width(action_names[2])}) + ui::common::scaled(13) : 0;
        bool           is_clicked    = ImGui::InvisibleButton("capture_body", {width - action_width - (action_width > 0 ? ui::common::scaled(8) : 0), height - bottom_height});
        if (ImGui::IsItemActive())
        {
            widgets::mark_key_capture_interaction();
        }
        ImGui::SetCursorScreenPos({start.x, start.y + height - bottom_height});
        is_clicked |= ImGui::InvisibleButton("capture_bottom", {width, bottom_height});
        if (ImGui::IsItemActive())
        {
            widgets::mark_key_capture_interaction();
        }
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        draw_list.AddRect(start, {start.x + width, start.y + height}, common::with_alpha(common::accent), ui::common::scaled(3), ui::common::scaled(2), ImDrawFlags_None);
        if (action_width > 0)
        {
            render_bind_action_selector(value, draw_list, start, width, action_width, is_clicked);
        }
        if (is_clicked)
        {
            widgets::toggle_key_capture(value, start, {start.x + width, start.y + height});
        }
        widgets::submit_key_capture_target(value, start, {start.x + width, start.y + height});
        const bool  is_capturing = widgets::is_key_capture_target(value);
        std::string content      = {};
        if (is_capturing)
        {
            const std::vector<ui::bind_modifier>& modifiers = widgets::key_capture_modifiers();
            content                                         = modifiers.empty() ? "Press any key..." : widgets::modifier_text(modifiers) + "...";
        }
        else
        {
            content = widgets::bind_text(key, value.m_modifiers);
        }
        draw_centered(start, width, 4, value.m_name, common::text);
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        const bool has_bold_key = is_capturing ? !widgets::key_capture_modifiers().empty() : value.m_bound_key != ImGuiKey_None;
        if (has_bold_key)
        {
            const std::string      prefix       = widgets::modifier_text(is_capturing ? widgets::key_capture_modifiers() : value.m_modifiers);
            const std::string_view key_name     = is_capturing ? "..." : ImGui::GetKeyName(key);
            const float            prefix_width = ui::common::text_width(prefix);
            ImGui::PushFont(ui::get_context().get_font(font_weight::bold), ui::common::scaled(ui::common::body_size));
            const float x = start.x + std::max(0.0f, (width - prefix_width - ui::common::text_width(key_name)) * 0.5f);
            const float y = start.y + ui::common::scaled(ui::common::body_size + 6);
            ui::common::draw_text({x + prefix_width, y}, key_name, common::text, std::max(1.0f, start.x + width - x - prefix_width));
            ImGui::PopFont();
            ui::common::draw_text({x, y}, prefix, common::text, std::max(1.0f, start.x + width - x));
        }
        else
        {
            draw_centered(start, width, ui::common::body_size + 6, content, key == ImGuiKey_None && !is_capturing ? common::text_dimmed : common::text);
        }
        ImGui::PopFont();
        ui::common::finish_row(start, width, height);
    }

    void render_key(ui::key_setting& value)
    {
        const ImVec2   start        = ImGui::GetCursorScreenPos();
        const float    width        = ImGui::GetContentRegionAvail().x;
        const float    height       = ui::common::scaled(24);
        const bool     is_capturing = widgets::is_key_capture_target(value);
        const ImGuiKey key          = value.m_bound_key;
        const bool     is_clicked   = ImGui::InvisibleButton("capture_body", {width, height});
        if (ImGui::IsItemActive())
        {
            widgets::mark_key_capture_interaction();
        }
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        draw_list.AddRect(start, {start.x + width, start.y + height}, common::with_alpha(common::accent), ui::common::scaled(3), ui::common::scaled(2), ImDrawFlags_None);
        if (is_clicked)
        {
            widgets::toggle_key_capture(value, start, {start.x + width, start.y + height});
        }
        widgets::submit_key_capture_target(value, start, {start.x + width, start.y + height});
        std::string content = {};
        if (widgets::is_key_capture_target(value))
        {
            const std::vector<ui::bind_modifier>& modifiers = widgets::key_capture_modifiers();
            content                                         = modifiers.empty() ? "Press any key..." : widgets::modifier_text(modifiers) + "...";
        }
        else
        {
            content = widgets::bind_text(key);
        }
        const std::string text = widgets::is_key_capture_target(value) ? content : value.m_name + ": " + content;
        draw_centered(start, width, (24 - ui::common::body_size) * 0.5f, text, key == ImGuiKey_None && !is_capturing ? common::text_dimmed : common::text);
        ui::common::finish_row(start, width, height);
    }
}
