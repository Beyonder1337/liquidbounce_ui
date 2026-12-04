#include "snapshot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <nlohmann/json.hpp>

#include "../common/callback.h"
#include "../hud/component.h"
#include "../runtime.h"
#include "ui/catalog.h"

namespace ui::config
{
    namespace
    {
        using json = nlohmann::ordered_json;

        constexpr std::array setting_names    = std::to_array<std::string_view>({"label", "button", "boolean", "float", "int", "float_range", "int_range", "text", "bind", "key", "choose", "multi_choose", "choice", "color", "configurable", "togglable", "vector2_f", "vector3_f"});
        constexpr std::array action_names     = std::to_array<std::string_view>({"toggle", "hold", "smart"});
        constexpr std::array modifier_names   = std::to_array<std::string_view>({"shift", "control", "alt", "super"});
        constexpr std::array horizontal_names = std::to_array<std::string_view>({"left", "right", "center", "center_translated"});
        constexpr std::array vertical_names   = std::to_array<std::string_view>({"top", "bottom", "center", "center_translated"});
        static_assert(setting_names.size() == static_cast<std::size_t>(ui::setting_type::vector3_f) + 1);

        template <typename enum_type, std::size_t count>
        std::string enum_name(enum_type value, const std::array<std::string_view, count>& names)
        {
            return std::string(names.at(static_cast<std::size_t>(value)));
        }

        template <typename value_type>
        value_type read_scalar(const json& value)
        {
            if constexpr (std::is_same_v<value_type, bool> || std::is_same_v<value_type, std::string>)
            {
                return value.get<value_type>();
            }
            else if constexpr (std::is_integral_v<value_type>)
            {
                if (!value.is_number_integer())
                {
                    throw std::runtime_error("Expected an integer");
                }
                if (value.is_number_unsigned())
                {
                    const std::uint64_t number = value.get<std::uint64_t>();
                    if (number > static_cast<std::uint64_t>(std::numeric_limits<value_type>::max()))
                    {
                        throw std::runtime_error("Integer is out of range");
                    }
                    return static_cast<value_type>(number);
                }
                const std::int64_t number = value.get<std::int64_t>();
                if (number < static_cast<std::int64_t>(std::numeric_limits<value_type>::lowest()) || number > static_cast<std::int64_t>(std::numeric_limits<value_type>::max()))
                {
                    throw std::runtime_error("Integer is out of range");
                }
                return static_cast<value_type>(number);
            }
            else
            {
                if (!value.is_number())
                {
                    throw std::runtime_error("Expected a number");
                }
                const double number = value.get<double>();
                if (!std::isfinite(number) || number < static_cast<double>(std::numeric_limits<value_type>::lowest()) || number > static_cast<double>(std::numeric_limits<value_type>::max()))
                {
                    throw std::runtime_error("Number is out of range");
                }
                return static_cast<value_type>(number);
            }
        }

        template <typename enum_type, std::size_t count>
        enum_type read_enum(const json& value, const std::array<std::string_view, count>& names)
        {
            const std::string name  = read_scalar<std::string>(value);
            const auto        found = std::ranges::find(names, name);
            if (found == names.end())
            {
                throw std::runtime_error("Unknown enum value: " + name);
            }
            return static_cast<enum_type>(found - names.begin());
        }

        template <typename value_type>
        value_type finite_number(value_type value)
        {
            if (!std::isfinite(static_cast<double>(value)))
            {
                throw std::runtime_error("Cannot save a non-finite number");
            }
            return value;
        }

        template <typename value_type>
        void restore_scalar(const json& stored, value_type& value, bool apply)
        {
            value_type parsed = read_scalar<value_type>(stored);
            if (apply)
            {
                value = std::move(parsed);
            }
        }

        ImGuiKey read_key(const json& value)
        {
            const int key = read_scalar<int>(value);
            if (!ui::is_supported_key(static_cast<ImGuiKey>(key)))
            {
                throw std::runtime_error("Unsupported key binding");
            }
            return static_cast<ImGuiKey>(key);
        }

