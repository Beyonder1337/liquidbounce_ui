#include "binding.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "../common/layout.h"
#include "../runtime.h"
#include "state.h"
#include "text_input.h"
#include "ui/catalog.h"

namespace ui::widgets
{
    namespace
    {
        struct capture_state
        {
            ui::setting*                   m_setting           = nullptr;
            int                            m_start_frame       = 0;
            int                            m_visible_frame     = -1;
            ImGuiID                        m_input_owner       = 0;
            std::vector<ui::bind_modifier> m_modifiers         = {};
            std::vector<ImGuiKey>          m_presses           = {};
            ImGuiKey                       m_last_modifier     = ImGuiKey_None;
            double                         m_modifier_deadline = 0;
            ImVec2                         m_button_minimum    = {};
            ImVec2                         m_button_maximum    = {};
        };

        capture_state        g_capture               = {};
        int                  g_capture_event_frame   = -1;
        std::optional<ImU32> g_pending_capture_event = {};

        void collect_capture_events()
        {
            if (!g_pending_capture_event || !ImGui::GetCurrentContext())
            {
                return;
            }
            const ImVector<ImGuiInputEvent>& queued = ImGui::GetCurrentContext()->InputEventsQueue;
            if (std::ranges::none_of(queued, [](const ImGuiInputEvent& event)
            {
                return event.EventId == *g_pending_capture_event;
            }))
            {
                g_capture_event_frame = ImGui::GetFrameCount();
                g_pending_capture_event.reset();
            }
        }

        void reserve_capture_keys()
        {
            for (int index = ImGuiKey_NamedKey_BEGIN; index < ImGuiKey_GamepadStart; ++index)
            {
                ImGui::SetKeyOwner(static_cast<ImGuiKey>(index), g_capture.m_input_owner);
            }
        }

        void release_capture_keys()
        {
            if (g_capture.m_input_owner == 0 || !ImGui::GetCurrentContext())
            {
                return;
            }
            const ImVector<ImGuiInputEvent>& queued = ImGui::GetCurrentContext()->InputEventsQueue;
            if (!queued.empty())
            {
                g_pending_capture_event = queued.back().EventId;
            }
            for (int index = ImGuiKey_NamedKey_BEGIN; index < ImGuiKey_GamepadStart; ++index)
            {
                const ImGuiKey key = static_cast<ImGuiKey>(index);
                if (ImGui::GetKeyOwner(key) == g_capture.m_input_owner)
                {
                    ImGui::SetKeyOwner(key, ImGuiKeyOwner_NoOwner, ui::is_input_down(key) ? ImGuiInputFlags_LockUntilRelease : ImGuiInputFlags_None);
                }
            }
        }

        std::optional<ui::bind_modifier> modifier_for_key(ImGuiKey key)
        {
            switch (key)
            {
                case ImGuiKey_LeftShift:
                case ImGuiKey_RightShift: return ui::bind_modifier::shift;
                case ImGuiKey_LeftCtrl:
                case ImGuiKey_RightCtrl:  return ui::bind_modifier::control;
                case ImGuiKey_LeftAlt:
                case ImGuiKey_RightAlt:   return ui::bind_modifier::alt;
                case ImGuiKey_LeftSuper:
                case ImGuiKey_RightSuper: return ui::bind_modifier::super;
                default:                  return {};
            }
        }

        void commit_capture(ImGuiKey key)
        {
            if (g_capture.m_setting->m_type == ui::setting_type::bind)
            {
                ui::bind_setting& bind = static_cast<ui::bind_setting&>(*g_capture.m_setting);
                bind.m_bound_key       = key;
                bind.m_modifiers       = key == ImGuiKey_None ? std::vector<ui::bind_modifier>{} : g_capture.m_modifiers;
                if (const std::optional<ui::bind_modifier> modifier = modifier_for_key(key))
                {
                    std::erase(bind.m_modifiers, *modifier);
                }
            }
            else
            {
                static_cast<ui::key_setting&>(*g_capture.m_setting).m_bound_key = key;
            }
            release_capture_keys();
            g_capture             = {};
            g_capture_event_frame = ImGui::GetFrameCount();
        }

        void start_capture(ui::setting& value, ImVec2 minimum, ImVec2 maximum)
        {
            release_capture_keys();
            g_capture                  = {};
            g_capture.m_setting        = &value;
            g_capture.m_start_frame    = ImGui::GetFrameCount();
            g_capture.m_visible_frame  = ImGui::GetFrameCount();
            g_capture.m_input_owner    = ImGui::GetID("key_capture_input");
            g_capture.m_button_minimum = minimum;
            g_capture.m_button_maximum = maximum;
            g_capture_event_frame      = ImGui::GetFrameCount();
            reserve_capture_keys();
        }
    }

    std::string modifier_text(const std::vector<ui::bind_modifier>& modifiers)
    {
        std::string result = {};
        for (const ui::bind_modifier modifier : modifiers)
        {
            switch (modifier)
            {
                case ui::bind_modifier::shift:   result += "Shift + "; break;
                case ui::bind_modifier::control: result += "Ctrl + "; break;
                case ui::bind_modifier::alt:     result += "Alt + "; break;
                case ui::bind_modifier::super:   result += "\xE2\x8A\x9E + "; break;
            }
        }
        return result;
    }

