#include "ui/app.h"

#include <stdexcept>
#include <utility>
#include <vector>

#include <imgui/imgui.h>

#include "common/animation.h"
#include "common/callback.h"
#include "common/drawing.h"
#include "common/style.h"
#include "config/store.h"
#include "hud/components.h"
#include "hud/editor.h"
#include "hud/hud.h"
#include "menu/clickgui.h"
#include "menu/menu.h"
#include "runtime.h"
#include "settings/view.h"
#include "ui/context.h"
#include "widgets/binding.h"
#include "widgets/dropdown.h"
#include "widgets/state.h"
#include "widgets/text_input.h"

namespace ui
{
    namespace
    {
        bool g_is_initialized = false;

        class style_scope
        {
        public:
            style_scope()
            {
                common::apply_style();
            }

            ~style_scope()
            {
                m_style = m_previous_style;
            }

            style_scope(const style_scope&)            = delete;
            style_scope& operator=(const style_scope&) = delete;

        private:
            ImGuiStyle& m_style          = ImGui::GetStyle();
            ImGuiStyle  m_previous_style = m_style;
        };
    }

    void init(const ui::context& context, std::vector<ui::category> categories)
    {
        if (!context.get_font(font_weight::regular))
        {
            throw std::invalid_argument("UI initialization requires at least one font");
        }
        ui::validate_catalog_with_categories(categories);
        if (g_is_initialized)
        {
            shutdown();
        }
        widgets::reset_widget_state();
        settings::clear_cached_state();
        common::clear_animation_state();
        ui::set_context(context);
        g_categories = std::move(categories);
        ui::init_hud_components();
        ui::config::init(context.get_configs_directory());
        ui::menu::init_click_gui();
        hud::init();
        ui::init_runtime(ui::hud::notify_module);
        menu::init();
        g_is_initialized = true;
    }

    void render()
    {
        common::callback_scope callbacks = {};
        IM_ASSERT(g_is_initialized);
        if (!g_is_initialized)
        {
            return;
        }
        const style_scope style = {};
        common::begin_animation_frame();
        widgets::collect_widget_state();
        settings::collect_cached_state();
        const ImVec2 viewport_size = ImGui::GetMainViewport()->Size;
        const bool   is_drawable   = viewport_size.x > 0 && viewport_size.y > 0;
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        widgets::begin_dropdown_frame();
        bool is_tab_changed = false;
        if (is_drawable)
        {
            ui::synchronize_module_tags();
            is_tab_changed = menu::render();
        }
        else
        {
            ui::hud::unmount_editor();
        }
        widgets::update_key_capture(is_drawable && menu::g_is_visible);
        const bool is_capturing         = widgets::is_key_capture_blocking_input();
        const bool is_editing           = widgets::is_editing_input();
        bool       is_menu_key_consumed = false;
        if (is_drawable && !ImGui::GetIO().AppFocusLost && !is_capturing && !is_editing && ui::is_input_pressed(menu::g_toggle_key))
        {
            menu::g_is_visible   = !menu::g_is_visible;
            is_menu_key_consumed = true;
            hud::set_notification_visibility(!menu::g_is_visible || menu::is_click_gui_active(), menu::is_configs_active());
        }
        if (!menu::g_is_visible)
        {
            widgets::cancel_key_capture();
            ui::hud::unmount_editor();
        }
        widgets::render_dropdown_popup(is_drawable && menu::is_click_gui_active() && !is_tab_changed);
        const bool is_activation_allowed = is_drawable && !is_capturing && !is_editing && !is_menu_key_consumed;
        ui::update_module_input(is_activation_allowed, is_capturing, menu::g_is_visible);
        ui::synchronize_hud_components();
        if (!is_drawable)
        {
            ui::menu::unmount_click_gui_settings();
        }
        ImGui::PopFont();
        const ui::context&   context  = ui::get_context();
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        if (is_drawable && menu::g_is_visible && !ImGui::GetIO().AppFocusLost && context.get_icon_atlas() != ImTextureID_Invalid && ImGui::IsMousePosValid() && ImGui::IsMouseHoveringRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y}, false))
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            const float  size  = ui::common::scaled(24);
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            ui::common::draw_icon(*ImGui::GetForegroundDrawList(), ui::icon_id::icon_cursor, {mouse.x + size * 0.5f, mouse.y + size * 0.5f}, size, common::text);
        }
    }

    void shutdown()
    {
        if (!g_is_initialized)
        {
            return;
        }
        widgets::reset_widget_state();
        menu::unmount_click_gui_settings();
        ui::hud::unmount_editor();
        hud::init();
        settings::clear_cached_state();
        common::clear_animation_state();
        ui::shutdown_runtime();
        g_categories.clear();
        set_context({});
        g_is_initialized = false;
    }

    void set_scale(float scale)
    {
        if (g_is_initialized)
        {
            ui::context context = get_context();
            context.set_scale(scale);
            set_context(context);
        }
    }

    void submit_key_press(ImGuiKey key)
    {
        if (g_is_initialized)
        {
            widgets::record_key_capture_press(key);
        }
    }
}
