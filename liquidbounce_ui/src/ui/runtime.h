#pragma once

#include <functional>
#include <string_view>
#include <vector>

#include <imgui/imgui.h>

#include "hud/component.h"
#include "ui/catalog.h"

namespace ui
{
    inline std::vector<ui::category>   g_categories     = {};
    inline std::vector<hud::component> g_hud_components = {};

    void                               init_runtime(std::function<void(std::string_view, std::string_view, bool)> on_module_changed = {});
    void                               shutdown_runtime();
    void                               validate_catalog();
    void                               validate_catalog_with_categories(const std::vector<ui::category>& categories);
    void                               init_hud_components();
    hud::component*                    get_component(std::string_view id);
    hud::component*                    get_component(hud::component_type type);
    std::vector<const hud::component*> get_component_catalog();
    bool                               add_component(std::string_view id);
    void                               set_component_enabled(hud::component& component, bool enabled);
    void                               set_component_alignment(std::string_view id, const hud::alignment& value);
    int                                bring_component_to_front(std::string_view id);
    void                               synchronize_hud_components();
    const ui::bind_setting*            module_bind(const ui::module& value);
    bool                               module_persistent_enabled(const ui::module& value) noexcept;
    void                               set_module_enabled(ui::module& value, bool is_enabled) noexcept;
    void                               block_module_press(ui::module& value, ImGuiKey key);
    void                               synchronize_module_tags();
    bool                               is_supported_key(ImGuiKey key);
    bool                               is_input_down(ImGuiKey key);
    bool                               is_input_pressed(ImGuiKey key);
    void                               update_module_input(bool is_activation_allowed, bool is_capturing, bool is_menu_visible);
}
