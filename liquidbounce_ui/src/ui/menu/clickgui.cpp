#include "clickgui.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/callback.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../runtime.h"
#include "../settings/view.h"
#include "category_panel.h"
#include "menu.h"
#include "ui/catalog.h"

namespace ui::menu
{
    namespace
    {
        constexpr float initial_opacity = 0.0f;

        unsigned int                      g_max_panel_z_index     = 0;
        std::vector<category_panel_state> g_panels                = {};
        std::vector<std::size_t>          g_panel_order           = {};
        bool                              g_is_previously_visible = g_is_visible;
        bool                              g_is_page_mounted       = false;
        bool                              g_is_layout_initialized = false;

        ImVec2 initial_panel_position(std::size_t index, std::size_t count)
        {
            const ImGuiViewport& viewport = *ImGui::GetMainViewport();
            const float          step     = ui::common::scaled(50);
            const float          height   = ui::common::scaled(ui::common::header_height) + step * static_cast<float>(count - 1);
            return {viewport.Pos.x + std::max(0.0f, (viewport.Size.x - ui::common::scaled(ui::common::panel_width)) * 0.5f), viewport.Pos.y + std::max(0.0f, (viewport.Size.y - height) * 0.5f) + step * static_cast<float>(index)};
        }

        void synchronize_panels()
        {
            const std::vector<ui::category>& categories = ui::g_categories;
            bool                             is_changed = categories.size() != g_panels.size();
            for (std::size_t index = 0; !is_changed && index < categories.size(); ++index)
            {
                is_changed = categories[index].m_name != g_panels[index].m_category_name;
            }
            if (!is_changed)
            {
                return;
            }
            std::vector<category_panel_state> panels = {};
            panels.reserve(categories.size());
            for (std::size_t index = 0; index < categories.size(); ++index)
            {
                const ui::category& category = categories[index];
                const auto          existing = std::ranges::find(g_panels, category.m_name, &category_panel_state::m_category_name);
                if (existing != g_panels.end())
                {
                    panels.push_back(std::move(*existing));
                }
                else
                {
                    category_panel_state state = {};
                    state.m_category_name      = category.m_name;
                    state.m_content_height     = ui::common::scaled(ui::common::module_height) * static_cast<float>(category.m_modules.size());
                    if (g_is_layout_initialized)
                    {
                        state.m_position = initial_panel_position(index, categories.size());
                    }
                    panels.push_back(std::move(state));
                }
            }
            g_panels = std::move(panels);
        }
    }

    void init_click_gui()
    {
        g_panels.clear();
        g_panel_order.clear();
        g_max_panel_z_index     = 0;
        g_is_previously_visible = g_is_visible;
        g_is_layout_initialized = false;
        g_is_page_mounted       = false;
        synchronize_panels();
    }

    void unmount_click_gui_settings()
    {
        for (const ui::category& category : ui::g_categories)
        {
            for (const ui::module& module : category.m_modules)
            {
                settings::unmount_settings(module.m_settings);
            }
        }
    }

    void render_click_gui(bool is_active)
    {
        common::callback_scope callbacks = {};
        synchronize_panels();
        const bool is_visible  = g_is_visible && is_active;
        const bool is_mounting = is_visible && !g_is_page_mounted;
        if (!is_visible && g_is_previously_visible)
        {
            for (category_panel_state& state : g_panels)
            {
                state.m_drag_button = -1;
                state.m_show_grid   = false;
            }
        }
        g_is_previously_visible  = is_visible;
        g_is_page_mounted       |= is_visible;
        const float opacity      = ui::common::animate(ImGui::GetID("clickgui"), "visibility", is_visible ? 1.0f : 0.0f, 0.2f, initial_opacity);
        if (!is_visible && opacity <= 0)
        {
            if (g_is_page_mounted)
            {
                unmount_click_gui_settings();
            }
            g_is_page_mounted = false;
            return;
        }
        if (!g_is_layout_initialized && !g_panels.empty())
        {
            const ImGuiViewport& viewport = *ImGui::GetMainViewport();
            if (viewport.Size.x <= 0 || viewport.Size.y <= 0)
            {
                return;
            }
            for (std::size_t index = 0; index < g_panels.size(); ++index)
            {
                g_panels[index].m_position = initial_panel_position(index, g_panels.size());
            }
            g_is_layout_initialized = true;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
        ui::common::content_scope visibility = ui::common::content_scope(is_visible);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
        std::vector<std::size_t>& order = g_panel_order;
        order.resize(g_panels.size());
        std::iota(order.begin(), order.end(), static_cast<std::size_t>(0));
        std::ranges::sort(order, [](std::size_t left, std::size_t right)
        {
            return g_panels[left].m_z_order == g_panels[right].m_z_order ? left < right : g_panels[left].m_z_order < g_panels[right].m_z_order;
        });
        if (g_max_panel_z_index > std::numeric_limits<unsigned int>::max() / 2)
        {
            g_max_panel_z_index = 0;
            for (const std::size_t index : order)
            {
                g_panels[index].m_z_order = ++g_max_panel_z_index;
            }
        }
        for (const std::size_t index : order)
        {
            render_category_panel(ui::g_categories[index], g_panels[index], g_max_panel_z_index, is_mounting, is_visible);
            if (!std::ranges::equal(ui::g_categories, g_panels, {}, &ui::category::m_name, &category_panel_state::m_category_name))
            {
                break;
            }
        }
        if (is_visible && std::ranges::any_of(g_panels, [](const category_panel_state& state)
        {
            return state.m_drag_button >= 0 && state.m_show_grid;
        }))
        {
            const ImGuiViewport& viewport  = *ImGui::GetMainViewport();
            ImDrawList&          draw_list = *ImGui::GetBackgroundDrawList();
            const ImVec2         maximum   = {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y};
            const float          step      = ui::common::scaled(ui::common::panel_grid_size);
            for (float x = viewport.Pos.x; x < maximum.x; x += step)
            {
                draw_list.AddLineV(x, viewport.Pos.y, maximum.y, common::with_alpha(common::grid), ui::common::scaled(1));
            }
            for (float y = viewport.Pos.y; y < maximum.y; y += step)
            {
                draw_list.AddLineH(viewport.Pos.x, maximum.x, y, common::with_alpha(common::grid), ui::common::scaled(1));
            }
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleVar();
    }
}
