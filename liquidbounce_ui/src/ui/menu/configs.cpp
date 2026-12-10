#include "configs.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/callback.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../config/store.h"
#include "../hud/editor.h"
#include "../hud/hud.h"
#include "../widgets/binding.h"
#include "../widgets/text_input.h"
#include "clickgui.h"
#include "menu.h"
#include "ui/context.h"

namespace ui::menu
{
    namespace
    {
        std::string config_name = {};
        bool        was_visible = false;

        void render_entry(const ui::config::config_entry& entry)
        {
            const ImVec2 start  = ImGui::GetCursorScreenPos();
            const float  width  = ImGui::GetContentRegionAvail().x;
            const float  height = ui::common::scaled(34);
            ImGui::PushID(static_cast<int>(entry.m_ui_id));
            if (ImGui::InvisibleButton("load", {width, height}) && ui::config::load(entry.m_filename))
            {
                config_name = entry.m_name;
                widgets::cancel_key_capture();
                ui::hud::unmount_editor();
                ui::menu::unmount_click_gui_settings();
                ui::hud::notify_config_loaded(entry.m_name);
            }
            const bool   selected  = ui::config::selected_file() == entry.m_filename;
            const bool   hovered   = ImGui::IsItemHovered();
            ImDrawList&  draw_list = *ImGui::GetWindowDrawList();
            const ImVec2 end       = {start.x + width, start.y + height};
            draw_list.AddRectFilled(start, end, ui::common::animate_color(ImGui::GetID("style"), "background", selected ? common::chip_selected : (hovered ? common::module_hover : IM_COL32(0, 0, 0, 0)), IM_COL32(0, 0, 0, 0)), ui::common::scaled(3));
            if (selected)
            {
                draw_list.AddRectFilled(start, {start.x + ui::common::scaled(2), end.y}, common::with_alpha(common::accent), ui::common::scaled(1));
            }
            draw_list.PushClipRect(start, end, true);
            draw_list.AddText({start.x + ui::common::scaled(10), start.y + (height - ImGui::GetFontSize()) / 2}, common::with_alpha(selected || hovered ? common::text : common::text_dimmed), entry.m_name.c_str());
            draw_list.PopClipRect();
            ImGui::PopID();
            ui::common::space(3);
        }
    }

    void init_config_page()
    {
        config_name.clear();
        was_visible = false;
    }

