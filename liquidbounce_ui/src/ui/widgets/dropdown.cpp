#include "dropdown.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/state_cache.h"
#include "../common/style.h"
#include "state.h"
#include "text_input.h"
#include "ui/context.h"

namespace ui::widgets
{
    namespace
    {
        struct dropdown_state
        {
            ImVec2                     m_head_minimum      = {};
            ImVec2                     m_head_maximum      = {};
            ImVec2                     m_viewport_size     = {};
            std::vector<std::string>   m_choices           = {};
            std::string                m_selected_value    = {};
            std::optional<std::string> m_pending_selection = {};
            int                        m_selection_frame   = -1;
            float                      m_full_height       = 0;
            float                      m_opacity           = 1;
            float                      m_progress          = 0;
            float                      m_scroll            = 0;
            float                      m_scroll_target     = 0;
            float                      m_scroll_grab       = 0;
            int                        m_visible_frame     = -1;
            int                        m_last_seen_frame   = -1;
            bool                       m_is_upward         = false;
            bool                       m_is_open_requested = false;
            bool                       m_is_closing        = false;
            bool                       m_is_empty_expanded = false;
        };

        struct dropdown_bounds
        {
            ImVec2 m_minimum         = {};
            ImVec2 m_maximum         = {};
            float  m_full_top        = 0;
            float  m_viewport_height = 0;
        };

        constexpr const char* dropdown_popup_name = "clickgui_dropdown_options";
        constexpr float       dropdown_duration   = ui::common::expansion_duration;

        std::unordered_map<ImGuiID, dropdown_state> g_dropdown_states                = {};
        ImGuiID                                     g_active_dropdown                = 0;
        ImGuiID                                     g_dropdown_popup_id              = 0;
        bool                                        g_is_dropdown_popup_open         = false;
        bool                                        g_is_pointer_over_dropdown_panel = false;

        dropdown_state* active_dropdown()
        {
            const auto found = g_dropdown_states.find(g_active_dropdown);
            if (found != g_dropdown_states.end())
            {
                return &found->second;
            }
            if (g_active_dropdown != 0)
            {
                ui::common::close_popup(g_dropdown_popup_id);
                g_active_dropdown                = 0;
                g_is_dropdown_popup_open         = false;
                g_is_pointer_over_dropdown_panel = false;
            }
            return nullptr;
        }

        void reset_dropdown(ImGuiID id)
        {
            if (id == 0)
            {
                return;
            }
            dropdown_state& state     = g_dropdown_states.at(id);
            state.m_is_open_requested = false;
            state.m_is_closing        = false;
            state.m_progress          = 0;
            ui::common::reset_animation(id, "dropdown_reveal", 0);
        }

        void close_dropdown(ImGuiID id)
        {
            if (id == 0)
            {
                return;
            }
            dropdown_state& state     = g_dropdown_states.at(id);
            state.m_is_open_requested = false;
            state.m_is_closing        = state.m_progress > 0;
            if (state.m_is_closing)
            {
                state.m_progress = ui::common::animate(id, "dropdown_reveal", 0, dropdown_duration);
            }
            if (!state.m_is_closing)
            {
                reset_dropdown(id);
            }
            if (g_active_dropdown == id)
            {
                g_active_dropdown = 0;
            }
        }

        void prepare_dropdown(ImGuiID id, dropdown_state& state, const std::vector<std::string>& choices)
        {
            const bool           is_reopening = state.m_is_closing;
            const ImGuiViewport& viewport     = *ImGui::GetMainViewport();
            state.m_full_height               = ui::common::scaled(13 + 22 * static_cast<float>(choices.size()));
            const float below                 = std::max(0.0f, viewport.Pos.y + viewport.Size.y - state.m_head_maximum.y);
            const float above                 = std::max(0.0f, state.m_head_minimum.y - viewport.Pos.y);
            state.m_is_upward                 = state.m_full_height > below && above > below;
            state.m_viewport_size             = viewport.Size;
            state.m_choices                   = choices;
            state.m_is_open_requested         = true;
            state.m_is_closing                = false;
            if (!is_reopening)
            {
                state.m_progress      = 0;
                state.m_scroll        = 0;
                state.m_scroll_target = 0;
                ui::common::reset_animation(id, "dropdown_reveal", 0);
                ui::common::reset_animation(id, "dropdown_scroll", 0);
            }
        }