        json save_settings(const ui::setting_list& settings)
        {
            json result = json::object();
            for (const std::shared_ptr<ui::setting>& pointer : settings)
            {
                const ui::setting& value = *pointer;
                json               entry = {
                    {"type", enum_name(value.m_type, setting_names)}
                };
                switch (value.m_type)
                {
                    case ui::setting_type::label:
                    case ui::setting_type::button:      continue;
                    case ui::setting_type::boolean:     entry["value"] = static_cast<const ui::boolean_setting&>(value).m_value; break;
                    case ui::setting_type::float_value: entry["value"] = finite_number(static_cast<const ui::float_setting&>(value).m_value); break;
                    case ui::setting_type::float_range:
                    {
                        const ui::float_range range = static_cast<const ui::float_range_setting&>(value).m_value;
                        entry["value"]              = {
                            {"from", finite_number(range.m_from)},
                            {  "to",   finite_number(range.m_to)}
                        };
                        break;
                    }
                    case ui::setting_type::int_value: entry["value"] = static_cast<const ui::int_setting&>(value).m_value; break;
                    case ui::setting_type::int_range:
                    {
                        const ui::int_range range = static_cast<const ui::int_range_setting&>(value).m_value;
                        entry["value"]            = {
                            {"from", range.m_from},
                            {  "to",   range.m_to}
                        };
                        break;
                    }
                    case ui::setting_type::text:         entry["value"] = static_cast<const ui::text_setting&>(value).m_value; break;
                    case ui::setting_type::color:        entry["value"] = static_cast<const ui::color_setting&>(value).m_value; break;
                    case ui::setting_type::choose:       entry["value"] = static_cast<const ui::choose_setting&>(value).m_value; break;
                    case ui::setting_type::multi_choose: entry["value"] = static_cast<const ui::multi_choose_setting&>(value).m_value; break;
                    case ui::setting_type::choice:
                    {
                        const ui::choice_setting& choice = static_cast<const ui::choice_setting&>(value);
                        entry["active"]                  = choice.m_active;
                        entry["modes"]                   = json::object();
                        for (const ui::choice_setting::mode& mode : choice.m_modes)
                        {
                            entry["modes"][mode.m_name] = save_settings(mode.m_settings);
                        }
                        break;
                    }
                    case ui::setting_type::configurable: entry["settings"] = save_settings(static_cast<const ui::configurable_setting&>(value).m_settings); break;
                    case ui::setting_type::togglable:    entry["settings"] = save_settings(static_cast<const ui::togglable_setting&>(value).m_settings); break;
                    case ui::setting_type::bind:
                    {
                        const ui::bind_setting& bind = static_cast<const ui::bind_setting&>(value);
                        entry["key"]                 = static_cast<int>(bind.m_bound_key);
                        entry["action"]              = enum_name(bind.m_action, action_names);
                        entry["modifiers"]           = json::array();
                        for (const ui::bind_modifier modifier : bind.m_modifiers)
                        {
                            entry["modifiers"].push_back(enum_name(modifier, modifier_names));
                        }
                        break;
                    }
                    case ui::setting_type::key: entry["key"] = static_cast<int>(static_cast<const ui::key_setting&>(value).m_bound_key); break;
                    case ui::setting_type::vector2_f:
                    {
                        const ui::vector2_f vector = static_cast<const ui::vector2_f_setting&>(value).m_value;
                        entry["value"]             = {
                            {"x", finite_number(vector.m_x)},
                            {"y", finite_number(vector.m_y)}
                        };
                        break;
                    }
                    case ui::setting_type::vector3_f:
                    {
                        const ui::vector3_f vector = static_cast<const ui::vector3_f_setting&>(value).m_value;
                        entry["value"]             = {
                            {"x", finite_number(vector.m_x)},
                            {"y", finite_number(vector.m_y)},
                            {"z", finite_number(vector.m_z)}
                        };
                        break;
                    }
                }
                result[value.m_name] = std::move(entry);
            }
            return result;
        }

