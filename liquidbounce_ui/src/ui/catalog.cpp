#include "ui/catalog.h"

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace ui
{
    namespace
    {
        template <typename setting_class, typename value_type>
        std::shared_ptr<setting_class> make_value(std::string name, value_type initial)
        {
            std::shared_ptr<setting_class> result = std::make_shared<setting_class>(std::move(name));
            result->m_value                       = std::move(initial);
            return result;
        }

        template <typename setting_class, typename value_type, typename bound_type>
        std::shared_ptr<setting_class> make_number(std::string name, value_type initial, bound_type minimum, bound_type maximum, std::string suffix)
        {
            std::shared_ptr<setting_class> result = make_value<setting_class>(std::move(name), initial);
            result->m_range                       = {minimum, maximum};
            result->m_suffix                      = std::move(suffix);
            return result;
        }
    }

    category make_category(std::string name, icon_id icon, std::vector<module> modules)
    {
        return {std::move(name), icon, std::move(modules)};
    }

    ui::module make_module(std::string name, setting_list settings, module_options options)
    {
        ui::module result            = {};
        result.m_name                = std::move(name);
        result.m_settings            = std::move(settings);
        result.m_show_expand_control = options.m_show_expand_control;
        result.m_key_actions         = std::move(options.m_key_actions);
        bool has_bind                = false;
        for (const std::shared_ptr<setting>& entry : result.m_settings)
        {
            if (!entry)
            {
                continue;
            }
            if (entry->m_name == module_bind_setting_name && entry->m_type == setting_type::bind)
            {
                has_bind = true;
            }
            if (entry->m_name == module_mode_setting_name && entry->m_type == setting_type::choice)
            {
                if (const choice_setting* mode = dynamic_cast<const choice_setting*>(entry.get()))
                {
                    result.m_tag = mode->m_active;
                }
            }
        }
        if (!has_bind)
        {
            result.m_settings.push_back(make_bind(std::string(module_bind_setting_name)));
        }
        return result;
    }

    std::shared_ptr<boolean_setting> make_boolean(std::string name, bool initial)
    {
        return make_value<boolean_setting>(std::move(name), initial);
    }

    std::shared_ptr<float_setting> make_float(std::string name, float initial, float minimum, float maximum, std::string suffix)
    {
        return make_number<float_setting>(std::move(name), initial, minimum, maximum, std::move(suffix));
    }

    std::shared_ptr<int_setting> make_int(std::string name, int initial, int minimum, int maximum, std::string suffix)
    {
        return make_number<int_setting>(std::move(name), initial, minimum, maximum, std::move(suffix));
    }

    std::shared_ptr<float_range_setting> make_float_range(std::string name, float_range initial, float minimum, float maximum, std::string suffix)
    {
        return make_number<float_range_setting>(std::move(name), initial, minimum, maximum, std::move(suffix));
    }

    std::shared_ptr<int_range_setting> make_int_range(std::string name, int_range initial, int minimum, int maximum, std::string suffix)
    {
        return make_number<int_range_setting>(std::move(name), initial, minimum, maximum, std::move(suffix));
    }

    std::shared_ptr<text_setting> make_text(std::string name, std::string initial)
    {
        return make_value<text_setting>(std::move(name), std::move(initial));
    }

    std::shared_ptr<color_setting> make_color(std::string name, std::uint32_t initial)
    {
        return make_value<color_setting>(std::move(name), initial);
    }

    std::shared_ptr<choose_setting> make_choose(std::string name, std::vector<std::string> choices)
    {
        std::shared_ptr<choose_setting> result = std::make_shared<choose_setting>(std::move(name));
        result->m_choices                      = std::move(choices);
        if (!result->m_choices.empty())
        {
            result->m_value = result->m_choices.front();
        }
        return result;
    }

    std::shared_ptr<multi_choose_setting> make_multi_choose(std::string name, std::vector<std::string> choices, std::vector<std::string> initial, bool allow_empty)
    {
        std::shared_ptr<multi_choose_setting> result = make_value<multi_choose_setting>(std::move(name), std::move(initial));
        result->m_choices                            = std::move(choices);
        result->m_allow_empty                        = allow_empty;
        return result;
    }

    std::shared_ptr<choice_setting> make_choice(std::string name, std::vector<choice_setting::mode> modes)
    {
        std::shared_ptr<choice_setting> result = std::make_shared<choice_setting>(std::move(name));
        result->m_modes                        = std::move(modes);
        if (!result->m_modes.empty())
        {
            result->m_active = result->m_modes.front().m_name;
        }
        return result;
    }

    std::shared_ptr<configurable_setting> make_group(std::string name, setting_list children, group_options options)
    {
        std::shared_ptr<configurable_setting> result = std::make_shared<configurable_setting>(std::move(name));
        result->m_settings                           = std::move(children);
        result->m_hide_expand_control                = options.m_hide_expand_control;
        return result;
    }

    std::shared_ptr<togglable_setting> make_togglable(std::string name, std::shared_ptr<boolean_setting> enabled, setting_list children)
    {
        if (!enabled)
        {
            throw std::invalid_argument("Togglable requires a boolean setting: " + name);
        }
        std::shared_ptr<togglable_setting> result = std::make_shared<togglable_setting>(std::move(name));
        children.insert(children.begin(), std::move(enabled));
        result->m_settings = std::move(children);
        return result;
    }

    std::shared_ptr<label_setting> make_label(std::string text)
    {
        return std::make_shared<label_setting>(std::move(text));
    }

    std::shared_ptr<label_setting> make_label(std::string name, std::function<std::string()> text_provider)
    {
        std::shared_ptr<label_setting> result = std::make_shared<label_setting>(std::move(name));
        result->m_text_provider               = std::move(text_provider);
        return result;
    }

    std::shared_ptr<button_setting> make_button(std::string name, std::function<void()> callback)
    {
        std::shared_ptr<button_setting> result = std::make_shared<button_setting>(std::move(name));
        result->m_callback                     = std::move(callback);
        return result;
    }

    std::shared_ptr<bind_setting> make_bind(std::string name, ImGuiKey key, bind_action action, std::vector<bind_modifier> modifiers)
    {
        std::shared_ptr<bind_setting> result = std::make_shared<bind_setting>(std::move(name));
        result->m_bound_key                  = key;
        result->m_action                     = action;
        result->m_modifiers                  = std::move(modifiers);
        return result;
    }

    std::shared_ptr<key_setting> make_key(std::string name, ImGuiKey key)
    {
        std::shared_ptr<key_setting> result = std::make_shared<key_setting>(std::move(name));
        result->m_bound_key                 = key;
        return result;
    }

    std::shared_ptr<vector2_f_setting> make_vector2_f(std::string name, vector2_f initial)
    {
        return make_value<vector2_f_setting>(std::move(name), initial);
    }

    std::shared_ptr<vector3_f_setting> make_vector3_f(std::string name, vector3_f initial)
    {
        return make_value<vector3_f_setting>(std::move(name), initial);
    }
}
