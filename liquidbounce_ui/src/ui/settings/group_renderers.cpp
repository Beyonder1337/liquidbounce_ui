#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "../common/animation.h"
#include "../common/callback.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/state_cache.h"
#include "../common/style.h"
#include "../widgets/buttons.h"
#include "../widgets/dropdown.h"
#include "renderers.h"
#include "ui/catalog.h"
#include "ui/context.h"
#include "view.h"

namespace ui::settings
{
    namespace
    {
        struct choice_state
        {
            ImGuiID                  m_presentation_id = 0;
            std::string              m_active          = {};
            std::vector<std::string> m_choices         = {};
            std::vector<std::string> m_exits           = {};
            int                      m_last_seen_frame = -1;
        };

        struct chip_layout
        {
            ImVec2 m_position = {};
            ImVec2 m_size     = {};
        };

        struct multi_choose_state
        {
            std::vector<std::string> m_choices             = {};
            std::vector<chip_layout> m_layout              = {};
            ImFont*                  m_font                = nullptr;
            float                    m_font_size           = 0;
            float                    m_pixel_density       = 0;
            float                    m_width               = 0;
            float                    m_full_height         = 0;
            ImGuiID                  m_error_chip          = 0;
            double                   m_error_until         = 0;
            bool                     m_should_reset_colors = true;
            int                      m_last_seen_frame     = -1;
        };

        std::unordered_map<const ui::choice_setting*, choice_state> g_choice_states       = {};
        std::unordered_map<ImGuiID, multi_choose_state>             g_multi_choose_states = {};

        bool render_nested(const ui::setting_list& values, bool is_expanded, std::size_t first = 0, bool has_header_margin = true)
        {
            if (first >= values.size())
            {
                return false;
            }
            if (has_header_margin)
            {
                const float target = is_expanded ? ui::common::scaled(10) : 0;
                const float margin = ui::common::animate(ImGui::GetID("nested"), "head_margin", target, ui::common::expansion_duration, target);
                ImGui::Dummy({0, margin});
            }
            const ImVec2 start = ImGui::GetCursorScreenPos();
            ImGui::Indent(ui::common::scaled(9));
            render_settings(values, is_expanded, first);
            ImGui::Unindent(ui::common::scaled(9));
            if (ImGui::GetCursorScreenPos().y > start.y)
            {
                ImGui::GetWindowDrawList()->AddRectFilled(start, {start.x + ui::common::scaled(2), ImGui::GetCursorScreenPos().y}, common::with_alpha(common::accent));
            }
            for (std::size_t index = first; index < values.size(); ++index)
            {
                if (values[index]->m_is_mounted)
                {
                    return true;
                }
            }
            return false;
        }

        void group_header(std::string_view name, bool& is_expanded, std::string_view count = {}, bool* is_enabled = nullptr, bool is_expandable = true, bool is_mounting = false, const std::function<void(float)>& control = {})
        {
            const ImVec2 start       = ImGui::GetCursorScreenPos();
            const float  width       = ImGui::GetContentRegionAvail().x;
            const float  arrow_width = is_expandable ? ui::common::scaled(20) : 0;
            if (control)
            {
                ImGui::BeginGroup();
                try
                {
                    control(width - arrow_width);
                }
                catch (const std::exception& error)
                {
                    std::fprintf(stderr, "UI group control callback failed: %s\n", error.what());
                }
                catch (...)
                {
                    std::fputs("UI group control callback failed\n", stderr);
                }
                ImGui::EndGroup();
            }
            else if (is_enabled)
            {
                widgets::toggle_switch("toggle", name, *is_enabled, width - arrow_width, is_mounting);
            }
            else
            {
                if (ImGui::InvisibleButton("heading", {std::max(1.0f, width - arrow_width), ui::common::scaled(ui::common::setting_height)}) && is_expandable)
                {
                    is_expanded = !is_expanded;
                }
                const float count_spacing    = ui::common::scaled(count.empty() ? 0 : static_cast<float>(count.size() - 1));
                const float count_text_width = ui::common::text_width(count) + count_spacing;
                const float count_width      = count.empty() ? 0 : count_text_width + ui::common::scaled(5);
                ui::common::draw_text(start, name, common::text, std::max(1.0f, width - arrow_width - count_width), true);
                if (!count.empty())
                {
                    float x = start.x + width - arrow_width - count_text_width;
                    for (const char character : count)
                    {
                        const std::string_view digit = {&character, 1};
                        ui::common::draw_text({x, start.y}, digit);
                        x += ui::common::text_width(digit) + ui::common::scaled(1);
                    }
                }
            }
            if (is_expandable && ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                is_expanded = !is_expanded;
            }
            if (is_expandable)
            {
                ImGui::SetCursorScreenPos({start.x + width - arrow_width, start.y});
                widgets::expand_arrow("expand", is_expanded);
            }
            ui::common::finish_row(start, width, ui::common::scaled(ui::common::setting_height));
        }

