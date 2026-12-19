#include "text_input.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <string>

#include <imgui/imgui.h>

#include "../common/layout.h"
#include "../common/style.h"
#include "state.h"

namespace ui::widgets
{
    namespace
    {
        struct input_callback_state
        {
            std::string*           m_value     = nullptr;
            ImGuiInputTextCallback m_callback  = nullptr;
            void*                  m_user_data = nullptr;
        };

        int     editing_frame   = -1;
        ImGuiID active_input_id = 0;

        int resize_text(ImGuiInputTextCallbackData* data)
        {
            const input_callback_state& state = *static_cast<const input_callback_state*>(data->UserData);
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                std::string& value = *state.m_value;
                value.resize(static_cast<std::size_t>(data->BufTextLen));
                data->Buf = value.data();
            }
            else if (state.m_callback)
            {
                data->UserData = state.m_user_data;
                try
                {
                    return state.m_callback(data);
                }
                catch (const std::exception& error)
                {
                    std::fprintf(stderr, "UI input callback failed: %s\n", error.what());
                }
                catch (...)
                {
                    std::fputs("UI input callback failed\n", stderr);
                }
            }
            return 0;
        }
    }

    bool is_editing_input()
    {
        return ImGui::GetIO().WantTextInput || editing_frame == ImGui::GetFrameCount();
    }

    void clear_input_state()
    {
        ui::common::clear_active_item(active_input_id);
        active_input_id = 0;
        editing_frame   = -1;
    }

    void mark_input_editing()
    {
        editing_frame = ImGui::GetFrameCount();
    }

    bool text_input(const char* id, std::string& value, const char* hint, float width, bool is_inline, ImGuiInputTextFlags flags, float border_width, ImGuiInputTextCallback callback, void* user_data)
    {
        width = width < 0 ? ImGui::GetContentRegionAvail().x : width;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ui::common::scaled(is_inline ? 0 : 5, is_inline ? 0 : 5));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ui::common::scaled(3));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, is_inline ? IM_COL32(0, 0, 0, 0) : common::input_background);
        ImGui::SetNextItemWidth(std::max(1.0f, width));
        const std::string    label_id       = std::string("##") + id;
        const ImGuiKeyData&  escape         = ImGui::GetIO().KeysData[ImGuiKey_Escape - ImGuiKey_NamedKey_BEGIN];
        const bool           is_escaping    = escape.Down && escape.DownDuration == 0;
        const std::string    committed_text = is_escaping ? value : std::string{};
        input_callback_state callback_state = {&value, callback, user_data};
        ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
        const bool is_changed = ImGui::InputTextWithHint(label_id.c_str(), hint, value.data(), value.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, resize_text, &callback_state);
        ImGui::PopItemFlag();
        const bool is_cancelled = is_escaping && ImGui::IsItemDeactivated();
        if (is_cancelled)
        {
            value = committed_text;
        }
        if (ImGui::IsItemActive() || ImGui::IsItemDeactivated())
        {
            mark_input_editing();
        }
        if (ImGui::IsItemActive())
        {
            active_input_id = ImGui::GetItemID();
        }
        else if (active_input_id == ImGui::GetItemID())
        {
            active_input_id = 0;
        }
        const ImVec2 minimum = ImGui::GetItemRectMin();
        const ImVec2 maximum = ImGui::GetItemRectMax();
        if (!is_inline)
        {
            ImGui::GetWindowDrawList()->AddRectFilled({minimum.x, maximum.y - ui::common::scaled(border_width)}, maximum, common::with_alpha(common::accent));
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        return is_changed && !is_cancelled;
    }
}
