#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <imgui/imgui.h>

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
        struct magnetic_snap
        {
            float            m_center    = 0;
            float            m_guide     = 0;
            std::string_view m_target_id = {};
        };

        drag_state current_drag = {};

        std::optional<magnetic_snap> find_snap(float center, float size, float viewport, bool horizontal, std::span<const editor_element> elements, std::string_view component_id)
        {
            const float                  middle   = viewport / 2;
            std::optional<magnetic_snap> closest  = {};
            float                        distance = magnet_threshold + 1;
            if (std::abs(middle - center) <= magnet_threshold)
            {
                closest  = magnetic_snap{middle, middle, {}};
                distance = std::abs(middle - center);
            }
            const std::array dragged = std::to_array({center - size / 2, center, center + size / 2});
            for (const editor_element& element : elements)
            {
                if (element.m_id == component_id)
                {
                    continue;
                }
                const float      start  = horizontal ? element.m_position.x : element.m_position.y;
                const float      extent = horizontal ? element.m_size.x : element.m_size.y;
                const std::array points = std::to_array({start, start + extent / 2, start + extent});
                for (const float point : points)
                {
                    for (const float dragged_point : dragged)
                    {
                        const float delta = point - dragged_point;
                        const float next  = center + delta;
                        if (std::abs(delta) > magnet_threshold || std::abs(delta) >= distance || next - size / 2 < 0 || next + size / 2 > viewport)
                        {
                            continue;
                        }
                        distance = std::abs(delta);
                        closest  = magnetic_snap{next, point, element.m_id};
                    }
                }
            }
            return closest;
        }

        alignment calculate_alignment(ImVec2 size, ImVec2 viewport, ImVec2 cursor, std::span<const editor_element> elements, bool ignore_grid, drag_state& state)
        {
            state.m_horizontal_zone                       = cursor.x < viewport.x / 3 ? horizontal_anchor_zone::left : (cursor.x > viewport.x * 2 / 3 ? horizontal_anchor_zone::right : horizontal_anchor_zone::center);
            state.m_vertical_zone                         = cursor.y < viewport.y / 3 ? vertical_anchor_zone::upper : (cursor.y > viewport.y * 2 / 3 ? vertical_anchor_zone::lower : vertical_anchor_zone::center);
            const ImVec2                       center     = {cursor.x + state.m_pointer_center_offset.x, cursor.y + state.m_pointer_center_offset.y};
            const std::optional<magnetic_snap> horizontal = ignore_grid ? std::nullopt : find_snap(center.x, size.x, viewport.x, true, elements, state.m_component_id);
            const std::optional<magnetic_snap> vertical   = ignore_grid ? std::nullopt : find_snap(center.y, size.y, viewport.y, false, elements, state.m_component_id);
            const float                        x          = horizontal ? horizontal->m_center : center.x;
            const float                        y          = vertical ? vertical->m_center : center.y;
            alignment                          result     = {};
            switch (state.m_horizontal_zone)
            {
                case horizontal_anchor_zone::left:
                    result.m_horizontal        = horizontal_alignment::left;
                    result.m_horizontal_offset = x - size.x / 2;
                    break;
                case horizontal_anchor_zone::center:
                    result.m_horizontal        = horizontal_alignment::center_translated;
                    result.m_horizontal_offset = x - viewport.x / 2;
                    break;
                case horizontal_anchor_zone::right:
                    result.m_horizontal        = horizontal_alignment::right;
                    result.m_horizontal_offset = viewport.x - x - size.x / 2;
                    break;
            }
            switch (state.m_vertical_zone)
            {
                case vertical_anchor_zone::upper:
                    result.m_vertical        = vertical_alignment::top;
                    result.m_vertical_offset = y - size.y / 2;
                    break;
                case vertical_anchor_zone::center:
                    result.m_vertical        = vertical_alignment::center_translated;
                    result.m_vertical_offset = y - viewport.y / 2;
                    break;
                case vertical_anchor_zone::lower:
                    result.m_vertical        = vertical_alignment::bottom;
                    result.m_vertical_offset = viewport.y - y - size.y / 2;
                    break;
            }
            if (!ignore_grid && !horizontal)
            {
                result.m_horizontal_offset = std::floor(result.m_horizontal_offset / grid_size + 0.5f) * grid_size;
            }
            if (!ignore_grid && !vertical)
            {
                result.m_vertical_offset = std::floor(result.m_vertical_offset / grid_size + 0.5f) * grid_size;
            }
            const ImVec2 position = component_position(result, size, viewport);
            switch (result.m_horizontal)
            {
                case horizontal_alignment::left:              result.m_horizontal_offset = position.x; break;
                case horizontal_alignment::right:             result.m_horizontal_offset = viewport.x - position.x - size.x; break;
                case horizontal_alignment::center_translated: result.m_horizontal_offset = position.x + size.x / 2 - viewport.x / 2; break;
                case horizontal_alignment::center:            break;
            }
            switch (result.m_vertical)
            {
                case vertical_alignment::top:               result.m_vertical_offset = position.y; break;
                case vertical_alignment::bottom:            result.m_vertical_offset = viewport.y - position.y - size.y; break;
                case vertical_alignment::center_translated: result.m_vertical_offset = position.y + size.y / 2 - viewport.y / 2; break;
                case vertical_alignment::center:            break;
            }
            state.m_vertical_guide   = horizontal ? std::optional<float>(horizontal->m_guide) : std::nullopt;
            state.m_horizontal_guide = vertical ? std::optional<float>(vertical->m_guide) : std::nullopt;
            state.m_magnetic_target_ids.clear();
            for (const std::optional<magnetic_snap>& snap : {horizontal, vertical})
            {
                if (snap && !snap->m_target_id.empty() && std::ranges::find(state.m_magnetic_target_ids, snap->m_target_id) == state.m_magnetic_target_ids.end())
                {
                    state.m_magnetic_target_ids.emplace_back(snap->m_target_id);
                }
            }
            return result;
        }
    }

    const drag_state& get_drag_state()
    {
        return current_drag;
    }

    void cancel_drag()
    {
        current_drag = {};
    }

    void update_drag(std::span<const editor_element> elements, bool is_in_editor)
    {
        if (!current_drag.m_is_dragging)
        {
            return;
        }
        hud::component* component = ui::get_component(current_drag.m_component_id);
        const auto      found     = std::ranges::find(elements, current_drag.m_component_id, &editor_element::m_id);
        if (!is_in_editor || ImGui::GetIO().AppFocusLost || !component || !component->m_is_enabled || found == elements.end() || !ImGui::IsMouseDown(current_drag.m_button))
        {
            cancel_drag();
            return;
        }
        if (!ImGui::IsMousePosValid())
        {
            return;
        }
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        const float          scale    = get_context().get_scale();
        const ImVec2         cursor   = {(ImGui::GetIO().MousePos.x - viewport.Pos.x) / scale, (ImGui::GetIO().MousePos.y - viewport.Pos.y) / scale};
        component->m_alignment        = calculate_alignment(found->m_size, {viewport.Size.x / scale, viewport.Size.y / scale}, cursor, elements, ui::is_input_down(ImGuiKey_LeftShift), current_drag);
    }

    void begin_drag(hud::component& component, ImVec2 size, ImVec2 position)
    {
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        const float          scale    = get_context().get_scale();
        const ImVec2         extent   = ui::common::scaled(size.x, size.y);
        ImGui::InvisibleButton("content", extent, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
        for (const int button : {ImGuiMouseButton_Left, ImGuiMouseButton_Middle})
        {
            if (ImGui::IsItemClicked(button) && !current_drag.m_is_dragging)
            {
                if (button == ImGuiMouseButton_Left)
                {
                    ui::bring_component_to_front(component.m_id);
                }
                current_drag                         = {};
                current_drag.m_is_dragging           = true;
                current_drag.m_component_id          = component.m_id;
                current_drag.m_button                = button;
                const ImVec2 cursor                  = {(ImGui::GetIO().MousePos.x - viewport.Pos.x) / scale, (ImGui::GetIO().MousePos.y - viewport.Pos.y) / scale};
                current_drag.m_pointer_center_offset = {position.x + size.x / 2 - cursor.x, position.y + size.y / 2 - cursor.y};
                current_drag.m_horizontal_zone       = cursor.x < viewport.Size.x / scale / 3 ? horizontal_anchor_zone::left : (cursor.x > viewport.Size.x / scale * 2 / 3 ? horizontal_anchor_zone::right : horizontal_anchor_zone::center);
                current_drag.m_vertical_zone         = cursor.y < viewport.Size.y / scale / 3 ? vertical_anchor_zone::upper : (cursor.y > viewport.Size.y / scale * 2 / 3 ? vertical_anchor_zone::lower : vertical_anchor_zone::center);
            }
        }
    }
}
