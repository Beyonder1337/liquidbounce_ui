#include <algorithm>
#include <cstddef>
#include <limits>
#include <list>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../runtime.h"
#include "component.h"
#include "components.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::hud
{
    namespace
    {
        enum class notification_type
        {
            module,
            config_saved,
            config_loaded
        };

        struct card_layout
        {
            float m_height           = 0;
            float m_title_row_height = 0;
        };

        struct notification_state
        {
            notification_type m_type           = notification_type::module;
            std::string       m_name           = {};
            std::string       m_category       = {};
            ImGuiID           m_animation_id   = 0;
            double            m_expires_at     = 0;
            float             m_target_y       = 0;
            float             m_position_y     = 0;
            float             m_opacity        = 0;
            card_layout       m_layout         = {};
            bool              m_is_enabled     = false;
            bool              m_is_exiting     = false;
            bool              m_is_initialized = false;
        };

        constexpr float  card_width              = 300.0f;
        constexpr float  card_padding            = 10.0f;
        constexpr float  card_icon_size          = 40.0f;
        constexpr float  config_icon_size        = 24.0f;
        constexpr float  text_spacing            = 10.0f;
        constexpr float  notification_title_size = 14.0f;
        constexpr float  notification_body_size  = 12.0f;
        constexpr float  card_animation_duration = 0.2f;
        constexpr ImU32  background_color        = IM_COL32(0, 0, 0, 173);
        constexpr ImU32  enabled_color           = IM_COL32(77, 172, 104, 255);
        constexpr ImU32  loaded_color            = IM_COL32(155, 107, 235, 255);
        constexpr float  notification_spacing    = 10.0f;
        constexpr float  animation_duration      = 0.2f;
        constexpr double notification_lifetime   = 3.0;

        std::list<notification_state> notifications              = {};
        float                         notifications_height       = 0;
        bool                          allow_module_notifications = false;
        bool                          allow_config_notifications = false;

        const char* title(const notification_state& state)
        {
            switch (state.m_type)
            {
                case notification_type::module:        return state.m_is_enabled ? "Enabled" : "Disabled";
                case notification_type::config_saved:  return "Config saved";
                case notification_type::config_loaded: return "Config loaded";
            }
            return "";
        }

        ImU32 icon_background(const notification_state& state)
        {
            switch (state.m_type)
            {
                case notification_type::module:        return state.m_is_enabled ? enabled_color : common::error;
                case notification_type::config_saved:  return common::accent;
                case notification_type::config_loaded: return loaded_color;
            }
            return common::accent;
        }

        void draw_module_icon(ImDrawList& draw_list, const notification_state& state, ImVec2 center, ImU32 foreground)
        {
            const float knob_position     = ui::common::animate(state.m_animation_id, "toggle_position", state.m_is_enabled ? 0.62f : 0.38f, card_animation_duration, state.m_is_enabled ? 0.62f : 0.38f);
            const float track_half_width  = ui::common::scaled(9);
            const float track_half_height = ui::common::scaled(2.15214f * 0.5f);
            draw_list.AddRectFilled({center.x - track_half_width, center.y - track_half_height}, {center.x + track_half_width, center.y + track_half_height}, foreground, track_half_height);
            draw_list.AddCircleFilled({center.x + ui::common::scaled(card_icon_size) * (knob_position - 0.5f), center.y}, ui::common::scaled(5), foreground);
        }

        card_layout measure_card(const notification_state& state)
        {
            const ui::context& context        = ui::get_context();
            const float        text_width     = ui::common::scaled(card_width - 2 * card_padding - card_icon_size - text_spacing);
            const float        title_height   = context.get_font(font_weight::bold)->CalcTextSizeA(ui::common::scaled(notification_title_size), std::numeric_limits<float>::max(), text_width, title(state)).y / context.get_scale();
            const float        message_height = context.get_font(font_weight::regular)->CalcTextSizeA(ui::common::scaled(notification_body_size), std::numeric_limits<float>::max(), text_width, state.m_name.c_str()).y / context.get_scale();
            const float        content_height = std::max(card_icon_size, title_height + message_height);
            return {2 * card_padding + content_height, title_height + (content_height - title_height - message_height) * 0.5f};
        }

        void initialize_animation(notification_state& state)
        {
            ui::common::push_id(state.m_category);
            ui::common::push_id(state.m_name);
            state.m_animation_id = ImGui::GetID(static_cast<int>(state.m_type));
            ImGui::PopID();
            ImGui::PopID();
            ui::common::reset_animation(state.m_animation_id, "visibility", 0);
            ui::common::reset_animation(state.m_animation_id, "sort_position", state.m_target_y);
            if (state.m_type == notification_type::module)
            {
                ui::common::reset_animation(state.m_animation_id, "toggle_position", state.m_is_enabled ? 0.62f : 0.38f);
            }
            ui::common::reset_color_animation(state.m_animation_id, "icon_background", icon_background(state));
            state.m_position_y     = state.m_target_y;
            state.m_is_initialized = true;
        }

        void draw_card(ImDrawList& draw_list, const notification_state& state, ImVec2 start, float opacity)
        {
            const ui::context& context       = ui::get_context();
            const float        width         = ui::common::scaled(card_width);
            const float        height        = ui::common::scaled(state.m_layout.m_height);
            const float        padding       = ui::common::scaled(card_padding);
            const float        icon_size     = ui::common::scaled(card_icon_size);
            const ImVec2       end           = {start.x + width, start.y + height};
            const ImVec2       icon_start    = {start.x + padding, start.y + padding};
            const ImVec2       center        = {icon_start.x + icon_size * 0.5f, icon_start.y + icon_size * 0.5f};
            const ImVec4       target_color  = ImGui::ColorConvertU32ToFloat4(icon_background(state));
            ImVec4             icon_color    = ui::common::animate_color(state.m_animation_id, "icon_background", target_color, target_color, card_animation_duration);
            icon_color.w                    *= opacity;
            draw_list.PushClipRect(start, end, true);
            draw_list.AddRectFilled(start, end, common::with_alpha(background_color, opacity), ui::common::scaled(5));
            draw_list.AddRectFilled(icon_start, {icon_start.x + icon_size, icon_start.y + icon_size}, ImGui::GetColorU32(icon_color), ui::common::scaled(4));
            const ImU32 icon_foreground = common::with_alpha(common::text, opacity);
            if (state.m_type == notification_type::module)
            {
                draw_module_icon(draw_list, state, center, icon_foreground);
            }
            else
            {
                const ui::icon_id icon = state.m_type == notification_type::config_saved ? ui::icon_id::icon_saved : ui::icon_id::icon_loaded;
                ui::common::draw_icon(draw_list, icon, center, ui::common::scaled(config_icon_size), icon_foreground);
            }
            const ImVec2 text_start = {icon_start.x + icon_size + ui::common::scaled(text_spacing), icon_start.y};
            const float  text_width = end.x - padding - text_start.x;
            draw_list.PushClipRect(text_start, {end.x - padding, end.y - padding}, true);
            draw_list.AddText(context.get_font(font_weight::bold), ui::common::scaled(notification_title_size), text_start, common::with_alpha(common::text, opacity), title(state), nullptr, text_width);
            draw_list.AddText(context.get_font(font_weight::regular), ui::common::scaled(notification_body_size), {text_start.x, text_start.y + ui::common::scaled(state.m_layout.m_title_row_height)}, common::with_alpha(common::text_dimmed, opacity), state.m_name.c_str(), nullptr, text_width);
            draw_list.PopClipRect();
            draw_list.PopClipRect();
        }

        bool is_allowed(notification_type type)
        {
            switch (type)
            {
                case notification_type::module:        return allow_module_notifications;
                case notification_type::config_saved:
                case notification_type::config_loaded: return allow_config_notifications;
            }
            return false;
        }

        void notify(notification_type type, std::string_view name, bool is_enabled, std::string_view category = {})
        {
            const hud::component* component = ui::get_component(hud::component_type::notifications);
            if (!component || !component->m_is_enabled || !is_allowed(type))
            {
                return;
            }
            const auto existing = std::ranges::find_if(notifications, [type, name, category](const notification_state& state)
            {
                return state.m_type == type && state.m_name == name && state.m_category == category;
            });
            if (existing != notifications.end())
            {
                existing->m_is_enabled = is_enabled;
                existing->m_is_exiting = false;
                existing->m_expires_at = ImGui::GetTime() + notification_lifetime;
                notifications.splice(notifications.begin(), notifications, existing);
                return;
            }
            notification_state state = {};
            state.m_type             = type;
            state.m_name             = name;
            state.m_category         = category;
            state.m_is_enabled       = is_enabled;
            state.m_expires_at       = ImGui::GetTime() + notification_lifetime;
            notifications.push_front(std::move(state));
        }
    }

    void init_notifications()
    {
        notifications.clear();
        notifications_height       = 0;
        allow_module_notifications = false;
        allow_config_notifications = false;
    }

    void set_notification_visibility(bool allow_module, bool allow_config)
    {
        allow_module_notifications = allow_module;
        allow_config_notifications = allow_config;
    }

    void notify_module(std::string_view category_name, std::string_view module_name, bool is_enabled)
    {
        notify(notification_type::module, module_name, is_enabled, category_name);
    }

    void notify_config_saved(std::string_view config_name)
    {
        notify(notification_type::config_saved, config_name, false);
    }

    void notify_config_loaded(std::string_view config_name)
    {
        notify(notification_type::config_loaded, config_name, false);
    }

    ImVec2 prepare_notifications(bool is_visible)
    {
        if (!is_visible)
        {
            notifications.clear();
        }
        std::erase_if(notifications, [](const notification_state& state)
        {
            return !is_allowed(state.m_type);
        });
        notifications_height = 0;
        if (notifications.empty())
        {
            return {};
        }
        const double now = ImGui::GetTime();
        for (notification_state& state : notifications)
        {
            state.m_layout = measure_card(state);
            if (!state.m_is_exiting && now >= state.m_expires_at)
            {
                state.m_is_exiting = true;
                state.m_target_y   = state.m_position_y;
            }
        }
        float bottom       = 0;
        bool  has_previous = false;
        for (notification_state& state : std::views::reverse(notifications))
        {
            if (!state.m_is_exiting)
            {
                if (has_previous)
                {
                    bottom += notification_spacing;
                }
                bottom           += state.m_layout.m_height;
                state.m_target_y  = -bottom;
                has_previous      = true;
            }
        }
        ImGui::PushID("notifications");
        for (auto iterator = notifications.begin(); iterator != notifications.end();)
        {
            notification_state& state = *iterator;
            if (!state.m_is_initialized)
            {
                initialize_animation(state);
            }
            state.m_opacity    = ui::common::animate(state.m_animation_id, "visibility", state.m_is_exiting ? 0.0f : 1.0f, animation_duration);
            state.m_position_y = ui::common::animate(state.m_animation_id, "sort_position", state.m_target_y, animation_duration, state.m_target_y);
            if (state.m_is_exiting && state.m_opacity <= 0.0f)
            {
                iterator = notifications.erase(iterator);
                continue;
            }
            notifications_height = std::max(notifications_height, -state.m_position_y);
            ++iterator;
        }
        ImGui::PopID();
        return notifications.empty() ? ImVec2{} : ImVec2{card_width, notifications_height};
    }

    void render_notifications(ImVec2 origin, ImDrawList& draw_list)
    {
        for (const notification_state& state : notifications)
        {
            const ImVec2 start = {origin.x + ui::common::scaled(30) * (1 - state.m_opacity), origin.y + ui::common::scaled(notifications_height + state.m_position_y)};
            draw_card(draw_list, state, start, state.m_opacity);
        }
    }
}