    std::string bind_text(ImGuiKey key, const std::vector<ui::bind_modifier>& modifiers)
    {
        return key == ImGuiKey_None ? "None" : modifier_text(modifiers) + ImGui::GetKeyName(key);
    }

    bool is_key_capturing()
    {
        return g_capture.m_setting != nullptr;
    }

    void clear_key_capture_state()
    {
        release_capture_keys();
        g_capture             = {};
        g_capture_event_frame = -1;
        g_pending_capture_event.reset();
    }

    bool is_key_capture_blocking_input()
    {
        return is_key_capturing() || g_pending_capture_event.has_value() || g_capture_event_frame == ImGui::GetFrameCount();
    }

    bool is_key_capture_target(const ui::setting& value)
    {
        return g_capture.m_setting == &value;
    }

    const std::vector<ui::bind_modifier>& key_capture_modifiers()
    {
        return g_capture.m_modifiers;
    }

    void cancel_key_capture()
    {
        if (g_capture.m_setting)
        {
            release_capture_keys();
            g_capture             = {};
            g_capture_event_frame = ImGui::GetFrameCount();
        }
    }

    void record_key_capture_press(ImGuiKey key)
    {
        if (g_capture.m_setting && key != ImGuiKey_None && ui::is_supported_key(key))
        {
            g_capture.m_presses.push_back(key);
        }
    }

    void update_key_capture(bool is_gui_visible)
    {
        collect_capture_events();
        if (!g_capture.m_setting)
        {
            return;
        }
        if (!is_gui_visible || ImGui::GetIO().AppFocusLost || (is_editing_input() && ImGui::GetFrameCount() > g_capture.m_start_frame) || g_capture.m_visible_frame != ImGui::GetFrameCount())
        {
            cancel_key_capture();
            return;
        }
        if (ImGui::GetFrameCount() <= g_capture.m_start_frame)
        {
            return;
        }
        const bool            is_full_bind   = g_capture.m_setting->m_type == ui::setting_type::bind;
        const ImVec2          mouse          = ImGui::GetIO().MousePos;
        const bool            is_over_button = mouse.x >= g_capture.m_button_minimum.x && mouse.x < g_capture.m_button_maximum.x && mouse.y >= g_capture.m_button_minimum.y && mouse.y < g_capture.m_button_maximum.y;
        std::vector<ImGuiKey> presses        = std::move(g_capture.m_presses);
        g_capture.m_presses.clear();
        if (presses.empty())
        {
            constexpr std::array modifier_keys = std::to_array({ImGuiKey_LeftCtrl, ImGuiKey_LeftShift, ImGuiKey_LeftAlt, ImGuiKey_LeftSuper, ImGuiKey_RightCtrl, ImGuiKey_RightShift, ImGuiKey_RightAlt, ImGuiKey_RightSuper});
            if (is_full_bind)
            {
                for (const ImGuiKey key : modifier_keys)
                {
                    if (ui::is_input_pressed(key))
                    {
                        presses.push_back(key);
                    }
                }
            }
            for (int index = ImGuiKey_NamedKey_BEGIN; index < ImGuiKey_GamepadStart; ++index)
            {
                const ImGuiKey key = static_cast<ImGuiKey>(index);
                if (ui::is_input_pressed(key) && (!is_full_bind || !modifier_for_key(key)))
                {
                    presses.push_back(key);
                }
            }
            for (int button = 0; button < 5; ++button)
            {
                const ImGuiKey key = static_cast<ImGuiKey>(ImGuiKey_MouseLeft + button);
                if (ui::is_input_pressed(key))
                {
                    presses.push_back(key);
                }
            }
        }
        for (const ImGuiKey key : presses)
        {
            if (key == ImGuiKey_MouseLeft && is_over_button)
            {
                continue;
            }
            if (key == ImGuiKey_Escape)
            {
                commit_capture(ImGuiKey_None);
                return;
            }
            if (const std::optional<ui::bind_modifier> modifier = modifier_for_key(key); is_full_bind && modifier)
            {
                if (std::ranges::find(g_capture.m_modifiers, *modifier) == g_capture.m_modifiers.end())
                {
                    g_capture.m_modifiers.push_back(*modifier);
                }
                g_capture.m_last_modifier     = key;
                g_capture.m_modifier_deadline = ImGui::GetTime() + 1;
                continue;
            }
            commit_capture(key);
            return;
        }
        if (g_capture.m_last_modifier != ImGuiKey_None && ImGui::GetTime() >= g_capture.m_modifier_deadline)
        {
            commit_capture(g_capture.m_last_modifier);
        }
    }

    void mark_key_capture_interaction()
    {
        g_capture_event_frame = ImGui::GetFrameCount();
    }

    void toggle_key_capture(ui::setting& value, ImVec2 minimum, ImVec2 maximum)
    {
        if (is_key_capture_target(value))
        {
            commit_capture(ImGuiKey_None);
        }
        else
        {
            start_capture(value, minimum, maximum);
        }
    }

    void submit_key_capture_target(const ui::setting& value, ImVec2 minimum, ImVec2 maximum)
    {
        if (is_key_capture_target(value))
        {
            g_capture.m_button_minimum = minimum;
            g_capture.m_button_maximum = maximum;
            reserve_capture_keys();
            if (ui::common::is_content_visible() && ImGui::IsRectVisible(minimum, maximum))
            {
                g_capture.m_visible_frame = ImGui::GetFrameCount();
            }
        }
    }
}
