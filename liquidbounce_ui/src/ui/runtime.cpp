#include "runtime.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "common/callback.h"
#include "common/layout.h"
#include "hud/component.h"
#include "ui/catalog.h"

namespace ui
{
    namespace
    {
        constexpr double smart_mouse_hold_seconds = 0.2;

        std::function<void(std::string_view, std::string_view, bool)> module_changed_callback    = {};
        std::unordered_map<std::string, bool>                         previous_component_enabled = {};

        void set_module_effective_enabled(ui::module& value, bool is_enabled) noexcept;

        void validate_name(std::unordered_set<ImGuiID>& identities, std::string_view name, const std::string& path)
        {
            if (!identities.insert(common::string_id(name)).second)
            {
                throw std::invalid_argument("Duplicate name or UI ID collision at " + path + ": " + std::string(name));
            }
        }

        void validate_names(const std::vector<std::string>& values, const std::string& path)
        {
            std::unordered_set<ImGuiID> names = {};
            for (const std::string& name : values)
            {
                validate_name(names, name, path);
            }
        }

        void validate_alignment(const hud::alignment& value, const std::string& path)
        {
            if (value.m_horizontal > hud::horizontal_alignment::center_translated || value.m_vertical > hud::vertical_alignment::center_translated || !std::isfinite(value.m_horizontal_offset) || !std::isfinite(value.m_vertical_offset))
            {
                throw std::invalid_argument("Invalid HUD alignment: " + path);
            }
        }

        void validate_settings(const ui::setting_list& values, std::unordered_set<const ui::setting*>& visited, const std::string& parent)
        {
            std::unordered_set<ImGuiID> names = {};
            for (const std::shared_ptr<ui::setting>& pointer : values)
            {
                if (!pointer)
                {
                    throw std::invalid_argument("Settings must be non-null and have unique sibling names at " + parent);
                }
                const ui::setting& value = *pointer;
                const std::string  path  = parent + "/" + value.m_name;
                validate_name(names, value.m_name, parent);
                if (!visited.insert(&value).second)
                {
                    throw std::invalid_argument("Settings cannot contain cycles or share an object between presentation paths: " + path);
                }
                const auto checked = [&]<typename setting_class>() -> const setting_class&
                {
                    const setting_class* result = dynamic_cast<const setting_class*>(&value);
                    if (!result)
                    {
                        throw std::invalid_argument("Setting runtime type does not match its type tag: " + path);
                    }
                    return *result;
                };
                switch (value.m_type)
                {
                    case ui::setting_type::label:       checked.template operator()<ui::label_setting>(); break;
                    case ui::setting_type::button:      checked.template operator()<ui::button_setting>(); break;
                    case ui::setting_type::boolean:     checked.template operator()<ui::boolean_setting>(); break;
                    case ui::setting_type::float_value: checked.template operator()<ui::float_setting>(); break;
                    case ui::setting_type::float_range: checked.template operator()<ui::float_range_setting>(); break;
                    case ui::setting_type::int_value:   checked.template operator()<ui::int_setting>(); break;
                    case ui::setting_type::int_range:   checked.template operator()<ui::int_range_setting>(); break;
                    case ui::setting_type::text:        checked.template operator()<ui::text_setting>(); break;
                    case ui::setting_type::color:       checked.template operator()<ui::color_setting>(); break;
                    case ui::setting_type::choose:      validate_names(checked.template operator()<ui::choose_setting>().m_choices, path); break;
                    case ui::setting_type::multi_choose:
                    {
                        const ui::multi_choose_setting& choose = checked.template operator()<ui::multi_choose_setting>();
                        validate_names(choose.m_choices, path);
                        if (!choose.m_allow_empty && (choose.m_choices.empty() || choose.m_value.empty()))
                        {
                            throw std::invalid_argument("MultiChoose requires choices and at least one selected value at " + path);
                        }
                        validate_names(choose.m_value, path);
                        for (const std::string& name : choose.m_value)
                        {
                            if (std::ranges::find(choose.m_choices, name) == choose.m_choices.end())
                            {
                                throw std::invalid_argument("Unknown MultiChoose selection at " + path + ": " + name);
                            }
                        }
                        break;
                    }
                    case ui::setting_type::choice:
                    {
                        std::unordered_set<ImGuiID> modes = {};
                        for (const ui::choice_setting::mode& mode : checked.template operator()<ui::choice_setting>().m_modes)
                        {
                            validate_name(modes, mode.m_name, path);
                            validate_settings(mode.m_settings, visited, path + "/" + mode.m_name);
                        }
                        break;
                    }
                    case ui::setting_type::configurable: validate_settings(checked.template operator()<ui::configurable_setting>().m_settings, visited, path); break;
                    case ui::setting_type::togglable:
                    {
                        const ui::setting_list& children = checked.template operator()<ui::togglable_setting>().m_settings;
                        if (children.empty() || !children.front() || children.front()->m_type != ui::setting_type::boolean)
                        {
                            throw std::invalid_argument("Togglable requires a leading boolean at " + path);
                        }
                        validate_settings(children, visited, path);
                        break;
                    }
                    case ui::setting_type::bind:
                    {
                        const ui::bind_setting& bind = checked.template operator()<ui::bind_setting>();
                        if (!is_supported_key(bind.m_bound_key) || bind.m_action > ui::bind_action::smart)
                        {
                            throw std::invalid_argument("Invalid binding at " + path);
                        }
                        std::unordered_set<ui::bind_modifier> modifiers = {};
                        for (const ui::bind_modifier modifier : bind.m_modifiers)
                        {
                            if (modifier > ui::bind_modifier::super || !modifiers.insert(modifier).second)
                            {
                                throw std::invalid_argument("Invalid or duplicate binding modifier at " + path);
                            }
                        }
                        break;
                    }
                    case ui::setting_type::key:
                        if (!is_supported_key(checked.template operator()<ui::key_setting>().m_bound_key))
                        {
                            throw std::invalid_argument("Invalid key at " + path);
                        }
                        break;
                    case ui::setting_type::vector2_f: checked.template operator()<ui::vector2_f_setting>(); break;
                    case ui::setting_type::vector3_f: checked.template operator()<ui::vector3_f_setting>(); break;
                    default:                          throw std::invalid_argument("Unknown setting type at " + path);
                }
            }
        }

