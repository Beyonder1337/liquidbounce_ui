#pragma once

#include <string>

#include <imgui/imgui.h>

namespace ui
{
    struct category;
}

namespace ui::menu
{
    struct category_panel_state
    {
        std::string  m_category_name             = {};
        ImVec2       m_position                  = {};
        ImVec2       m_drag_offset               = {};
        bool         m_is_expanded               = false;
        bool         m_is_body_visible           = false;
        bool         m_is_scroll_animating       = false;
        bool         m_show_grid                 = false;
        bool         m_is_scroll_restore_pending = false;
        int          m_drag_button               = -1;
        unsigned int m_z_order                   = 0;
        ImGuiID      m_scroll_window_id          = 0;
        float        m_scroll                    = 0;
        float        m_scroll_target             = 0;
        float        m_content_height            = 0;
        double       m_scroll_restore_until      = 0;
    };

    void render_category_panel(ui::category& category, category_panel_state& state, unsigned int& z_order, bool is_mounting, bool is_visible);
}
