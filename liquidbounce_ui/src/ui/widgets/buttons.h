#pragma once

#include <string_view>

#include "../common/style.h"

namespace ui::widgets
{
    bool button(const char* id, std::string_view name, float width = -1.0f, bool is_mounting = false);
    bool toggle_switch(const char* id, std::string_view name, bool& is_enabled, float width = -1.0f, bool is_mounting = false);
    bool expand_arrow(const char* id, bool& is_expanded, float height = ui::common::setting_height);
}