        dropdown_bounds dropdown_geometry(const dropdown_state& state)
        {
            const ImGuiViewport& viewport        = *ImGui::GetMainViewport();
            const float          anchor          = state.m_is_upward ? state.m_head_minimum.y : state.m_head_maximum.y;
            const float          available       = state.m_is_upward ? anchor - viewport.Pos.y : viewport.Pos.y + viewport.Size.y - anchor;
            const float          viewport_height = std::min(state.m_full_height, std::max(0.0f, available));
            const float          height          = viewport_height * state.m_progress;
            return {
                {state.m_head_minimum.x, state.m_is_upward ? anchor - height : anchor},
                {state.m_head_maximum.x, state.m_is_upward ? anchor : anchor + height},
                state.m_is_upward ? anchor - viewport_height : anchor,
                viewport_height
            };
        }

        void configure_dropdown_window(const dropdown_bounds& bounds)
        {
            const ImVec2 minimum = {std::floor(bounds.m_minimum.x), std::floor(bounds.m_minimum.y)};
            ImGui::SetNextWindowPos(minimum);
            ImGui::SetNextWindowSize({std::ceil(bounds.m_maximum.x) - minimum.x, std::max(1.0f, std::ceil(bounds.m_maximum.y) - minimum.y)});
            ImGui::SetNextWindowContentSize({0, bounds.m_viewport_height});
            ImGui::SetNextWindowScroll({0, 0});
        }

        void draw_dropdown_panel(ImDrawList& draw_list, ImVec2 minimum, ImVec2 maximum, bool is_upward)
        {
            const float height = maximum.y - minimum.y;
            if (height <= 0)
            {
                return;
            }
            const float thickness = std::min(ui::common::scaled(1), height);
            const float rounding  = std::max(0.0f, std::min({ui::common::scaled(3), (height - thickness) * 0.5f, (maximum.x - minimum.x - thickness) * 0.5f}));
            draw_list.AddRectFilled(minimum, maximum, common::with_alpha(common::dropdown_background), rounding, is_upward ? ImDrawFlags_RoundTop : ImDrawFlags_RoundBottom);
            const float left       = minimum.x + thickness * 0.5f;
            const float right      = maximum.x - thickness * 0.5f;
            const float outer      = is_upward ? minimum.y + thickness * 0.5f : maximum.y - thickness * 0.5f;
            const float connection = is_upward ? maximum.y : minimum.y;
            const float corner_y   = is_upward ? outer + rounding : outer - rounding;
            draw_list.PathLineTo({left, connection});
            draw_list.PathLineTo({left, corner_y});
            if (rounding > 0)
            {
                draw_list.PathArcTo({left + rounding, corner_y}, rounding, std::numbers::pi_v<float>, std::numbers::pi_v<float> * (is_upward ? 1.5f : 0.5f));
            }
            draw_list.PathLineTo({right - rounding, outer});
            if (rounding > 0)
            {
                draw_list.PathArcTo({right - rounding, corner_y}, rounding, std::numbers::pi_v<float> * (is_upward ? 1.5f : 0.5f), is_upward ? std::numbers::pi_v<float> * 2 : 0);
            }
            draw_list.PathLineTo({right, connection});
            draw_list.PathStroke(common::with_alpha(common::accent), thickness, ImDrawFlags_None);
        }

