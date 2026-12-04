#include "layout.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <unordered_map>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "animation.h"
#include "panel_clip.h"
#include "state_cache.h"
#include "style.h"

namespace ui::common
{
    namespace
    {
        struct height_state
        {
            float m_height          = 0;
            int   m_last_seen_frame = -1;
        };

        bool                                      g_is_content_visible = true;
        std::unordered_map<ImGuiID, height_state> g_height_states      = {};
    }

    content_scope::content_scope(bool is_visible) : m_is_previously_visible(g_is_content_visible)
    {
        g_is_content_visible &= is_visible;
        ImGui::BeginDisabled(!g_is_content_visible);
    }

    content_scope::~content_scope()
    {
        ImGui::EndDisabled();
        g_is_content_visible = m_is_previously_visible;
    }

    content_indent_scope::content_indent_scope(float amount) : m_amount(amount)
    {
        ImGuiWindow& window      = *ImGui::GetCurrentWindow();
        m_previous_right         = window.WorkRect.Max.x;
        m_previous_content_right = window.ContentRegionRect.Max.x;
        ImGui::Indent(amount);
        window.WorkRect.Max.x          -= amount;
        window.ContentRegionRect.Max.x -= amount;
    }

    content_indent_scope::~content_indent_scope()
    {
        ImGuiWindow& window            = *ImGui::GetCurrentWindow();
        window.WorkRect.Max.x          = m_previous_right;
        window.ContentRegionRect.Max.x = m_previous_content_right;
        ImGui::Unindent(m_amount);
    }

    row_layout_scope::row_layout_scope(ImVec2 start, float width) : m_start(start), m_width(width)
    {
        const ImGuiWindow& window = *ImGui::GetCurrentWindow();
        m_previous_max            = window.DC.CursorMaxPos;
        m_previous_ideal_max      = window.DC.IdealMaxPos;
    }

    row_layout_scope::~row_layout_scope()
    {
        if (!m_is_finished)
        {
            ImGuiWindow& window    = *ImGui::GetCurrentWindow();
            window.DC.CursorMaxPos = m_previous_max;
            window.DC.IdealMaxPos  = m_previous_ideal_max;
        }
    }

    void row_layout_scope::finish(float height)
    {
        ImGuiWindow& window    = *ImGui::GetCurrentWindow();
        window.DC.CursorMaxPos = m_previous_max;
        window.DC.IdealMaxPos  = m_previous_ideal_max;
        finish_row(m_start, m_width, height);
        m_is_finished = true;
    }

    void push_id(std::string_view value)
    {
        ImGui::PushID(static_cast<int>(string_id(value)));
    }

    std::string window_name(std::string_view prefix, std::string_view identity)
    {
        constexpr std::array digits = std::to_array("0123456789abcdef");
        std::string          result = std::string(prefix);
        result.reserve(prefix.size() + identity.size() * 2);
        for (const unsigned char character : identity)
        {
            result.push_back(digits[character >> 4]);
            result.push_back(digits[character & 15]);
        }
        return result;
    }

    void bring_window_to_front(const char* name)
    {
        ImGuiWindow* window = name ? ImGui::FindWindowByName(name) : ImGui::GetCurrentWindow();
        if (window && window->Active)
        {
            ImGui::BringWindowToDisplayFront(window);
        }
    }

    void close_popup(ImGuiID id)
    {
        if (!ImGui::GetCurrentContext() || id == 0)
        {
            return;
        }
        const ImVector<ImGuiPopupData>& popups = ImGui::GetCurrentContext()->OpenPopupStack;
        for (int index = 0; index < popups.Size; ++index)
        {
            if (popups[index].PopupId == id)
            {
                ImGui::ClosePopupToLevel(index, false);
                return;
            }
        }
    }

    void clear_active_item(ImGuiID id)
    {
        if (id != 0 && ImGui::GetCurrentContext() && ImGui::GetActiveID() == id)
        {
            ImGui::ClearActiveID();
        }
    }

    bool previous_window_value(const char* name, ImGuiID id, float& value)
    {
        const ImGuiWindow* window = ImGui::FindWindowByName(name);
        if (!window || window->LastFrameActive != ImGui::GetFrameCount() - 1)
        {
            return false;
        }
        value = window->StateStorage.GetFloat(id, value);
        return true;
    }

    void label(std::string_view text)
    {
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        space(5);
    }

    void space(float height)
    {
        ImGui::Dummy(scaled(0, height));
    }

    void finish_row(ImVec2 start, float width, float height)
    {
        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy({width, height});
    }

    bool is_content_visible()
    {
        return g_is_content_visible;
    }

    float cached_height(ImGuiID id, float fallback)
    {
        const auto found = g_height_states.find(id);
        if (found == g_height_states.end())
        {
            return fallback;
        }
        found->second.m_last_seen_frame = ImGui::GetFrameCount();
        return found->second.m_height;
    }

    void cache_height(ImGuiID id, float height)
    {
        g_height_states[id] = {height, ImGui::GetFrameCount()};
    }

    void clear_layout_state()
    {
        g_height_states.clear();
    }

    void collect_layout_state()
    {
        collect_unused_states(g_height_states);
    }

    reveal_block begin_reveal(const char* id, bool is_open, float width, float estimated_height, float duration, bool is_slide, bool is_mounting)
    {
        const ImGuiID animation_id = ImGui::GetID(id);
        ImGui::PushID(id);
        reveal_block block      = {};
        block.m_height_id       = ImGui::GetID("full_height");
        block.m_width           = width;
        block.m_is_slide        = is_slide;
        const float full_height = is_slide ? estimated_height : cached_height(block.m_height_id, estimated_height);
        block.m_factor          = is_slide ? slide_progress(animation_id, is_open, is_mounting, duration) : animate(animation_id, "reveal", is_open ? 1.0f : 0.0f, duration);
        block.m_height          = full_height * block.m_factor;
        if (block.m_height > scaled(0.5f))
        {
            block.m_is_started = true;
            ImGui::SetNextWindowScroll({0, 0});
            block.m_is_visible = ImGui::BeginChild("content", {width, block.m_height}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
            block.m_start      = ImGui::GetCursorScreenPos();
            if (is_slide)
            {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * block.m_factor);
            }
        }
        else
        {
            ImGui::Dummy({width, 0});
        }
        return block;
    }

    void end_reveal(const reveal_block& block)
    {
        if (block.m_is_started)
        {
            if (block.m_is_visible && !block.m_is_slide)
            {
                const float measured = ImGui::GetCursorScreenPos().y - block.m_start.y;
                cache_height(block.m_height_id, std::max(measured, scaled(1)));
            }
            common::track_draw_list();
            if (block.m_is_slide)
            {
                ImGui::PopStyleVar();
            }
            ImGui::EndChild();
        }
        ImGui::PopID();
    }
}