        std::vector<chip_layout> layout_chips(const ui::multi_choose_setting& value, float width)
        {
            std::vector<chip_layout> layout = {};
            layout.reserve(value.m_choices.size());
            ImFont* const font       = ui::get_context().get_font(font_weight::regular);
            const float   font_size  = ui::common::scaled(ui::common::body_size);
            const float   left       = ui::common::scaled(9);
            const float   right      = std::max(left + ui::common::scaled(13), width - ui::common::scaled(7));
            float         x          = left;
            float         y          = ui::common::scaled(7);
            float         row_height = 0;
            for (const std::string& choice : value.m_choices)
            {
                const float  chip_width  = std::min(ui::common::text_width(font, font_size, choice) + ui::common::scaled(12), right - left);
                const float  text_width  = std::max(1.0f, chip_width - ui::common::scaled(12));
                const ImVec2 text_size   = font->CalcTextSizeA(font_size, std::numeric_limits<float>::max(), text_width, choice.c_str());
                const float  chip_height = std::max(ui::common::scaled(ui::common::body_size), text_size.y) + ui::common::scaled(6);
                if (x > left && x + chip_width > right)
                {
                    x           = left;
                    y          += row_height + ui::common::scaled(7);
                    row_height  = 0;
                }
                layout.push_back({
                    {         x,           y},
                    {chip_width, chip_height}
                });
                row_height  = std::max(row_height, chip_height);
                x          += chip_width + ui::common::scaled(7);
            }
            return layout;
        }

        float chips_height(std::span<const chip_layout> layout)
        {
            float height = 0;
            for (const chip_layout& chip : layout)
            {
                height = std::max(height, chip.m_position.y + chip.m_size.y + ui::common::scaled(7));
            }
            return height;
        }
    }

    void render_choose(ui::choose_setting& value)
    {
        widgets::dropdown("choose", value.m_name, value.m_value, value.m_choices);
    }

    void cancel_choice_transition(const ui::choice_setting& value)
    {
        const auto found = g_choice_states.find(&value);
        if (found != g_choice_states.end())
        {
            found->second.m_exits.clear();
        }
    }