        bool is_keyboard_key(ImGuiKey key)
        {
            return key >= ImGuiKey_NamedKey_BEGIN && key < ImGuiKey_GamepadStart;
        }

        bool is_mouse_key(ImGuiKey key)
        {
            return key >= ImGuiKey_MouseLeft && key <= ImGuiKey_MouseX2;
        }

        bool is_modifier_down(ui::bind_modifier modifier)
        {
            switch (modifier)
            {
                case ui::bind_modifier::shift:   return is_input_down(ImGuiKey_LeftShift) || is_input_down(ImGuiKey_RightShift);
                case ui::bind_modifier::control: return is_input_down(ImGuiKey_LeftCtrl) || is_input_down(ImGuiKey_RightCtrl);
                case ui::bind_modifier::alt:     return is_input_down(ImGuiKey_LeftAlt) || is_input_down(ImGuiKey_RightAlt);
                case ui::bind_modifier::super:   return is_input_down(ImGuiKey_LeftSuper) || is_input_down(ImGuiKey_RightSuper);
            }
            return false;
        }

        void finish_bind(ui::module& value, bool is_cancelled)
        {
            ui::bind_input_state& state = value.m_bind_input;
            if (!state.m_is_active)
            {
                return;
            }
            bool is_enabled = state.m_is_previously_enabled;
            if (!is_cancelled && state.m_action == ui::bind_action::smart)
            {
                const bool is_long_press = is_mouse_key(state.m_bound_key) ? ImGui::GetTime() - state.m_pressed_at >= smart_mouse_hold_seconds : state.m_is_repeated;
                is_enabled               = !is_long_press && !state.m_is_previously_enabled;
            }
            state.m_is_active = false;
            set_module_effective_enabled(value, is_enabled);
        }

