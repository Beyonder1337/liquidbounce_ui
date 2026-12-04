#pragma once

#include <unordered_map>

#include <imgui/imgui.h>

namespace ui::common
{
    template <typename state_map>
    void collect_unused_states(state_map& states)
    {
        const int frame = ImGui::GetFrameCount();
        if (frame % 120 == 0)
        {
            std::erase_if(states, [frame](const auto& entry)
            {
                return frame - entry.second.m_last_seen_frame > 600;
            });
        }
    }
}
