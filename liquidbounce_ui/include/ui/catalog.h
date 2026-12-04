#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui/imgui.h>

namespace ui
{
    enum class icon_id : std::uint8_t
    {
        icon_aimbot,
        icon_cross,
        icon_cursor,
        icon_keybinds,
        icon_loaded,
        icon_misc,
        icon_player,
        icon_render,
        icon_saved,
        icon_settings_expand,
        icon_world
    };

    enum class setting_type : std::uint8_t
    {
        label,
        button,
        boolean,
        float_value,
        int_value,
        float_range,
        int_range,
        text,
        bind,
        key,
        choose,
        multi_choose,
        choice,
        color,
        configurable,
        togglable,
        vector2_f,
        vector3_f
    };

    enum class bind_action : std::uint8_t
    {
        toggle,
        hold,
        smart
    };

    enum class bind_modifier : std::uint8_t
    {
        shift,
        control,
        alt,
        super
    };

    struct vector2_f
    {
        float m_x = 0.0f;
        float m_y = 0.0f;
    };

    struct vector3_f
    {
        float m_x = 0.0f;
        float m_y = 0.0f;
        float m_z = 0.0f;
    };

    struct float_range
    {
        float m_from = 0.0f;
        float m_to   = 0.0f;
    };

    struct int_range
    {
        int m_from = 0;
        int m_to   = 0;
    };

    class setting
    {
    public:
        virtual ~setting() = default;

        const setting_type m_type        = setting_type::button;
        std::string        m_name        = {};
        bool               m_is_expanded = false;
        bool               m_is_mounted  = false;

    protected:
        setting(setting_type type, std::string name) : m_type(type), m_name(std::move(name))
        {
        }
    };

    using setting_list = std::vector<std::shared_ptr<setting>>;

    template <setting_type type>
    class typed_setting : public setting
    {
    public:
        explicit typed_setting(std::string name) : setting(type, std::move(name))
        {
        }
    };

    struct label_setting : typed_setting<setting_type::label>
    {
        using typed_setting::typed_setting;
        std::function<std::string()> m_text_provider = {};
    };

    struct button_setting : typed_setting<setting_type::button>
    {
        using typed_setting::typed_setting;
        std::function<void()> m_callback = {};
    };

    struct boolean_setting : typed_setting<setting_type::boolean>
    {
        using typed_setting::typed_setting;
        bool m_value = false;
    };

    struct float_setting : typed_setting<setting_type::float_value>
    {
        using typed_setting::typed_setting;
        float       m_value  = 0.0f;
        float_range m_range  = {};
        std::string m_suffix = {};
    };

    struct int_setting : typed_setting<setting_type::int_value>
    {
        using typed_setting::typed_setting;
        int         m_value  = 0;
        int_range   m_range  = {};
        std::string m_suffix = {};
    };

    struct float_range_setting : typed_setting<setting_type::float_range>
    {
        using typed_setting::typed_setting;
        float_range m_value  = {};
        float_range m_range  = {};
        std::string m_suffix = {};
    };

    struct int_range_setting : typed_setting<setting_type::int_range>
    {
        using typed_setting::typed_setting;
        int_range   m_value  = {};
        int_range   m_range  = {};
        std::string m_suffix = {};
    };

    struct text_setting : typed_setting<setting_type::text>
    {
        using typed_setting::typed_setting;
        std::string m_value = {};
    };

    struct bind_setting : typed_setting<setting_type::bind>
    {
        using typed_setting::typed_setting;
        ImGuiKey                   m_bound_key = ImGuiKey_None;
        std::vector<bind_modifier> m_modifiers = {};
        bind_action                m_action    = bind_action::toggle;
    };

    struct key_setting : typed_setting<setting_type::key>
    {
        using typed_setting::typed_setting;
        ImGuiKey m_bound_key = ImGuiKey_None;
    };

    struct choose_setting : typed_setting<setting_type::choose>
    {
        using typed_setting::typed_setting;
        std::string              m_value   = {};
        std::vector<std::string> m_choices = {};
    };

    struct multi_choose_setting : typed_setting<setting_type::multi_choose>
    {
        using typed_setting::typed_setting;
        std::vector<std::string> m_value       = {};
        std::vector<std::string> m_choices     = {};
        bool                     m_allow_empty = true;
    };

    struct choice_setting : typed_setting<setting_type::choice>
    {
        struct mode
        {
            std::string  m_name     = {};
            setting_list m_settings = {};
        };

        using typed_setting::typed_setting;
        std::string       m_active = {};
        std::vector<mode> m_modes  = {};
    };

    struct color_setting : typed_setting<setting_type::color>
    {
        using typed_setting::typed_setting;
        std::uint32_t m_value = 0xFF4677FF;
    };

