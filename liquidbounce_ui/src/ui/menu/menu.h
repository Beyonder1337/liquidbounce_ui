#pragma once

#include <imgui/imgui.h>

namespace ui::menu
{
    inline bool     g_is_visible = true;
    inline ImGuiKey g_toggle_key = ImGuiKey_Insert;

    void init();
    bool render();
    bool is_click_gui_active();
    bool is_configs_active();
}
