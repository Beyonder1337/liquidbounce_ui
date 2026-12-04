#pragma once

#include <vector>

#include <imgui/imgui.h>

#include "ui/catalog.h"
#include "ui/context.h"

namespace ui
{
    void init(const ui::context& context, std::vector<ui::category> categories);
    void render();
    void shutdown();
    void set_scale(float scale);
    void submit_key_press(ImGuiKey key);
}