    void render_choice(ui::choice_setting& value)
    {
        const ImVec2  start           = ImGui::GetCursorScreenPos();
        const float   width           = ImGui::GetContentRegionAvail().x;
        choice_state& state           = g_choice_states[&value];
        const ImGuiID presentation_id = ImGui::GetID("choice_transition");
        const bool    is_initializing = state.m_last_seen_frame < 0 || state.m_presentation_id != presentation_id || !value.m_is_mounted;
        if (is_initializing)
        {
            state.m_presentation_id = presentation_id;
            state.m_active          = value.m_active;
            state.m_exits.clear();
        }
        const bool are_modes_changed = !std::ranges::equal(state.m_choices, value.m_modes, {}, {}, &ui::choice_setting::mode::m_name);
        if (are_modes_changed)
        {
            state.m_choices.clear();
            state.m_choices.reserve(value.m_modes.size());
            for (const ui::choice_setting::mode& candidate : value.m_modes)
            {
                state.m_choices.push_back(candidate.m_name);
            }
        }
        std::vector<ui::choice_setting::mode>::iterator mode               = std::ranges::find(value.m_modes, value.m_active, &ui::choice_setting::mode::m_name);
        const bool                                      is_expandable      = mode != value.m_modes.end() && !mode->m_settings.empty();
        bool                                            is_context_clicked = false;
        widgets::dropdown("choice", value.m_name, value.m_active, state.m_choices, width - ui::common::scaled(is_expandable ? 20 : 0), &is_context_clicked);
        if (is_expandable && is_context_clicked)
        {
            value.m_is_expanded = !value.m_is_expanded;
        }
        if (is_expandable)
        {
            ImGui::SetCursorScreenPos({start.x + width - ui::common::scaled(20), start.y});
            widgets::expand_arrow("choice_expand", value.m_is_expanded, 24);
        }
        ui::common::finish_row(start, width, ui::common::scaled(24));
        state.m_last_seen_frame = ImGui::GetFrameCount();
        const bool is_changing  = state.m_active != value.m_active;
        if (is_changing)
        {
            std::erase(state.m_exits, value.m_active);
            if (value.m_is_expanded && std::ranges::find(state.m_exits, state.m_active) == state.m_exits.end())
            {
                state.m_exits.push_back(state.m_active);
            }
            state.m_active = value.m_active;
        }
        const float margin_target = value.m_is_expanded && is_expandable ? ui::common::scaled(10) : 0;
        const float margin        = ui::common::animate(ImGui::GetID("nested"), "head_margin", margin_target, ui::common::expansion_duration, margin_target);
        ImGui::Dummy({0, margin});
        std::erase_if(state.m_exits, [&](const std::string& name)
        {
            const std::vector<ui::choice_setting::mode>::iterator outgoing = std::ranges::find(value.m_modes, name, &ui::choice_setting::mode::m_name);
            if (outgoing == value.m_modes.end())
            {
                return true;
            }
            ui::common::push_id(name);
            const bool is_mounted = render_nested(outgoing->m_settings, false, 0, false);
            ImGui::PopID();
            return !is_mounted;
        });
        mode = std::ranges::find(value.m_modes, value.m_active, &ui::choice_setting::mode::m_name);
        if (is_initializing || is_changing || are_modes_changed)
        {
            for (ui::choice_setting::mode& candidate : value.m_modes)
            {
                if (is_initializing || (candidate.m_name != value.m_active && std::ranges::find(state.m_exits, candidate.m_name) == state.m_exits.end()))
                {
                    unmount_settings(candidate.m_settings);
                }
            }
        }
        if (mode != value.m_modes.end())
        {
            ui::common::push_id(mode->m_name);
            render_nested(mode->m_settings, value.m_is_expanded, 0, false);
            ImGui::PopID();
        }
    }

    float multi_choose_height(const ui::multi_choose_setting& value, float width)
    {
        return chips_height(layout_chips(value, width));
    }

