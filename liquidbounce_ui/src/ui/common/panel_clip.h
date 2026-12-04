#pragma once

#include <vector>

#include <imgui/imgui.h>

namespace ui::common
{
    class panel_clip_scope
    {
    public:
        panel_clip_scope(ImVec2 minimum, ImVec2 maximum, float rounding);
        ~panel_clip_scope();
        panel_clip_scope(const panel_clip_scope&)            = delete;
        panel_clip_scope& operator=(const panel_clip_scope&) = delete;

    private:
        friend void track_draw_list();
        void        clip_draw_list(ImDrawList& source) const;

        ImVec2                   m_minimum    = {};
        ImVec2                   m_maximum    = {};
        float                    m_rounding   = 0.0f;
        ImDrawList               m_outline    = ImGui::GetDrawListSharedData();
        std::vector<ImDrawList*> m_draw_lists = {};
    };

    void track_draw_list();
}
