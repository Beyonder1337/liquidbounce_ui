#pragma once

#include <string_view>

namespace ui::hud
{
    void init();
    void render(bool is_in_editor = false);
    void notify_module(std::string_view category_name, std::string_view module_name, bool is_enabled);
    void notify_config_saved(std::string_view config_name);
    void notify_config_loaded(std::string_view config_name);
}