        void update_bind(ui::module& value, bool is_activation_allowed, bool is_interrupted)
        {
            const ui::bind_setting* bind       = module_bind(value);
            ui::bind_input_state&   state      = value.m_bind_input;
            const bool              is_changed = bind != state.m_setting || (bind && (bind->m_bound_key != state.m_bound_key || bind->m_modifiers != state.m_modifiers || bind->m_action != state.m_action));
            if (is_changed)
            {
                finish_bind(value, true);
                state           = {};
                state.m_setting = bind;
                if (bind)
                {
                    state.m_bound_key = bind->m_bound_key;
                    state.m_modifiers = bind->m_modifiers;
                    state.m_action    = bind->m_action;
                }
            }
            const bool is_down = is_input_down(state.m_bound_key);
            if (!is_down)
            {
                state.m_is_blocked_until_release = false;
            }
            if (is_interrupted || is_changed)
            {
                finish_bind(value, true);
                state.m_is_blocked_until_release = is_down;
                return;
            }
            const bool is_modifier_match = std::ranges::all_of(state.m_modifiers, is_modifier_down);
            if (state.m_is_active)
            {
                if (state.m_action == ui::bind_action::smart && is_keyboard_key(state.m_bound_key) && is_down)
                {
                    const ImGuiIO&      io       = ImGui::GetIO();
                    const ImGuiKeyData& key_data = io.KeysData[state.m_bound_key - ImGuiKey_NamedKey_BEGIN];
                    if (key_data.DownDuration > io.KeyRepeatDelay && (ImGui::IsKeyPressed(state.m_bound_key, true) || ImGui::GetKeyPressedAmount(state.m_bound_key, io.KeyRepeatDelay, io.KeyRepeatRate) > 0))
                    {
                        state.m_is_repeated = true;
                    }
                }
                if (!is_down || !is_modifier_match)
                {
                    finish_bind(value, false);
                    state.m_is_blocked_until_release = is_down;
                }
                return;
            }
            if (!is_activation_allowed)
            {
                state.m_is_blocked_until_release |= is_down;
                return;
            }
            if (state.m_is_blocked_until_release || !is_modifier_match || !is_input_pressed(state.m_bound_key))
            {
                return;
            }
            state.m_is_blocked_until_release = true;
            if (state.m_action == ui::bind_action::toggle)
            {
                set_module_enabled(value, !value.m_is_enabled);
                return;
            }
            state.m_is_active             = true;
            state.m_is_previously_enabled = value.m_is_enabled;
            state.m_is_repeated           = false;
            state.m_pressed_at            = ImGui::GetTime();
            set_module_effective_enabled(value, true);
        }

        void update_key_actions(ui::module& value, bool is_activation_allowed, bool is_mouse_over_menu)
        {
            for (ui::key_action& action : value.m_key_actions)
            {
                if (!action.m_setting || !action.m_callback)
                {
                    continue;
                }
                const ImGuiKey key     = action.m_setting->m_bound_key;
                const bool     is_down = is_input_down(key);
                if (key != action.m_previous_key)
                {
                    action.m_previous_key             = key;
                    action.m_is_blocked_until_release = is_down;
                    continue;
                }
                if (!is_down)
                {
                    action.m_is_blocked_until_release = false;
                }
                const bool is_mouse_captured = is_mouse_key(key) && (is_mouse_over_menu || !ImGui::TestKeyOwner(key, ImGuiKeyOwner_NoOwner));
                if (!is_activation_allowed || !value.m_is_enabled || is_mouse_captured)
                {
                    action.m_is_blocked_until_release |= is_down;
                    continue;
                }
                if (!action.m_is_blocked_until_release && is_input_pressed(key))
                {
                    action.m_is_blocked_until_release = true;
                    common::defer_action(action.m_callback);
                }
            }
        }
    }

    void init_runtime(std::function<void(std::string_view, std::string_view, bool)> on_module_changed)
    {
        module_changed_callback = std::move(on_module_changed);
    }

    void shutdown_runtime()
    {
        module_changed_callback = {};
        for (ui::category& category : g_categories)
        {
            for (ui::module& value : category.m_modules)
            {
                finish_bind(value, true);
                value.m_bind_input = {};
                for (ui::key_action& action : value.m_key_actions)
                {
                    action.m_previous_key             = ImGuiKey_None;
                    action.m_is_blocked_until_release = true;
                }
            }
        }
        previous_component_enabled.clear();
    }

    void validate_catalog()
    {
        validate_catalog_with_categories(g_categories);
    }

    void validate_catalog_with_categories(const std::vector<ui::category>& categories)
    {
        std::unordered_set<ImGuiID>            category_ids    = {};
        std::unordered_set<ImGuiID>            windows         = {};
        std::unordered_set<const ui::setting*> visited         = {};
        const auto                             validate_window = [&windows](std::string_view prefix, const std::string& identity)
        {
            const std::string name = common::window_name(prefix, identity);
            if (!windows.insert(ImHashStr(name.c_str())).second)
            {
                throw std::invalid_argument("Window ID collision: " + identity);
            }
        };
        for (const ui::category& category : categories)
        {
            validate_name(category_ids, category.m_name, "categories");
            validate_window("##category_", category.m_name);
            std::unordered_set<ImGuiID> modules = {};
            for (const ui::module& value : category.m_modules)
            {
                validate_name(modules, value.m_name, category.m_name);
                validate_settings(value.m_settings, visited, category.m_name + "/" + value.m_name);
            }
        }
        std::unordered_set<ImGuiID>             components      = {};
        std::unordered_set<hud::component_type> component_types = {};
        for (const hud::component& component : g_hud_components)
        {
            if (component.m_type > hud::component_type::notifications || component.m_z_index < 0)
            {
                throw std::invalid_argument("Invalid HUD component type or layer: " + component.m_id);
            }
            validate_alignment(component.m_alignment, component.m_id);
            validate_alignment(component.m_default_alignment, component.m_id + "/default");
            validate_name(components, component.m_id, "HUD components");
            validate_window("##hud_component_", component.m_id);
            validate_window("##hud_settings_", component.m_id);
            if (!component_types.insert(component.m_type).second)
            {
                throw std::invalid_argument("Only one HUD component per type is supported: " + component.m_id);
            }
        }
    }

