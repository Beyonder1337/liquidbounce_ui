#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <imgui/imgui.h>

#include "component.h"

namespace ui::hud
{
    inline constexpr float grid_size              = 10;
    inline constexpr float magnet_threshold       = 6;
    inline constexpr float minimum_component_size = 50;
    inline constexpr float transition_distance    = 10;

    enum class horizontal_anchor_zone
    {
        left,
        center,
        right
    };

    enum class vertical_anchor_zone
    {
        upper,
        center,
        lower
    };

    struct editor_element
    {
        std::string_view m_id       = {};
        ImVec2           m_position = {};
        ImVec2           m_size     = {};
    };

    struct drag_state
    {
        bool                     m_is_dragging           = false;
        std::string              m_component_id          = {};
        int                      m_button                = -1;
        ImVec2                   m_pointer_center_offset = {};
        horizontal_anchor_zone   m_horizontal_zone       = horizontal_anchor_zone::left;
        vertical_anchor_zone     m_vertical_zone         = vertical_anchor_zone::upper;
        std::optional<float>     m_vertical_guide        = {};
        std::optional<float>     m_horizontal_guide      = {};
        std::vector<std::string> m_magnetic_target_ids   = {};
    };

    void              render_editor(bool is_active);
    void              unmount_editor();
    const drag_state& get_drag_state();
    void              cancel_drag();
    void              update_drag(std::span<const editor_element> elements, bool is_in_editor);
    void              begin_drag(hud::component& component, ImVec2 size, ImVec2 position);
    void              render_component_overlay(const hud::component& component, ImVec2 size, ImVec2 position, float opacity);
    void              render_component_toolbar(hud::component& component, ImVec2 minimum, ImVec2 maximum, bool is_dragging, bool is_active, float opacity);
}