    struct configurable_setting : typed_setting<setting_type::configurable>
    {
        using typed_setting::typed_setting;
        setting_list m_settings            = {};
        bool         m_hide_expand_control = false;
    };

    struct togglable_setting : typed_setting<setting_type::togglable>
    {
        using typed_setting::typed_setting;
        setting_list                                                               m_settings = {};
        std::function<void(std::string_view, const std::function<void()>&, float)> m_control  = {};
    };

    struct vector2_f_setting : typed_setting<setting_type::vector2_f>
    {
        using typed_setting::typed_setting;
        vector2_f m_value = {};
    };

    struct vector3_f_setting : typed_setting<setting_type::vector3_f>
    {
        using typed_setting::typed_setting;
        vector3_f m_value = {};
    };

    struct bind_input_state
    {
        const bind_setting*        m_setting                  = nullptr;
        ImGuiKey                   m_bound_key                = ImGuiKey_None;
        std::vector<bind_modifier> m_modifiers                = {};
        bind_action                m_action                   = bind_action::toggle;
        bool                       m_is_active                = false;
        bool                       m_is_previously_enabled    = false;
        bool                       m_is_repeated              = false;
        bool                       m_is_blocked_until_release = false;
        double                     m_pressed_at               = 0;
    };

    struct key_action
    {
        std::shared_ptr<key_setting> m_setting                  = {};
        std::function<void()>        m_callback                 = {};
        ImGuiKey                     m_previous_key             = ImGuiKey_None;
        bool                         m_is_blocked_until_release = false;
    };

    struct module
    {
        std::string             m_name                = {};
        std::string             m_tag                 = {};
        bool                    m_is_enabled          = false;
        bool                    m_is_expanded         = false;
        setting_list            m_settings            = {};
        bind_input_state        m_bind_input          = {};
        std::vector<key_action> m_key_actions         = {};
        std::optional<bool>     m_show_expand_control = {};
    };

    struct category
    {
        std::string         m_name    = {};
        icon_id             m_icon    = icon_id::icon_world;
        std::vector<module> m_modules = {};
    };

    struct module_options
    {
        std::optional<bool>     m_show_expand_control = {};
        std::vector<key_action> m_key_actions         = {};
    };

    struct group_options
    {
        bool m_hide_expand_control = false;
    };

    inline constexpr std::string_view module_bind_setting_name   = "Bind";
    inline constexpr std::string_view module_mode_setting_name   = "Mode";
    inline constexpr std::string_view module_hidden_setting_name = "Hidden";

    category                              make_category(std::string name, icon_id icon, std::vector<module> modules);
    ui::module                            make_module(std::string name, setting_list settings, module_options options = {});
    std::shared_ptr<label_setting>        make_label(std::string text);
    std::shared_ptr<label_setting>        make_label(std::string name, std::function<std::string()> text_provider);
    std::shared_ptr<button_setting>       make_button(std::string name, std::function<void()> callback);
    std::shared_ptr<boolean_setting>      make_boolean(std::string name, bool initial = false);
    std::shared_ptr<float_setting>        make_float(std::string name, float initial, float minimum, float maximum, std::string suffix = {});
    std::shared_ptr<int_setting>          make_int(std::string name, int initial, int minimum, int maximum, std::string suffix = {});
    std::shared_ptr<float_range_setting>  make_float_range(std::string name, float_range initial, float minimum, float maximum, std::string suffix = {});
    std::shared_ptr<int_range_setting>    make_int_range(std::string name, int_range initial, int minimum, int maximum, std::string suffix = {});
    std::shared_ptr<text_setting>         make_text(std::string name, std::string initial = {});
    std::shared_ptr<bind_setting>         make_bind(std::string name, ImGuiKey key = ImGuiKey_None, bind_action action = bind_action::toggle, std::vector<bind_modifier> modifiers = {});
    std::shared_ptr<key_setting>          make_key(std::string name, ImGuiKey key);
    std::shared_ptr<choose_setting>       make_choose(std::string name, std::vector<std::string> choices);
    std::shared_ptr<multi_choose_setting> make_multi_choose(std::string name, std::vector<std::string> choices, std::vector<std::string> initial, bool allow_empty);
    std::shared_ptr<choice_setting>       make_choice(std::string name, std::vector<choice_setting::mode> modes);
    std::shared_ptr<color_setting>        make_color(std::string name, std::uint32_t initial);
    std::shared_ptr<configurable_setting> make_group(std::string name, setting_list children, group_options options = {});
    std::shared_ptr<togglable_setting>    make_togglable(std::string name, std::shared_ptr<boolean_setting> enabled, setting_list children = {});
    std::shared_ptr<vector2_f_setting>    make_vector2_f(std::string name, vector2_f initial);
    std::shared_ptr<vector3_f_setting>    make_vector3_f(std::string name, vector3_f initial);
}
