#pragma once

#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "ui/catalog.h"

namespace ui::widgets
{
    std::string                           modifier_text(const std::vector<ui::bind_modifier>& modifiers);
    std::string                           bind_text(ImGuiKey key, const std::vector<ui::bind_modifier>& modifiers = {});
    bool                                  is_key_capturing();
    bool                                  is_key_capture_blocking_input();
    bool                                  is_key_capture_target(const ui::setting& value);
    const std::vector<ui::bind_modifier>& key_capture_modifiers();
    void                                  cancel_key_capture();
    void                                  record_key_capture_press(ImGuiKey key);
    void                                  update_key_capture(bool is_gui_visible);
    void                                  mark_key_capture_interaction();
    void                                  toggle_key_capture(ui::setting& value, ImVec2 minimum, ImVec2 maximum);
    void                                  submit_key_capture_target(const ui::setting& value, ImVec2 minimum, ImVec2 maximum);
}
