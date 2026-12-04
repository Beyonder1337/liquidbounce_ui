#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ui::widgets
{
    void begin_dropdown_frame();
    void render_dropdown_popup(bool is_gui_visible);
    bool dropdown(const char* id, std::string_view name, std::string& value, const std::vector<std::string>& choices, float width = -1.0f, bool* is_context_clicked = nullptr);
}