    void render_config_page(bool is_active)
    {
        common::callback_scope callbacks = {};
        const bool             visible   = g_is_visible && is_active;
        if (visible)
        {
            ui::config::refresh(!was_visible);
        }
        was_visible                 = visible;
        constexpr ImGuiID animation = ui::common::animation_channel_id("configs");
        const float       opacity   = ui::common::animate(animation, "visibility", visible ? 1.0f : 0.0f, 0.2f);
        if (opacity <= 0)
        {
            return;
        }
        const ImGuiViewport& viewport        = *ImGui::GetMainViewport();
        const float          width           = std::min(ui::common::scaled(540), std::max(1.0f, viewport.Size.x - ui::common::scaled(30)));
        const float          height          = std::min(ui::common::scaled(500), std::max(1.0f, viewport.Size.y - ui::common::scaled(140)));
        const float          header_height   = std::min(ui::common::scaled(ui::common::header_height), height);
        const float          animated_height = header_height + (height - header_height) * opacity;
        const ImVec2         start           = {viewport.Pos.x + (viewport.Size.x - width) / 2, viewport.Pos.y + (viewport.Size.y - height) / 2};
        const ImVec2         end             = {start.x + width, start.y + animated_height};
        const float          padding         = ui::common::scaled(16);
        ImGui::SetNextWindowPos(start);
        ImGui::SetNextWindowSize({width, animated_height});
        ImGui::SetNextWindowScroll({0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
        constexpr ImGuiWindowFlags flags       = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
        const ImGuiWindowFlags     input_flags = visible ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs;
        const bool                 drawable    = ImGui::Begin("##configs", nullptr, flags | input_flags);
        ui::common::bring_window_to_front();
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
        ui::common::draw_shadow(draw_list, start, end, common::settings_background, ui::common::scaled(5));
        draw_list.AddRectFilled(start, end, common::with_alpha(common::panel_body), ui::common::scaled(5));
        draw_list.AddRectFilled(start, {end.x, start.y + header_height}, common::with_alpha(common::panel_header), ui::common::scaled(5), ImDrawFlags_RoundTop);
        draw_list.PopClipRect();
        if (drawable)
        {
            ui::common::content_scope visibility = ui::common::content_scope(visible);
            ImGui::PushFont(ui::get_context().get_font(font_weight::bold), ui::common::scaled(ui::common::title_size));
            const ImVec2 title_size = ImGui::CalcTextSize("Configs");
            draw_list.AddText({start.x + (width - title_size.x) / 2, start.y + (header_height - title_size.y) / 2}, common::with_alpha(common::text), "Configs");
            ImGui::PopFont();
            const float row_y       = header_height + padding;
            const float row_height  = ui::common::scaled(ui::common::body_size + 10);
            const float save_width  = std::min(ui::common::scaled(80), width / 3);
            const float input_width = std::max(1.0f, width - padding * 2 - save_width - ui::common::scaled(10));
            ImGui::SetCursorPos({padding, row_y});
            widgets::text_input("config_name", config_name, "Config name", input_width);
            ImGui::SetCursorPos({width - padding - save_width, row_y});
            const bool has_name = config_name.find_first_not_of(" \t\r\n") != std::string::npos;
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (has_name ? 1.0f : 0.45f));
            ImGui::BeginDisabled(!has_name);
            if (ImGui::InvisibleButton("save", {save_width, row_height}) && ui::config::save(config_name))
            {
                const std::u8string saved_name = ui::config::selected_file().stem().u8string();
                ui::hud::notify_config_saved(std::string(saved_name.begin(), saved_name.end()));
            }
            const ImVec2 save_start = ImGui::GetItemRectMin();
            const ImVec2 save_end   = ImGui::GetItemRectMax();
            draw_list.AddRectFilled(save_start, save_end, ui::common::animate_color(ImGui::GetID("save_style"), "background", ImGui::IsItemHovered() ? common::accent_hover : common::accent, common::accent), ui::common::scaled(3));
            const ImVec2 save_text = ImGui::CalcTextSize("Save");
            draw_list.AddText({save_start.x + (save_width - save_text.x) / 2, save_start.y + (row_height - save_text.y) / 2}, common::with_alpha(common::text), "Save");
            ImGui::EndDisabled();
            ImGui::PopStyleVar();
            const float hint_y = row_y + row_height + ui::common::scaled(12);
            ImGui::SetCursorPos({padding, hint_y});
            ImGui::PushFont(ui::get_context().get_font(font_weight::light), ui::common::scaled(ui::common::body_size));
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(common::text_dimmed), "Click a config to load it");
            ImGui::PopFont();
            const float list_y        = hint_y + ui::common::scaled(ui::common::body_size + 10);
            const float footer_height = ui::common::scaled(52);
            ImGui::SetCursorPos({padding, list_y});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::common::scaled(6, 6));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, common::input_background);
            if (ImGui::BeginChild("config_list", {std::max(1.0f, width - padding * 2), std::max(1.0f, height - list_y - footer_height)}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | input_flags))
            {
                const std::vector<ui::config::config_entry>& entries = ui::config::entries();
                ImGuiListClipper                             clipper = {};
                clipper.Begin(static_cast<int>(entries.size()), ui::common::scaled(37));
                while (clipper.Step())
                {
                    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                    {
                        render_entry(entries[static_cast<std::size_t>(index)]);
                    }
                }
                if (ui::config::entries().empty())
                {
                    ImGui::SetCursorPos(ui::common::scaled(10, 10));
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(common::text_dimmed), "No configs yet");
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            const std::string& error = ui::config::last_error();
            if (!error.empty())
            {
                ImGui::SetCursorPos({padding, height - footer_height + ui::common::scaled(10)});
                ImGui::PushStyleColor(ImGuiCol_Text, common::error);
                ImGui::PushTextWrapPos(width - padding);
                ImGui::TextUnformatted(error.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(4);
    }
}