        void restore_settings(const json& stored, const ui::setting_list& settings, bool apply)
        {
            if (!stored.is_object())
            {
                throw std::runtime_error("Expected a settings object");
            }
            for (const std::shared_ptr<ui::setting>& pointer : settings)
            {
                ui::setting& value = *pointer;
                if (value.m_type == ui::setting_type::label)
                {
                    continue;
                }
                const auto found = stored.find(value.m_name);
                if (found == stored.end())
                {
                    continue;
                }
                const json& entry = *found;
                if (!entry.is_object() || read_scalar<std::string>(entry.at("type")) != setting_names.at(static_cast<std::size_t>(value.m_type)))
                {
                    throw std::runtime_error("Setting type mismatch: " + value.m_name);
                }
                switch (value.m_type)
                {
                    case ui::setting_type::label:
                    case ui::setting_type::button:      break;
                    case ui::setting_type::boolean:     restore_scalar(entry.at("value"), static_cast<ui::boolean_setting&>(value).m_value, apply); break;
                    case ui::setting_type::float_value: restore_scalar(entry.at("value"), static_cast<ui::float_setting&>(value).m_value, apply); break;
                    case ui::setting_type::float_range:
                    {
                        const json&           range  = entry.at("value");
                        const ui::float_range parsed = {read_scalar<float>(range.at("from")), read_scalar<float>(range.at("to"))};
                        if (apply)
                        {
                            static_cast<ui::float_range_setting&>(value).m_value = parsed;
                        }
                        break;
                    }
                    case ui::setting_type::int_value: restore_scalar(entry.at("value"), static_cast<ui::int_setting&>(value).m_value, apply); break;
                    case ui::setting_type::int_range:
                    {
                        const json&         range  = entry.at("value");
                        const ui::int_range parsed = {read_scalar<int>(range.at("from")), read_scalar<int>(range.at("to"))};
                        if (apply)
                        {
                            static_cast<ui::int_range_setting&>(value).m_value = parsed;
                        }
                        break;
                    }
                    case ui::setting_type::text:  restore_scalar(entry.at("value"), static_cast<ui::text_setting&>(value).m_value, apply); break;
                    case ui::setting_type::color: restore_scalar(entry.at("value"), static_cast<ui::color_setting&>(value).m_value, apply); break;
                    case ui::setting_type::choose:
                    {
                        ui::choose_setting& choose = static_cast<ui::choose_setting&>(value);
                        const std::string   parsed = read_scalar<std::string>(entry.at("value"));
                        if (apply && std::ranges::find(choose.m_choices, parsed) != choose.m_choices.end())
                        {
                            choose.m_value = parsed;
                        }
                        break;
                    }
                    case ui::setting_type::multi_choose:
                    {
                        ui::multi_choose_setting&      choose = static_cast<ui::multi_choose_setting&>(value);
                        const std::vector<std::string> names  = entry.at("value").get<std::vector<std::string>>();
                        std::vector<std::string>       parsed = {};
                        for (const std::string& name : names)
                        {
                            if (std::ranges::find(choose.m_choices, name) != choose.m_choices.end() && std::ranges::find(parsed, name) == parsed.end())
                            {
                                parsed.push_back(name);
                            }
                        }
                        if (apply && (choose.m_allow_empty || !parsed.empty()))
                        {
                            choose.m_value = std::move(parsed);
                        }
                        break;
                    }
                    case ui::setting_type::choice:
                    {
                        ui::choice_setting& choice = static_cast<ui::choice_setting&>(value);
                        const std::string   active = read_scalar<std::string>(entry.at("active"));
                        const json&         modes  = entry.at("modes");
                        if (!modes.is_object())
                        {
                            throw std::runtime_error("Expected a choice modes object");
                        }
                        for (ui::choice_setting::mode& mode : choice.m_modes)
                        {
                            const auto saved_mode = modes.find(mode.m_name);
                            if (saved_mode != modes.end())
                            {
                                restore_settings(*saved_mode, mode.m_settings, apply);
                            }
                        }
                        if (apply && std::ranges::find(choice.m_modes, active, &ui::choice_setting::mode::m_name) != choice.m_modes.end())
                        {
                            choice.m_active = active;
                        }
                        break;
                    }
                    case ui::setting_type::configurable: restore_settings(entry.at("settings"), static_cast<ui::configurable_setting&>(value).m_settings, apply); break;
                    case ui::setting_type::togglable:    restore_settings(entry.at("settings"), static_cast<ui::togglable_setting&>(value).m_settings, apply); break;
                    case ui::setting_type::bind:
                    {
                        ui::bind_setting&     bind   = static_cast<ui::bind_setting&>(value);
                        const ImGuiKey        key    = read_key(entry.at("key"));
                        const ui::bind_action action = read_enum<ui::bind_action>(entry.at("action"), action_names);
                        const json&           names  = entry.at("modifiers");
                        if (!names.is_array())
                        {
                            throw std::runtime_error("Expected a binding modifiers array");
                        }
                        std::vector<ui::bind_modifier> modifiers = {};
                        for (const json& name : names)
                        {
                            const ui::bind_modifier modifier = read_enum<ui::bind_modifier>(name, modifier_names);
                            if (std::ranges::find(modifiers, modifier) == modifiers.end())
                            {
                                modifiers.push_back(modifier);
                            }
                        }
                        if (apply)
                        {
                            bind.m_bound_key = key;
                            bind.m_action    = action;
                            bind.m_modifiers = std::move(modifiers);
                        }
                        break;
                    }
                    case ui::setting_type::key:
                    {
                        const ImGuiKey key = read_key(entry.at("key"));
                        if (apply)
                        {
                            static_cast<ui::key_setting&>(value).m_bound_key = key;
                        }
                        break;
                    }
                    case ui::setting_type::vector2_f:
                    {
                        const json&         vector = entry.at("value");
                        const ui::vector2_f parsed = {read_scalar<float>(vector.at("x")), read_scalar<float>(vector.at("y"))};
                        if (apply)
                        {
                            static_cast<ui::vector2_f_setting&>(value).m_value = parsed;
                        }
                        break;
                    }
                    case ui::setting_type::vector3_f:
                    {
                        const json&         vector = entry.at("value");
                        const ui::vector3_f parsed = {read_scalar<float>(vector.at("x")), read_scalar<float>(vector.at("y")), read_scalar<float>(vector.at("z"))};
                        if (apply)
                        {
                            static_cast<ui::vector3_f_setting&>(value).m_value = parsed;
                        }
                        break;
                    }
                }
                if (apply)
                {
                    value.m_is_mounted = false;
                }
            }
        }

