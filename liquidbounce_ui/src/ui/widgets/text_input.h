#pragma once
#include <string>

#include <imgui/imgui.h>

namespace ui::widgets
{
    bool is_editing_input();
    void mark_input_editing();
    bool text_input(const char* id, std::string& value, const char* hint, float width = -1.0f, bool is_inline = false, ImGuiInputTextFlags flags = 0, float border_width = 2.0f, ImGuiInputTextCallback callback = nullptr, void* user_data = nullptr);
}
