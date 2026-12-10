#include "hud.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../runtime.h"
#include "component.h"
#include "components.h"
#include "editor.h"
#include "ui/context.h"

namespace ui::hud
{
    namespace
    {
        struct component_bounds
        {
            ImVec2 m_position = {};
            ImVec2 m_size     = {};
        };

        struct prepared_component
        {
            component* m_component = nullptr;
            ImVec2     m_size      = {};
        };

        std::unordered_map<std::string, component_bounds> component_bounds_by_id = {};
        std::vector<prepared_component>                   prepared_frames        = {};
        std::vector<editor_element>                       drag_targets           = {};

        bool begin_component(hud::component& component, ImVec2 size, ImVec2 position, bool is_in_editor, float editor_opacity)
        {
            const ImGuiViewport& viewport = *ImGui::GetMainViewport();
            const float          scale    = get_context().get_scale();
            position.x                    = std::clamp(position.x, 0.0f, std::max(0.0f, viewport.Size.x / scale - size.x));
            position.y                    = std::clamp(position.y, 0.0f, std::max(0.0f, viewport.Size.y / scale - size.y));
            const ImVec2 start            = {viewport.Pos.x + ui::common::scaled(position.x), viewport.Pos.y + ui::common::scaled(position.y)};
            const ImVec2 extent           = ui::common::scaled(size.x, size.y);
            ImGui::SetNextWindowPos(start);
            ImGui::SetNextWindowSize(extent);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            const std::string          name     = ui::common::window_name("##hud_component_", component.m_id);
            const bool                 editable = is_in_editor && component.m_is_enabled && !ImGui::GetIO().AppFocusLost;
            constexpr ImGuiWindowFlags flags    = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
            const bool                 visible  = ImGui::Begin(name.c_str(), nullptr, flags | (editable ? 0 : ImGuiWindowFlags_NoInputs));
            ui::common::bring_window_to_front();
            if (visible && editable)
            {
                begin_drag(component, size, position);
            }
            if (visible && editor_opacity > 0)
            {
                render_component_overlay(component, size, position, editor_opacity);
            }
            return visible;
        }
    }

    ImVec2 component_position(const alignment& value, ImVec2 size, ImVec2 viewport)
    {
        ImVec2 result = {value.m_horizontal_offset, value.m_vertical_offset};
        switch (value.m_horizontal)
        {
            case horizontal_alignment::left:              break;
            case horizontal_alignment::right:             result.x = viewport.x - size.x - result.x; break;
            case horizontal_alignment::center:            result.x += viewport.x / 2; break;
            case horizontal_alignment::center_translated: result.x += (viewport.x - size.x) / 2; break;
        }
        switch (value.m_vertical)
        {
            case vertical_alignment::top:               break;
            case vertical_alignment::bottom:            result.y = viewport.y - size.y - result.y; break;
            case vertical_alignment::center:            result.y += viewport.y / 2; break;
            case vertical_alignment::center_translated: result.y += (viewport.y - size.y) / 2; break;
        }
        result.x = std::clamp(result.x, 0.0f, std::max(0.0f, viewport.x - size.x));
        result.y = std::clamp(result.y, 0.0f, std::max(0.0f, viewport.y - size.y));
        return result;
    }

    void init()
    {
        component_bounds_by_id.clear();
        prepared_frames.clear();
        drag_targets.clear();
        ui::hud::init_array_list();
        ui::hud::init_key_binds();
        ui::hud::init_keystrokes();
        ui::hud::init_notifications();
        cancel_drag();
    }

    void render(bool is_in_editor)
    {
        const ImGuiViewport& viewport         = *ImGui::GetMainViewport();
        const float          scale            = get_context().get_scale();
        const ImVec2         logical_viewport = {viewport.Size.x / scale, viewport.Size.y / scale};
        std::erase_if(component_bounds_by_id, [](const auto& entry)
        {
            return ui::get_component(entry.first) == nullptr;
        });
        std::vector<prepared_component>& frames  = prepared_frames;
        std::vector<editor_element>&     targets = drag_targets;
        frames.clear();
        targets.clear();
        frames.reserve(ui::g_hud_components.size());
        targets.reserve(ui::g_hud_components.size());
        for (hud::component& component : ui::g_hud_components)
        {
            ImVec2     size    = {};
            const bool enabled = component.m_is_enabled;
            switch (component.m_type)
            {
                case component_type::array_list:    size = ui::hud::prepare_array_list(enabled); break;
                case component_type::key_binds:     size = ui::hud::prepare_key_binds(enabled); break;
                case component_type::keystrokes:    size = ui::hud::prepare_keystrokes(enabled); break;
                case component_type::notifications: size = ui::hud::prepare_notifications(enabled); break;
            }
            if (component.m_type != component_type::array_list || size.x <= 0 || size.y <= 0)
            {
                size = {std::max(minimum_component_size, size.x), std::max(minimum_component_size, size.y)};
            }
            frames.push_back({&component, size});
            if (component.m_is_enabled)
            {
                targets.push_back({component.m_id, component_position(component.m_alignment, size, logical_viewport), size});
            }
        }
        update_drag(targets, is_in_editor);
        std::ranges::stable_sort(frames, [](const prepared_component& left, const prepared_component& right)
        {
            return left.m_component->m_z_index < right.m_component->m_z_index;
        });
        for (const prepared_component& frame : frames)
        {
            hud::component* component     = frame.m_component;
            const ImVec2    size          = frame.m_size;
            ImVec2          position      = component_position(component->m_alignment, size, logical_viewport);
            const auto [stored, inserted] = component_bounds_by_id.try_emplace(component->m_id, component_bounds{position, size});
            component_bounds& bounds      = stored->second;
            if (component->m_is_enabled)
            {
                bounds = {position, size};
            }
            else
            {
                position = bounds.m_position;
            }
            const ImGuiID animation = ui::common::animation_channel_id(component->m_id);
            if (inserted)
            {
                ui::common::reset_animation(animation, "hud_editor_visibility", 0);
            }
            const bool  editable = is_in_editor && component->m_is_enabled;
            const float opacity  = ui::common::animate(animation, "hud_editor_visibility", editable ? 1.0f : 0.0f, 0.2f);
            if (begin_component(*component, opacity > 0 ? bounds.m_size : size, position, is_in_editor, opacity))
            {
                const ImVec2 origin    = ImGui::GetWindowPos();
                ImDrawList&  draw_list = *ImGui::GetWindowDrawList();
                draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
                switch (component->m_type)
                {
                    case component_type::array_list:
                        ui::hud::render_array_list({viewport.Pos.x + ui::common::scaled(position.x), viewport.Pos.y + ui::common::scaled(position.y)}, size, draw_list);
                        break;
                    case component_type::key_binds:     ui::hud::render_key_binds(origin, draw_list); break;
                    case component_type::keystrokes:    ui::hud::render_keystrokes(origin, draw_list); break;
                    case component_type::notifications: ui::hud::render_notifications(origin, draw_list); break;
                }
                draw_list.PopClipRect();
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
            if (opacity > 0)
            {
                const ImVec2      minimum = {viewport.Pos.x + ui::common::scaled(position.x), viewport.Pos.y + ui::common::scaled(position.y)};
                const drag_state& drag    = get_drag_state();
                render_component_toolbar(*component, minimum, {minimum.x + ui::common::scaled(bounds.m_size.x), minimum.y + ui::common::scaled(bounds.m_size.y)}, drag.m_is_dragging && drag.m_component_id == component->m_id, editable, opacity);
            }
        }
    }
}