    void init_hud_components()
    {
        previous_component_enabled.clear();
        if (g_hud_components.empty())
        {
            const auto append = [](hud::component_type type, const char* id, const char* name, const char* description, hud::alignment position, bool enabled)
            {
                hud::component component      = {};
                component.m_type              = type;
                component.m_id                = id;
                component.m_name              = name;
                component.m_description       = description;
                component.m_alignment         = position;
                component.m_default_alignment = position;
                component.m_is_enabled        = enabled;
                g_hud_components.push_back(std::move(component));
            };
            append(hud::component_type::array_list, "arraylist", "ArrayList", "Shows currently enabled modules.", {hud::horizontal_alignment::right, hud::vertical_alignment::top, 0, 0}, false);
            append(hud::component_type::key_binds, "keybinds", "KeyBinds", "Shows active module key bindings.", {hud::horizontal_alignment::left, hud::vertical_alignment::top, 0, 0}, false);
            append(hud::component_type::keystrokes, "keystrokes", "Keystrokes", "Visualizes your movement key inputs.", {hud::horizontal_alignment::left, hud::vertical_alignment::bottom, 0, 0}, false);
            append(hud::component_type::notifications, "notifications", "Notifications", "Displays client notifications.", {hud::horizontal_alignment::right, hud::vertical_alignment::bottom, 0, 0}, true);
        }
        for (hud::component& component : g_hud_components)
        {
            previous_component_enabled[component.m_id] = component.m_is_enabled;
        }
        synchronize_hud_components();
    }

    hud::component* get_component(std::string_view id)
    {
        const auto found = std::ranges::find(g_hud_components, id, &hud::component::m_id);
        return found == g_hud_components.end() ? nullptr : &*found;
    }

    hud::component* get_component(hud::component_type type)
    {
        const auto found = std::ranges::find(g_hud_components, type, &hud::component::m_type);
        return found == g_hud_components.end() ? nullptr : &*found;
    }

    std::vector<const hud::component*> get_component_catalog()
    {
        std::vector<const hud::component*> result = {};
        for (const hud::component& component : g_hud_components)
        {
            result.push_back(&component);
        }
        std::ranges::stable_sort(result, [](const hud::component* left, const hud::component* right)
        {
            return left->m_name < right->m_name;
        });
        return result;
    }

    bool add_component(std::string_view id)
    {
        hud::component* component = get_component(id);
        if (!component || component->m_is_enabled)
        {
            return false;
        }
        set_component_enabled(*component, true);
        return true;
    }

    void set_component_enabled(hud::component& component, bool enabled)
    {
        component.m_is_enabled = enabled;
        synchronize_hud_components();
    }

    void set_component_alignment(std::string_view id, const hud::alignment& value)
    {
        hud::component* component = get_component(id);
        if (!component)
        {
            return;
        }
        component->m_alignment = value;
    }

    int bring_component_to_front(std::string_view id)
    {
        hud::component* component = get_component(id);
        if (!component)
        {
            return 0;
        }
        int maximum = 0;
        for (const hud::component& entry : g_hud_components)
        {
            maximum = std::max(maximum, entry.m_z_index);
        }
        if (maximum >= std::numeric_limits<int>::max() - 1)
        {
            std::vector<hud::component*> order = {};
            for (hud::component& entry : g_hud_components)
            {
                order.push_back(&entry);
            }
            std::ranges::stable_sort(order, [](const hud::component* left, const hud::component* right)
            {
                return left->m_z_index < right->m_z_index;
            });
            maximum = 0;
            for (hud::component* entry : order)
            {
                entry->m_z_index = ++maximum;
            }
        }
        component->m_z_index = maximum + 1;
        return component->m_z_index;
    }

    void synchronize_hud_components()
    {
        std::erase_if(previous_component_enabled, [](const auto& entry)
        {
            return get_component(entry.first) == nullptr;
        });
        for (hud::component& component : g_hud_components)
        {
            const bool enabled = component.m_is_enabled;
            if (!enabled && previous_component_enabled[component.m_id])
            {
                set_component_alignment(component.m_id, component.m_default_alignment);
            }
            previous_component_enabled[component.m_id] = enabled;
        }
    }