        void draw_dropdown_content(ImDrawList& draw_list, ImGuiID id, dropdown_state& state, const dropdown_bounds& bounds, bool is_interactive, bool is_opening = false)
        {
            draw_list.PushClipRect(bounds.m_minimum, bounds.m_maximum, false);
            if (is_interactive)
            {
                ImGui::PushClipRect(bounds.m_minimum, bounds.m_maximum, false);
            }
            draw_dropdown_panel(draw_list, bounds.m_minimum, bounds.m_maximum, state.m_is_upward);
            const float width      = bounds.m_maximum.x - bounds.m_minimum.x;
            const float padding    = ui::common::scaled(10);
            const float row_height = ui::common::scaled(22);
            ImGui::PushID(static_cast<int>(id));
            const float maximum_scroll = std::max(0.0f, state.m_full_height - bounds.m_viewport_height);
            state.m_scroll_target      = std::clamp(state.m_scroll_target, 0.0f, maximum_scroll);
            state.m_scroll             = std::clamp(ui::common::animate(id, "dropdown_scroll", state.m_scroll_target, ui::common::interaction_duration, state.m_scroll), 0.0f, maximum_scroll);
            if (maximum_scroll > 0 && bounds.m_maximum.y > bounds.m_minimum.y)
            {
                const float height       = bounds.m_maximum.y - bounds.m_minimum.y;
                const float thumb_height = std::min(height, std::max(ui::common::scaled(18), height * bounds.m_viewport_height / state.m_full_height));
                const float travel       = height - thumb_height;
                const float thumb_y      = bounds.m_minimum.y + (travel > 0 ? travel * state.m_scroll / maximum_scroll : 0);
                if (is_interactive && !state.m_is_closing)
                {
                    ImGui::SetCursorScreenPos({bounds.m_maximum.x - ui::common::scaled(8), bounds.m_minimum.y});
                    ImGui::InvisibleButton("scrollbar", {ui::common::scaled(8), height});
                    if (ImGui::IsItemActivated())
                    {
                        const float mouse_y = ImGui::GetIO().MousePos.y;
                        state.m_scroll_grab = mouse_y >= thumb_y && mouse_y < thumb_y + thumb_height ? mouse_y - thumb_y : thumb_height * 0.5f;
                    }
                    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && travel > 0)
                    {
                        state.m_scroll_target = std::clamp((ImGui::GetIO().MousePos.y - bounds.m_minimum.y - state.m_scroll_grab) / travel, 0.0f, 1.0f) * maximum_scroll;
                    }
                }
                state.m_scroll        = std::clamp(ui::common::animate(id, "dropdown_scroll", state.m_scroll_target, ui::common::interaction_duration, state.m_scroll), 0.0f, maximum_scroll);
                const float current_y = bounds.m_minimum.y + (travel > 0 ? travel * state.m_scroll / maximum_scroll : 0);
                draw_list.AddRectFilled({bounds.m_maximum.x - ui::common::scaled(4), current_y}, {bounds.m_maximum.x - ui::common::scaled(2), current_y + thumb_height}, common::with_alpha(common::scrollbar), ui::common::scaled(1));
            }
            const float content_top = bounds.m_full_top - state.m_scroll + ui::common::scaled(6);
            const int   count       = static_cast<int>(state.m_choices.size());
            const int   first       = std::clamp(static_cast<int>(std::floor((bounds.m_minimum.y - content_top) / row_height)), 0, count);
            const int   last        = std::clamp(static_cast<int>(std::ceil((bounds.m_maximum.y - content_top) / row_height)), first, count);
            for (int index = first; index < last; ++index)
            {
                ImGui::PushID(index);
                const std::string& choice      = state.m_choices[index];
                const ImVec2       row_minimum = {bounds.m_minimum.x + padding, bounds.m_full_top - state.m_scroll + ui::common::scaled(6) + row_height * static_cast<float>(index)};
                const ImVec2       row_maximum = {bounds.m_maximum.x - padding, row_minimum.y + row_height};
                const ImVec2       hit_minimum = {row_minimum.x, std::max(row_minimum.y, bounds.m_minimum.y)};
                const ImVec2       hit_maximum = {row_maximum.x, std::min(row_maximum.y, bounds.m_maximum.y)};
                bool               is_hovered  = false;
                if (is_interactive && !state.m_is_closing && hit_maximum.x > hit_minimum.x && hit_maximum.y > hit_minimum.y)
                {
                    ImGui::SetCursorScreenPos(hit_minimum);
                    if (ImGui::InvisibleButton("option", {hit_maximum.x - hit_minimum.x, hit_maximum.y - hit_minimum.y}))
                    {
                        state.m_pending_selection = choice;
                        state.m_selection_frame   = ImGui::GetFrameCount();
                        state.m_selected_value    = choice;
                        ImGui::CloseCurrentPopup();
                        close_dropdown(id);
                    }
                    is_hovered = ImGui::IsItemHovered();
                }
                const ImU32   target    = choice == state.m_selected_value ? common::accent : (is_hovered ? common::text : common::text_dimmed);
                const ImGuiID option_id = ImGui::GetID("option");
                if (is_opening)
                {
                    ui::common::reset_color_animation(option_id, "option_color", target);
                }
                draw_list.AddText(ImGui::GetFont(), ui::common::scaled(ui::common::body_size), {row_minimum.x + std::max(0.0f, (width - 2 * padding - ui::common::text_width(choice)) * 0.5f), row_minimum.y + ui::common::scaled((22 - ui::common::body_size) * 0.5f)}, ui::common::animate_color(option_id, "option_color", target, target), choice.c_str());
                ImGui::PopID();
            }
            ImGui::PopID();
            if (is_interactive)
            {
                ImGui::PopClipRect();
            }
            draw_list.PopClipRect();
        }

