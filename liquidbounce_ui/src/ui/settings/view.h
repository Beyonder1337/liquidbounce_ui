#pragma once

#include <cstddef>

#include "ui/catalog.h"

namespace ui::settings
{
    void clear_cached_state();
    void collect_cached_state();
    void unmount_settings(const ui::setting_list& values, std::size_t first = 0);
    void render_settings(const ui::setting_list& values, bool is_visible = true, std::size_t first = 0, bool is_module_enabled = true);
}