    const ui::bind_setting* module_bind(const ui::module& value)
    {
        const auto found = std::ranges::find_if(value.m_settings, [](const auto& setting)
        {
            return setting->m_name == ui::module_bind_setting_name && setting->m_type == ui::setting_type::bind;
        });
        return found == value.m_settings.end() ? nullptr : static_cast<const ui::bind_setting*>(found->get());
    }

    bool module_persistent_enabled(const ui::module& value) noexcept
    {
        return value.m_bind_input.m_is_active ? value.m_bind_input.m_is_previously_enabled : value.m_is_enabled;
    }

    void set_module_enabled(ui::module& value, bool is_enabled) noexcept
    {
        value.m_bind_input.m_is_active = false;
        set_module_effective_enabled(value, is_enabled);
    }

    namespace
    {
        void set_module_effective_enabled(ui::module& value, bool is_enabled) noexcept
        {
            if (value.m_is_enabled == is_enabled)
            {
                return;
            }
            value.m_is_enabled = is_enabled;
            if (module_changed_callback)
            {
                try
                {
                    const auto category = std::ranges::find_if(g_categories, [&](const ui::category& entry)
                    {
                        return std::ranges::any_of(entry.m_modules, [&](const ui::module& module)
                        {
                            return &module == &value;
                        });
                    });
                    common::defer_callback([callback = module_changed_callback, category_name = category == g_categories.end() ? std::string{} : category->m_name, module_name = value.m_name, is_enabled]()
                    {
                        callback(category_name, module_name, is_enabled);
                    });
                }
                catch (const std::exception& error)
                {
                    std::fprintf(stderr, "UI module presentation callback failed: %s\n", error.what());
                }
                catch (...)
                {
                    std::fputs("UI module presentation callback failed\n", stderr);
                }
            }
        }
    }

    void block_module_press(ui::module& value, ImGuiKey key)
    {
        if (value.m_bind_input.m_bound_key == key)
        {
            value.m_bind_input.m_is_blocked_until_release = true;
        }
        for (ui::key_action& action : value.m_key_actions)
        {
            if (action.m_setting && action.m_setting->m_bound_key == key)
            {
                action.m_is_blocked_until_release = true;
            }
        }
    }

    void synchronize_module_tags()
    {
        for (ui::category& category : g_categories)
        {
            for (ui::module& module : category.m_modules)
            {
                for (const std::shared_ptr<ui::setting>& setting : module.m_settings)
                {
                    if (setting->m_name == ui::module_mode_setting_name && setting->m_type == ui::setting_type::choice)
                    {
                        module.m_tag = static_cast<const ui::choice_setting&>(*setting).m_active;
                    }
                }
            }
        }
    }

    bool is_supported_key(ImGuiKey key)
    {
        return key == ImGuiKey_None || is_keyboard_key(key) || is_mouse_key(key);
    }

    bool is_input_down(ImGuiKey key)
    {
        const ImGuiIO& io = ImGui::GetIO();
        if (is_mouse_key(key))
        {
            return io.MouseDown[key - ImGuiKey_MouseLeft];
        }
        return is_keyboard_key(key) && io.KeysData[key - ImGuiKey_NamedKey_BEGIN].Down;
    }

    bool is_input_pressed(ImGuiKey key)
    {
        if (!is_input_down(key))
        {
            return false;
        }
        const ImGuiIO& io = ImGui::GetIO();
        return is_mouse_key(key) ? io.MouseClicked[key - ImGuiKey_MouseLeft] : io.KeysData[key - ImGuiKey_NamedKey_BEGIN].DownDuration == 0.0f;
    }

    void update_module_input(bool is_activation_allowed, bool is_capturing, bool is_menu_visible)
    {
        common::callback_scope callbacks           = {};
        const bool             is_interrupted      = ImGui::GetIO().AppFocusLost || is_capturing;
        const ImGuiWindow*     hovered_window      = ImGui::GetCurrentContext()->HoveredWindow;
        const bool             is_mouse_over_menu  = is_menu_visible && hovered_window && !(hovered_window->Flags & ImGuiWindowFlags_NoMouseInputs);
        is_activation_allowed                     &= !is_interrupted;
        for (ui::category& category : g_categories)
        {
            for (ui::module& value : category.m_modules)
            {
                update_bind(value, is_activation_allowed && !is_menu_visible, is_interrupted);
                update_key_actions(value, is_activation_allowed, is_mouse_over_menu);
            }
        }
    }
}