        void render_dropdown_exits()
        {
            for (auto& [id, state] : g_dropdown_states)
            {
                if (!state.m_is_closing)
                {
                    continue;
                }
                state.m_progress = ui::common::animate(id, "dropdown_reveal", 0, dropdown_duration);
                if (state.m_progress <= 0)
                {
                    reset_dropdown(id);
                    continue;
                }
                state.m_full_height          = ui::common::scaled(13 + 22 * static_cast<float>(state.m_choices.size()));
                const dropdown_bounds bounds = dropdown_geometry(state);
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, state.m_opacity * state.m_progress);
                draw_dropdown_content(*ImGui::GetForegroundDrawList(), id, state, bounds, false);
                ImGui::PopStyleVar();
            }
        }
    }

    void clear_dropdown_state()
    {
        ui::common::close_popup(g_dropdown_popup_id);
        g_dropdown_states.clear();
        g_active_dropdown                = 0;
        g_dropdown_popup_id              = 0;
        g_is_dropdown_popup_open         = false;
        g_is_pointer_over_dropdown_panel = false;
    }

    void collect_dropdown_state()
    {
        ui::common::collect_unused_states(g_dropdown_states);
        active_dropdown();
    }

    void begin_dropdown_frame()
    {
        g_dropdown_popup_id              = ImGui::GetID(dropdown_popup_name);
        g_is_pointer_over_dropdown_panel = false;
        g_is_dropdown_popup_open         = ImGui::IsPopupOpen(dropdown_popup_name);
        dropdown_state* active           = active_dropdown();
        if (active && !g_is_dropdown_popup_open)
        {
            close_dropdown(g_active_dropdown);
            active = nullptr;
        }
        if (active)
        {
            mark_input_editing();
            const dropdown_bounds bounds   = dropdown_geometry(*active);
            const ImVec2          mouse    = ImGui::GetIO().MousePos;
            const auto            contains = [&](ImVec2 minimum, ImVec2 maximum)
            {
                return mouse.x >= minimum.x && mouse.x < maximum.x && mouse.y >= minimum.y && mouse.y < maximum.y;
            };
            g_is_pointer_over_dropdown_panel = contains(bounds.m_minimum, bounds.m_maximum);
            const bool is_outside            = !contains(active->m_head_minimum, active->m_head_maximum) && !g_is_pointer_over_dropdown_panel;
            if (is_outside && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)))
            {
                if (ImGui::BeginPopup(dropdown_popup_name, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove))
                {
                    ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                close_dropdown(g_active_dropdown);
                g_is_dropdown_popup_open = ImGui::IsPopupOpen(dropdown_popup_name);
            }
        }
        for (auto& [id, state] : g_dropdown_states)
        {
            if (state.m_is_closing)
            {
                state.m_progress = ui::common::animate(id, "dropdown_reveal", 0, dropdown_duration);
                if (state.m_progress <= 0)
                {
                    reset_dropdown(id);
                }
            }
        }
    }

    void render_dropdown_popup(bool is_gui_visible)
    {
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        dropdown_state* state                = active_dropdown();
        const ImGuiIO&  io                   = ImGui::GetIO();
        bool            is_scrolling_options = false;
        if (state && io.MouseWheel != 0 && io.MouseWheelH == 0)
        {
            const dropdown_bounds bounds         = dropdown_geometry(*state);
            const float           maximum_scroll = std::max(0.0f, state->m_full_height - bounds.m_viewport_height);
            is_scrolling_options                 = maximum_scroll > 0 && io.MousePos.x >= bounds.m_minimum.x && io.MousePos.x < bounds.m_maximum.x && io.MousePos.y >= bounds.m_minimum.y && io.MousePos.y < bounds.m_maximum.y;
            if (is_scrolling_options)
            {
                state->m_scroll_target = std::clamp(state->m_scroll_target - io.MouseWheel * ui::common::scaled(66), 0.0f, maximum_scroll);
            }
        }
        if (state && (!is_gui_visible || io.AppFocusLost || state->m_visible_frame != ImGui::GetFrameCount() || ((io.MouseWheel != 0 || io.MouseWheelH != 0) && !is_scrolling_options)))
        {
            close_dropdown(g_active_dropdown);
            state = nullptr;
        }
        ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
        render_dropdown_exits();
        constexpr ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;
        if (!state)
        {
            if (ImGui::BeginPopup(dropdown_popup_name, window_flags | ImGuiWindowFlags_NoInputs))
            {
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }
        else
        {
            const ImGuiID animation_id = g_active_dropdown;
            const bool    is_opening   = std::exchange(state->m_is_open_requested, false);
            if (is_opening)
            {
                ImGui::OpenPopup(dropdown_popup_name);
            }
            state->m_progress            = ui::common::animate(animation_id, "dropdown_reveal", 1, dropdown_duration);
            const dropdown_bounds bounds = dropdown_geometry(*state);
            configure_dropdown_window(bounds);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, state->m_opacity * state->m_progress);
            if (ImGui::BeginPopup(dropdown_popup_name, window_flags))
            {
                ui::common::bring_window_to_front();
                draw_dropdown_content(*ImGui::GetForegroundDrawList(), animation_id, *state, bounds, g_active_dropdown == animation_id, is_opening);
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar();
        }
        g_is_dropdown_popup_open = ImGui::IsPopupOpen(dropdown_popup_name);
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(2);
        ImGui::PopFont();
    }

    bool dropdown(const char* id, std::string_view name, std::string& value, const std::vector<std::string>& choices, float width, bool* is_context_clicked)
    {
        ImGui::PushID(id);
        width                         = std::max(1.0f, width < 0 ? ImGui::GetContentRegionAvail().x : width);
        const ImVec2    start         = ImGui::GetCursorScreenPos();
        bool            is_clicked    = ImGui::InvisibleButton("trigger", {width, ui::common::scaled(24)});
        const ImGuiID   animation_id  = ImGui::GetID("trigger");
        dropdown_state& state         = g_dropdown_states[animation_id];
        const int       frame         = ImGui::GetFrameCount();
        state.m_last_seen_frame       = frame;
        ImDrawList&  draw_list        = *ImGui::GetWindowDrawList();
        const ImVec2 end              = {start.x + width, start.y + ui::common::scaled(24)};
        const bool   is_visible       = ui::common::is_content_visible() && ImGui::IsItemVisible() && !ImGui::GetIO().AppFocusLost;
        const bool   is_hovered       = !g_is_pointer_over_dropdown_panel && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
        const bool   is_right_clicked = is_visible && is_hovered && ImGui::GetIO().MouseClicked[ImGuiMouseButton_Right];
        bool         is_changed       = false;
        if (state.m_pending_selection && state.m_selection_frame < frame)
        {
            if (is_visible && state.m_selection_frame == frame - 1 && std::ranges::find(choices, *state.m_pending_selection) != choices.end() && value != *state.m_pending_selection)
            {
                value      = std::move(*state.m_pending_selection);
                is_changed = true;
            }
            state.m_pending_selection.reset();
        }
        if (!choices.empty())
        {
            state.m_is_empty_expanded = false;
        }
        is_clicked = !g_is_pointer_over_dropdown_panel && (is_clicked || (g_is_dropdown_popup_open && is_hovered && ImGui::GetIO().MouseClicked[ImGuiMouseButton_Left]));
        if (g_active_dropdown == animation_id && !ImGui::GetIO().MouseClicked[ImGuiMouseButton_Left] && !ImGui::GetIO().MouseReleased[ImGuiMouseButton_Left])
        {
            is_clicked = false;
        }
        if (is_visible && is_clicked)
        {
            const bool is_previously_open = g_active_dropdown == animation_id;
            close_dropdown(g_active_dropdown);
            if (choices.empty())
            {
                state.m_is_empty_expanded = !state.m_is_empty_expanded;
            }
            else if (!is_previously_open)
            {
                g_active_dropdown = animation_id;
            }
            if (g_active_dropdown != 0)
            {
                state.m_head_minimum   = start;
                state.m_head_maximum   = end;
                state.m_selected_value = value;
                prepare_dropdown(animation_id, state, choices);
                mark_input_editing();
            }
        }
        if (is_visible && (g_active_dropdown == animation_id || state.m_is_closing))
        {
            state.m_head_minimum       = start;
            state.m_head_maximum       = end;
            state.m_selected_value     = value;
            state.m_opacity            = ImGui::GetStyle().Alpha;
            state.m_visible_frame      = frame;
            const ImVec2 viewport_size = ImGui::GetMainViewport()->Size;
            if (g_active_dropdown == animation_id && choices.empty())
            {
                close_dropdown(animation_id);
            }
            else if (g_active_dropdown == animation_id && (state.m_choices != choices || state.m_viewport_size.x != viewport_size.x || state.m_viewport_size.y != viewport_size.y || state.m_full_height != ui::common::scaled(13 + 22 * static_cast<float>(choices.size()))))
            {
                prepare_dropdown(animation_id, state, choices);
            }
        }
        const bool        is_open      = is_visible && g_active_dropdown == animation_id;
        const bool        is_connected = is_open || (is_visible && state.m_is_closing && state.m_progress > 0);
        const ImDrawFlags corners      = !is_connected || state.m_is_closing ? ImDrawFlags_RoundAll : (state.m_is_upward ? ImDrawFlags_RoundBottom : ImDrawFlags_RoundTop);
        draw_list.AddRectFilled(start, end, ui::common::animate_color(animation_id, "dropdown_hover", is_hovered ? common::accent_hover : common::accent, common::accent), ui::common::scaled(3), corners);
        const std::string text = name.empty() ? value : std::string(name) + " \xE2\x80\xA2 " + value;
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        ui::common::draw_text({start.x + ui::common::scaled(10), start.y + ui::common::scaled((24 - ui::common::body_size) * 0.5f)}, text, common::text, std::max(1.0f, width - ui::common::scaled(30)));
        ImGui::PopFont();
        const float open_angle    = state.m_is_upward && !choices.empty() ? -std::numbers::pi_v<float> : 0.0f;
        const bool  is_arrow_open = is_open || (choices.empty() && state.m_is_empty_expanded);
        const float angle         = ui::common::animate(animation_id, "dropdown_arrow", is_arrow_open ? open_angle : -std::numbers::pi_v<float> * 0.5f, dropdown_duration, -std::numbers::pi_v<float> * 0.5f);
        const float offset        = ui::common::animate(animation_id, "dropdown_arrow_offset", is_arrow_open ? 0.0f : -1.0f, dropdown_duration, -1.0f);
        ui::common::draw_icon(draw_list, ui::icon_id::icon_settings_expand, {start.x + width - ui::common::scaled(15.5f), start.y + ui::common::scaled(12 + offset)}, ui::common::scaled(14), common::with_alpha(common::text), angle);
        ImGui::PopID();
        if (is_context_clicked)
        {
            *is_context_clicked = is_right_clicked;
        }
        return is_changed;
    }
}
