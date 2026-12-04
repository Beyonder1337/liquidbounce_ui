#pragma once

#include <imgui/imgui.h>

#include "component.h"
#include "hud.h"

namespace ui::hud
{
    ImVec2 component_position(const alignment& value, ImVec2 size, ImVec2 viewport);
    void   init_array_list();
    ImVec2 prepare_array_list(bool is_visible);
    void   render_array_list(ImVec2 origin, ImVec2 size, ImDrawList& draw_list);
    void   init_key_binds();
    ImVec2 prepare_key_binds(bool is_visible);
    void   render_key_binds(ImVec2 origin, ImDrawList& draw_list);
    void   init_keystrokes();
    ImVec2 prepare_keystrokes(bool is_visible);
    void   render_keystrokes(ImVec2 origin, ImDrawList& draw_list);
    void   init_notifications();
    void   set_notification_visibility(bool allow_module, bool allow_config);
    ImVec2 prepare_notifications(bool is_visible);
    void   render_notifications(ImVec2 origin, ImDrawList& draw_list);
}