    void render_multi_choose(ui::multi_choose_setting& value)
    {
        const std::string count = std::to_string(value.m_value.size()) + "/" + std::to_string(value.m_choices.size());
        group_header(value.m_name, value.m_is_expanded, count);
        const bool    has_choices = !value.m_choices.empty();
        const bool    is_expanded = value.m_is_expanded && has_choices;
        const ImGuiID chips_id    = ImGui::GetID("chips");
        if (!has_choices)
        {
            ui::common::reset_animation(chips_id, "margin", 0);
        }
        const float margin_target = is_expanded ? ui::common::scaled(10) : 0;
        const float margin        = ui::common::animate(chips_id, "margin", margin_target, ui::common::expansion_duration, margin_target);
        ImGui::Dummy({0, margin});
        const float         width = ImGui::GetContentRegionAvail().x;
        multi_choose_state& state = g_multi_choose_states[chips_id];
        if (!value.m_is_mounted)
        {
            state = {};
        }
        state.m_last_seen_frame = ImGui::GetFrameCount();
        if (is_expanded)
        {
            ImFont* const font          = ui::get_context().get_font(font_weight::regular);
            const float   font_size     = ui::common::scaled(ui::common::body_size);
            const float   pixel_density = ImGui::GetPixelDensity();
            if (state.m_width != width || state.m_font != font || state.m_font_size != font_size || state.m_pixel_density != pixel_density || state.m_choices != value.m_choices)
            {
                state.m_layout        = layout_chips(value, width);
                state.m_full_height   = chips_height(state.m_layout);
                state.m_choices       = value.m_choices;
                state.m_width         = width;
                state.m_font          = font;
                state.m_font_size     = font_size;
                state.m_pixel_density = pixel_density;
            }
        }
        const float                    full_height = state.m_full_height;
        const ui::common::reveal_block block       = ui::common::begin_reveal("chips", is_expanded, width, full_height, ui::common::expansion_duration, true, !value.m_is_mounted || !has_choices);
        if (block.m_factor <= 0)
        {
            state.m_should_reset_colors = true;
        }
        if (block.m_is_visible)
        {
            ui::common::content_scope visibility  = ui::common::content_scope(is_expanded);
            const bool                is_mounting = state.m_should_reset_colors;
            state.m_should_reset_colors           = false;
            const ImVec2 start                    = ImGui::GetCursorScreenPos();
            for (std::size_t index = 0; index < state.m_choices.size(); ++index)
            {
                const std::string& choice      = state.m_choices[index];
                const chip_layout& chip        = state.m_layout[index];
                const float        x           = start.x + chip.m_position.x;
                const float        y           = start.y + chip.m_position.y - ui::common::scaled(7) * (1 - block.m_factor);
                const float        chip_width  = chip.m_size.x;
                const float        chip_height = chip.m_size.y;
                ui::common::push_id(choice);
                ImGui::SetCursorScreenPos({x, y});
                const ImGuiID id = ImGui::GetID("chip");
                if (ImGui::InvisibleButton("chip", {chip_width, chip_height}))
                {
                    const std::vector<std::string>::iterator selected = std::ranges::find(value.m_value, choice);
                    if (selected == value.m_value.end())
                    {
                        value.m_value.push_back(choice);
                    }
                    else if (value.m_value.size() == 1 && !value.m_allow_empty)
                    {
                        state.m_error_chip  = id;
                        state.m_error_until = ImGui::GetTime() + 0.3;
                    }
                    else
                    {
                        value.m_value.erase(selected);
                    }
                }
                const bool  is_selected       = std::ranges::find(value.m_value, choice) != value.m_value.end();
                const bool  is_error          = state.m_error_chip == id && ImGui::GetTime() < state.m_error_until;
                const ImU32 text_target       = is_error ? common::error : (is_selected ? common::accent : (ImGui::IsItemHovered() ? common::text : common::text_dimmed));
                const ImU32 background_target = is_error ? common::chip_error : (is_selected ? common::chip_selected : common::chip_background);
                if (is_mounting)
                {
                    ui::common::reset_color_animation(id, "chip_text", text_target);
                }
                ImDrawList& draw_list = *ImGui::GetWindowDrawList();
                draw_list.AddRectFilled({x, y}, {x + chip_width, y + chip_height}, common::with_alpha(background_target), ui::common::scaled(3));
                draw_list.PushClipRect({x, y}, {x + chip_width, y + chip_height}, true);
                draw_list.AddText(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size), {x + ui::common::scaled(6), y + ui::common::scaled(3)}, ui::common::animate_color(id, "chip_text", text_target, text_target), choice.c_str(), nullptr, std::max(1.0f, chip_width - ui::common::scaled(12)));
                draw_list.PopClipRect();
                ImGui::PopID();
            }
            ImGui::GetWindowDrawList()->AddRectFilled(start, {start.x + ui::common::scaled(2), start.y + full_height}, common::with_alpha(common::accent));
            ui::common::finish_row(start, width, full_height);
        }
        ui::common::end_reveal(block);
    }

    void render_configurable(ui::configurable_setting& value)
    {
        ui::configurable_setting& group = value;
        if (group.m_hide_expand_control)
        {
            group.m_is_expanded = true;
        }
        group_header(group.m_name, group.m_is_expanded, {}, nullptr, !group.m_hide_expand_control);
        render_nested(group.m_settings, group.m_is_expanded);
    }

    void render_togglable(ui::togglable_setting& value)
    {
        ui::togglable_setting& group = value;
        if (!group.m_settings.empty() && group.m_settings.front()->m_type == ui::setting_type::boolean)
        {
            const std::shared_ptr<ui::boolean_setting> enabled = std::static_pointer_cast<ui::boolean_setting>(group.m_settings.front());
            std::function<void(float)>                 control = {};
            if (group.m_control)
            {
                control = [&group, callback = ui::common::share_callback(group.m_control), target = std::weak_ptr<ui::boolean_setting>(enabled)](float width)
                {
                    const std::function<void()> disable = [target]()
                    {
                        if (const std::shared_ptr<ui::boolean_setting> setting = target.lock())
                        {
                            setting->m_value = false;
                        }
                    };
                    callback(group.m_name, disable, width);
                };
            }
            group_header(group.m_name, group.m_is_expanded, {}, &enabled->m_value, group.m_settings.size() > 1, !group.m_is_mounted, control);
            render_nested(group.m_settings, group.m_is_expanded, 1);
        }
    }

    void clear_group_renderer_state()
    {
        g_choice_states.clear();
        g_multi_choose_states.clear();
    }

    void collect_group_renderer_state()
    {
        ui::common::collect_unused_states(g_choice_states);
        ui::common::collect_unused_states(g_multi_choose_states);
    }
}
