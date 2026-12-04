#include "view.h"

#include <algorithm>
#include <cstddef>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/callback.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "renderers.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::settings
{
    namespace
    {
        bool   g_is_setting_visible        = true;
        bool   g_is_module_enabled         = true;
        float* g_setting_height_correction = nullptr;

        float estimate_height(const ui::setting& value, float width);

        float estimate_height(const ui::setting_list& values, float width, std::size_t first = 0)
        {
            float height = 0;
            for (std::size_t index = first; index < values.size(); ++index)
            {
                height += estimate_height(*values[index], width);
            }
            return height;
        }

        float estimate_height(const ui::setting& value, float width)
        {
            switch (value.m_type)
            {
                case ui::setting_type::label:        return ui::common::scaled(ui::common::body_size + 14);
                case ui::setting_type::boolean:      return ui::common::scaled(ui::common::setting_height + 14);
                case ui::setting_type::float_value:
                case ui::setting_type::float_range:
                case ui::setting_type::int_value:
                case ui::setting_type::int_range:    return ui::common::scaled(ui::common::body_size + 36);
                case ui::setting_type::text:
                case ui::setting_type::vector2_f:
                case ui::setting_type::vector3_f:    return ui::common::scaled(ui::common::body_size * 2 + 29);
                case ui::setting_type::color:        return ui::common::scaled(32 + (value.m_is_expanded ? ui::common::body_size * 8 + 10 : 0));
                case ui::setting_type::bind:         return ui::common::scaled(ui::common::body_size * 2 + 22);
                case ui::setting_type::button:
                case ui::setting_type::key:
                case ui::setting_type::choose:       return ui::common::scaled(38);
                case ui::setting_type::multi_choose: return ui::common::scaled(ui::common::setting_height + 14) + (value.m_is_expanded && !static_cast<const ui::multi_choose_setting&>(value).m_choices.empty() ? ui::common::scaled(10) + multi_choose_height(static_cast<const ui::multi_choose_setting&>(value), width) : 0);
                case ui::setting_type::configurable: return ui::common::scaled(ui::common::setting_height + 14) + ((value.m_is_expanded || static_cast<const ui::configurable_setting&>(value).m_hide_expand_control) ? ui::common::scaled(10) + estimate_height(static_cast<const ui::configurable_setting&>(value).m_settings, width - ui::common::scaled(9)) : 0);
                case ui::setting_type::togglable:    return ui::common::scaled(ui::common::setting_height + 14) + (value.m_is_expanded ? ui::common::scaled(10) + estimate_height(static_cast<const ui::togglable_setting&>(value).m_settings, width - ui::common::scaled(9), 1) : 0);
                case ui::setting_type::choice:
                {
                    const ui::choice_setting& choice = static_cast<const ui::choice_setting&>(value);
                    const auto                mode   = std::ranges::find(choice.m_modes, choice.m_active, &ui::choice_setting::mode::m_name);
                    return ui::common::scaled(38) + (choice.m_is_expanded && mode != choice.m_modes.end() ? ui::common::scaled(10) + estimate_height(mode->m_settings, width - ui::common::scaled(9)) : 0);
                }
            }
            return ui::common::scaled(ui::common::setting_height + 14);
        }

        void unmount_setting(ui::setting& value)
        {
            value.m_is_mounted = false;
            switch (value.m_type)
            {
                case ui::setting_type::configurable: unmount_settings(static_cast<ui::configurable_setting&>(value).m_settings); break;
                case ui::setting_type::togglable:    unmount_settings(static_cast<ui::togglable_setting&>(value).m_settings); break;
                case ui::setting_type::choice:
                    cancel_choice_transition(static_cast<ui::choice_setting&>(value));
                    for (ui::choice_setting::mode& mode : static_cast<ui::choice_setting&>(value).m_modes)
                    {
                        unmount_settings(mode.m_settings);
                    }
                    break;
                default: break;
            }
        }

        void render_setting(ui::setting& value, bool is_visible)
        {
            is_visible &= g_is_setting_visible;
            if (!is_visible && !value.m_is_mounted)
            {
                return;
            }
            ImGui::PushFont(ui::get_context().get_font(font_weight::medium), ui::common::scaled(ui::common::body_size));
            ui::common::push_id(value.m_name);
            const ImVec2                 start       = ImGui::GetCursorScreenPos();
            const float                  width       = ImGui::GetContentRegionAvail().x;
            const ImGuiID                row_id      = ImGui::GetID("row");
            const ImGuiID                height_id   = ImGui::GetID("row_height");
            ui::common::row_layout_scope layout      = {start, width};
            const bool                   is_mounting = !value.m_is_mounted;
            if (is_mounting)
            {
                ui::common::reset_animation(row_id, "appearance", 0);
                ui::common::cache_height(height_id, estimate_height(value, width));
            }
            const float appearance = ui::common::animate(row_id, "appearance", is_visible ? 1.0f : 0.0f, ui::common::expansion_duration);
            if (!is_visible && appearance <= 0)
            {
                unmount_setting(value);
                ImGui::PopID();
                ImGui::PopFont();
                return;
            }
            float full_height = ui::common::cached_height(height_id, -1.0f);
            if (full_height < 0)
            {
                full_height = estimate_height(value, width);
                ui::common::cache_height(height_id, full_height);
            }
            if (appearance < 1)
            {
                ImGui::PushClipRect(start, {start.x + width, start.y + full_height * appearance}, true);
            }
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * appearance);
            ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
            const bool previous_visibility     = g_is_setting_visible;
            float      child_height_correction = 0;
            float*     previous_correction     = g_setting_height_correction;
            g_is_setting_visible               = is_visible;
            g_setting_height_correction        = &child_height_correction;
            {
                ui::common::content_scope visibility = ui::common::content_scope(is_visible);
                ui::common::space(7);
                switch (value.m_type)
                {
                    case ui::setting_type::label: render_label(static_cast<const ui::label_setting&>(value)); break;
                    case ui::setting_type::button:
                        ImGui::BeginDisabled(!g_is_module_enabled);
                        render_button(static_cast<ui::button_setting&>(value));
                        ImGui::EndDisabled();
                        break;
                    case ui::setting_type::boolean:      render_boolean(static_cast<ui::boolean_setting&>(value)); break;
                    case ui::setting_type::float_value:  render_float(static_cast<ui::float_setting&>(value)); break;
                    case ui::setting_type::float_range:  render_float_range(static_cast<ui::float_range_setting&>(value)); break;
                    case ui::setting_type::int_value:    render_int(static_cast<ui::int_setting&>(value)); break;
                    case ui::setting_type::int_range:    render_int_range(static_cast<ui::int_range_setting&>(value)); break;
                    case ui::setting_type::text:         render_text(static_cast<ui::text_setting&>(value)); break;
                    case ui::setting_type::color:        render_color(static_cast<ui::color_setting&>(value)); break;
                    case ui::setting_type::choose:       render_choose(static_cast<ui::choose_setting&>(value)); break;
                    case ui::setting_type::multi_choose: render_multi_choose(static_cast<ui::multi_choose_setting&>(value)); break;
                    case ui::setting_type::choice:       render_choice(static_cast<ui::choice_setting&>(value)); break;
                    case ui::setting_type::configurable: render_configurable(static_cast<ui::configurable_setting&>(value)); break;
                    case ui::setting_type::togglable:    render_togglable(static_cast<ui::togglable_setting&>(value)); break;
                    case ui::setting_type::bind:         render_bind(static_cast<ui::bind_setting&>(value)); break;
                    case ui::setting_type::key:          render_key(static_cast<ui::key_setting&>(value)); break;
                    case ui::setting_type::vector2_f:
                    case ui::setting_type::vector3_f:    render_vector(value); break;
                    default:                             break;
                }
                ui::common::space(7);
            }
            g_is_setting_visible        = previous_visibility;
            g_setting_height_correction = previous_correction;
            if (is_mounting || appearance >= 1)
            {
                full_height = std::max(0.0f, ImGui::GetCursorScreenPos().y - start.y);
                if (is_mounting)
                {
                    full_height += child_height_correction;
                    if (value.m_is_expanded && (value.m_type == ui::setting_type::color || (value.m_type == ui::setting_type::multi_choose && !static_cast<const ui::multi_choose_setting&>(value).m_choices.empty())))
                    {
                        full_height = std::max(full_height, estimate_height(value, width));
                    }
                }
                ui::common::cache_height(height_id, full_height);
            }
            ImGui::PopStyleVar(2);
            if (appearance < 1)
            {
                ImGui::PopClipRect();
            }
            layout.finish(full_height * appearance);
            if (previous_correction)
            {
                *previous_correction += full_height - (ImGui::GetCursorScreenPos().y - start.y);
            }
            ImGui::PopID();
            ImGui::PopFont();
            value.m_is_mounted = true;
        }
    }

    void clear_cached_state()
    {
        ui::common::clear_layout_state();
        clear_group_renderer_state();
        clear_color_renderer_state();
        clear_binding_renderer_state();
        g_is_setting_visible        = true;
        g_is_module_enabled         = true;
        g_setting_height_correction = nullptr;
    }

    void collect_cached_state()
    {
        ui::common::collect_layout_state();
        collect_group_renderer_state();
        collect_color_renderer_state();
        collect_binding_renderer_state();
    }

    void unmount_settings(const ui::setting_list& values, std::size_t first)
    {
        for (std::size_t index = first; index < values.size(); ++index)
        {
            unmount_setting(*values[index]);
        }
    }

    void render_settings(const ui::setting_list& values, bool is_visible, std::size_t first, bool is_module_enabled)
    {
        common::callback_scope callbacks         = {};
        const ui::setting_list submitted         = values;
        const bool             previous_enabled  = g_is_module_enabled;
        g_is_module_enabled                     &= is_module_enabled;
        for (std::size_t index = first; index < submitted.size(); ++index)
        {
            render_setting(*submitted[index], is_visible);
        }
        g_is_module_enabled = previous_enabled;
    }
}