        json save_document()
        {
            json result = {
                {"categories", json::object()},
                {       "hud", json::object()}
            };
            for (const ui::category& category : ui::g_categories)
            {
                json modules = json::object();
                for (const ui::module& module : category.m_modules)
                {
                    modules[module.m_name] = {
                        { "enabled", ui::module_persistent_enabled(module)},
                        {"settings",      save_settings(module.m_settings)}
                    };
                }
                result["categories"][category.m_name] = {
                    {"modules", std::move(modules)}
                };
            }
            for (const hud::component& component : ui::g_hud_components)
            {
                const hud::alignment& position         = component.m_alignment;
                json                  stored_alignment = {
                    {"horizontal", enum_name(position.m_horizontal, horizontal_names)},
                    {"vertical", enum_name(position.m_vertical, vertical_names)},
                    {"x", finite_number(position.m_horizontal_offset)},
                    {"y", finite_number(position.m_vertical_offset)}
                };
                result["hud"][component.m_id] = {
                    {  "enabled",      component.m_is_enabled},
                    {  "z_index",         component.m_z_index},
                    {"alignment", std::move(stored_alignment)}
                };
            }
            return result;
        }

        void restore_document(const json& document, bool apply)
        {
            if (!document.is_object())
            {
                throw std::runtime_error("Expected a configuration object");
            }
            const json& categories = document.at("categories");
            const json& hud        = document.at("hud");
            if (!categories.is_object() || !hud.is_object())
            {
                throw std::runtime_error("Expected categories and HUD objects");
            }
            for (ui::category& category : ui::g_categories)
            {
                const auto saved_category = categories.find(category.m_name);
                if (saved_category == categories.end())
                {
                    continue;
                }
                const json& modules = saved_category->at("modules");
                if (!modules.is_object())
                {
                    throw std::runtime_error("Expected a modules object");
                }
                for (ui::module& module : category.m_modules)
                {
                    const auto entry = modules.find(module.m_name);
                    if (entry == modules.end())
                    {
                        continue;
                    }
                    if (!entry->is_object())
                    {
                        throw std::runtime_error("Expected a module object");
                    }
                    const bool enabled = entry->contains("enabled") ? read_scalar<bool>(entry->at("enabled")) : ui::module_persistent_enabled(module);
                    if (entry->contains("settings"))
                    {
                        restore_settings(entry->at("settings"), module.m_settings, apply);
                    }
                    if (apply)
                    {
                        module.m_bind_input = {};
                        for (ui::key_action& action : module.m_key_actions)
                        {
                            action.m_previous_key             = ImGuiKey_None;
                            action.m_is_blocked_until_release = true;
                        }
                        ui::set_module_enabled(module, enabled);
                    }
                }
            }
            for (hud::component& component : ui::g_hud_components)
            {
                const auto entry = hud.find(component.m_id);
                if (entry == hud.end())
                {
                    continue;
                }
                const bool           enabled  = read_scalar<bool>(entry->at("enabled"));
                const int            z_index  = read_scalar<int>(entry->at("z_index"));
                const json&          position = entry->at("alignment");
                const hud::alignment parsed   = {read_enum<hud::horizontal_alignment>(position.at("horizontal"), horizontal_names), read_enum<hud::vertical_alignment>(position.at("vertical"), vertical_names), read_scalar<float>(position.at("x")), read_scalar<float>(position.at("y"))};
                if (z_index < 0)
                {
                    throw std::runtime_error("HUD layer cannot be negative");
                }
                if (apply)
                {
                    ui::set_component_enabled(component, enabled);
                    ui::set_component_alignment(component.m_id, parsed);
                    component.m_z_index = z_index;
                }
            }
        }
    }

    std::string encode_snapshot()
    {
        ui::validate_catalog();
        return save_document().dump(4) + '\n';
    }

    void decode_snapshot(std::istream& input)
    {
        common::callback_scope callbacks = {};
        ui::validate_catalog();
        const json document = json::parse(input);
        restore_document(document, false);
        restore_document(document, true);
        ui::synchronize_module_tags();
    }
}
