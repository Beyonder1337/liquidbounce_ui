#include "menu.h"

#include <array>
#include <cstddef>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../hud/components.h"
#include "../hud/editor.h"
#include "../hud/hud.h"
#include "../widgets/binding.h"
#include "clickgui.h"
#include "configs.h"
#include "ui/context.h"

namespace ui::menu
{
    namespace
    {
        enum class menu_tab
        {
            click_gui,
            hud_editor,
            configs
        };

        ui::menu::menu_tab g_active_tab        = ui::menu::menu_tab::click_gui;
        bool               g_was_editor_active = false;

        bool is_editor_active()
        {
            return g_is_visible && g_active_tab == ui::menu::menu_tab::hud_editor;
        }

        bool render_tab_bar(menu_tab& active, float opacity)
        {
            if (opacity <= 0)
            {
                return false;
            }
            constexpr std::array             titles   = std::to_array<const char*>({"ClickGUI", "HUD Editor", "Configs"});
            std::array<float, titles.size()> widths   = {};
            const ImGuiViewport&             viewport = *ImGui::GetMainViewport();
            ImGui::PushFont(ui::get_context().get_font(font_weight::medium), ui::common::scaled(14));
            float width = ui::common::scaled(12 + 5 * static_cast<int>(titles.size() - 1));
            for (std::size_t index = 0; index < titles.size(); ++index)
            {
                widths[index]  = ImGui::CalcTextSize(titles[index]).x + ui::common::scaled(30);
                width         += widths[index];
            }
            const float  height = ui::common::scaled(14 + 14 + 12);
            const ImVec2 start  = {viewport.Pos.x + (viewport.Size.x - width) / 2, viewport.Pos.y + ui::common::scaled(15 - 20 * (1 - opacity))};
            const ImVec2 end    = {start.x + width, start.y + height};
            ImGui::SetNextWindowPos(start);
            ImGui::SetNextWindowSize({width, height});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
            constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
            ImGui::Begin("##clickgui_tabs", nullptr, flags | (g_is_visible ? 0 : ImGuiWindowFlags_NoInputs));
            ui::common::bring_window_to_front();
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
            ui::common::draw_shadow(draw_list, start, end, common::settings_background, height / 2);
            draw_list.AddRectFilled(start, end, common::with_alpha(common::tab_background), height / 2);
            draw_list.PopClipRect();
            bool                             changed = false;
            float                            x       = ui::common::scaled(6);
            std::array<float, titles.size()> offsets = {};
            std::array<bool, titles.size()>  hovered = {};
            for (std::size_t index = 0; index < titles.size(); ++index)
            {
                offsets[index] = x;
                ImGui::PushID(static_cast<int>(index));
                ImGui::SetCursorPos({x, ui::common::scaled(6)});
                if (ImGui::InvisibleButton("tab", {widths[index], height - ui::common::scaled(12)}))
                {
                    const menu_tab next  = static_cast<menu_tab>(index);
                    changed             |= next != active;
                    active               = next;
                }
                hovered[index]  = ImGui::IsItemHovered();
                x              += widths[index] + ui::common::scaled(5);
                ImGui::PopID();
            }
            const std::size_t selected_index  = static_cast<std::size_t>(active);
            const ImGuiID     selection_id    = ImGui::GetID("selection");
            const float       selection_x     = ui::common::animate(selection_id, "position", offsets[selected_index], 0.2f, offsets[selected_index]);
            const float       selection_width = ui::common::animate(selection_id, "width", widths[selected_index], 0.2f, widths[selected_index]);
            for (std::size_t index = 0; index < titles.size(); ++index)
            {
                ImGui::PushID(static_cast<int>(index));
                const ImVec2 minimum = {start.x + offsets[index], start.y + ui::common::scaled(6)};
                const ImVec2 maximum = {minimum.x + widths[index], end.y - ui::common::scaled(6)};
                draw_list.AddRectFilled(minimum, maximum, ui::common::animate_color(ImGui::GetID("style"), "background", hovered[index] && selected_index != index ? common::tab_hover : IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0)), height / 2);
                ImGui::PopID();
            }
            const ImVec2 selection_minimum = {start.x + selection_x, start.y + ui::common::scaled(6)};
            const ImVec2 selection_maximum = {selection_minimum.x + selection_width, end.y - ui::common::scaled(6)};
            draw_list.AddRectFilled(selection_minimum, selection_maximum, common::with_alpha(common::chip_selected), height / 2);
            draw_list.AddRect(selection_minimum, selection_maximum, common::with_alpha(common::accent), height / 2);
            for (std::size_t index = 0; index < titles.size(); ++index)
            {
                ImGui::PushID(static_cast<int>(index));
                const ImVec2 minimum = {start.x + offsets[index], start.y + ui::common::scaled(6)};
                draw_list.AddText({minimum.x + ui::common::scaled(15), minimum.y + ui::common::scaled(7)}, ui::common::animate_color(ImGui::GetID("style"), "text", selected_index == index || hovered[index] ? common::text : common::text_dimmed, common::text_dimmed), titles[index]);
                ImGui::PopID();
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
            ImGui::PopFont();
            return changed;
        }
    }

    void init()
    {
        g_active_tab        = ui::menu::menu_tab::click_gui;
        g_was_editor_active = false;
        ui::menu::init_config_page();
    }

    bool is_click_gui_active()
    {
        return g_is_visible && g_active_tab == ui::menu::menu_tab::click_gui;
    }

    bool is_configs_active()
    {
        return g_is_visible && g_active_tab == ui::menu::menu_tab::configs;
    }

    bool render()
    {
        constexpr ImGuiID animation = ui::common::animation_channel_id("tabbed_clickgui");
        const float       opacity   = ui::common::animate(animation, "visibility", g_is_visible ? 1.0f : 0.0f, 0.2f);
        const bool        changed   = render_tab_bar(g_active_tab, opacity);
        hud::set_notification_visibility(!g_is_visible || is_click_gui_active(), is_configs_active());
        if (changed)
        {
            widgets::cancel_key_capture();
            ui::hud::unmount_editor();
        }
        const bool editor = is_editor_active();
        if (!editor && g_was_editor_active)
        {
            ui::hud::unmount_editor();
        }
        g_was_editor_active = editor;
        ui::menu::render_click_gui(g_active_tab == ui::menu::menu_tab::click_gui);
        ui::menu::render_config_page(g_active_tab == ui::menu::menu_tab::configs);
        hud::render(editor);
        ui::hud::render_editor(editor);
        ui::common::bring_window_to_front("##clickgui_tabs");
        return changed;
    }
}
