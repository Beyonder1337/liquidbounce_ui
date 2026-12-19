#include "editor.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../runtime.h"
#include "../widgets/text_input.h"
#include "component.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::hud
{
    namespace
    {
        bool        is_open             = false;
        bool        should_focus_search = false;
        std::string search_query        = {};
        ImVec2      drawer_minimum      = {};
        ImVec2      drawer_maximum      = {};

        float component_height(const ui::hud::component& component, float width)
        {
            return ui::common::scaled(24 + 14 + 5) + ui::get_context().get_font(font_weight::light)->CalcTextSizeA(ui::common::scaled(14), 100000, std::max(1.0f, width - ui::common::scaled(24)), component.m_description.c_str()).y;
        }

        bool render_component(const ui::hud::component& component)
        {
            ui::common::push_id(component.m_id);
            const float  width    = ImGui::GetContentRegionAvail().x;
            const ImVec2 start    = ImGui::GetCursorScreenPos();
            const float  extent   = component_height(component, width);
            const bool   disabled = component.m_is_enabled;
            ImGui::BeginDisabled(disabled);
            const bool  clicked   = ImGui::InvisibleButton("component", {std::max(1.0f, width), extent});
            const bool  hovered   = ImGui::IsItemHovered();
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            draw_list.AddRectFilled(start, {start.x + width, start.y + extent}, common::with_alpha(hovered ? common::chip_selected : common::module_hover), ui::common::scaled(5));
            draw_list.AddRect(start, {start.x + width, start.y + extent}, common::with_alpha(hovered ? common::accent : common::module_hover), ui::common::scaled(5), ui::common::scaled(2), ImDrawFlags_None);
            const ImVec2 text = {start.x + ui::common::scaled(12), start.y + ui::common::scaled(12)};
            draw_list.AddText(ui::get_context().get_font(font_weight::bold), ui::common::scaled(14), text, common::with_alpha(common::text), component.m_name.c_str());
            draw_list.AddText(ui::get_context().get_font(font_weight::light), ui::common::scaled(14), {text.x, text.y + ui::common::scaled(19)}, common::with_alpha(common::text_dimmed), component.m_description.c_str(), nullptr, std::max(1.0f, width - ui::common::scaled(24)));
            ImGui::EndDisabled();
            ImGui::PopID();
            return clicked;
        }

        bool contains(ImVec2 minimum, ImVec2 maximum, ImVec2 point)
        {
            return point.x >= minimum.x && point.x < maximum.x && point.y >= minimum.y && point.y < maximum.y;
        }

        std::string lowercase(std::string_view text)
        {
            std::string result = std::string(text);
            std::ranges::transform(result, result.begin(), [](unsigned char value)
            {
                return static_cast<char>(std::tolower(value));
            });
            return result;
        }

        void close_component_drawer()
        {
            is_open             = false;
            should_focus_search = false;
            search_query.clear();
        }

        void render_component_drawer(bool is_active, float opacity)
        {
            const ImGuiViewport& viewport      = *ImGui::GetMainViewport();
            const float          button_width  = ImGui::CalcTextSize("Add Component").x + ui::common::scaled(30);
            const float          button_height = ui::common::scaled(ui::common::body_size + 16);
            const ImVec2         button_start  = {viewport.Pos.x + (viewport.Size.x - button_width) / 2, viewport.Pos.y + ui::common::scaled(70 - transition_distance * (1 - opacity))};
            const ImVec2         button_end    = {button_start.x + button_width, button_start.y + button_height};
            if (is_active && is_open && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !contains(button_start, button_end, ImGui::GetIO().MousePos) && !contains(drawer_minimum, drawer_maximum, ImGui::GetIO().MousePos))
            {
                close_component_drawer();
            }
            constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
            ImGui::SetNextWindowPos(button_start);
            ImGui::SetNextWindowSize({button_width, button_height});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
            ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
            {
                ui::common::content_scope visibility = ui::common::content_scope(is_active);
                ImGui::Begin("##hud_add_component", nullptr, flags | (is_active ? 0 : ImGuiWindowFlags_NoInputs));
                ui::common::bring_window_to_front();
                if (ImGui::InvisibleButton("toggle", {button_width, button_height}))
                {
                    is_open = !is_open;
                    search_query.clear();
                    should_focus_search = is_open;
                }
                ImDrawList& button_list = *ImGui::GetWindowDrawList();
                button_list.AddRectFilled(button_start, button_end, common::with_alpha(ImGui::IsItemHovered() ? common::accent_hover : common::accent), ui::common::scaled(5));
                button_list.AddText({button_start.x + ui::common::scaled(15), button_start.y + ui::common::scaled(8)}, common::with_alpha(common::text), "Add Component");
                ImGui::End();
            }
            constexpr ImGuiID animation = ui::common::animation_channel_id("hud_editor_drawer");
            const float       progress  = ui::common::animate(animation, "fly", is_open ? 1.0f : 0.0f, 0.2f);
            if (progress <= 0)
            {
                ImGui::PopStyleVar(4);
                return;
            }
            std::vector<const ui::hud::component*> filtered = {};
            const std::string                      query    = lowercase(search_query);
            for (const ui::hud::component* component : ui::get_component_catalog())
            {
                if (lowercase(component->m_name).find(query) != std::string::npos)
                {
                    filtered.push_back(component);
                }
            }
            const float width          = std::min(ui::common::scaled(600), std::max(1.0f, viewport.Size.x - ui::common::scaled(20)));
            const float search_height  = ui::common::scaled(ui::common::body_size + 32);
            float       content_height = ui::common::scaled(filtered.empty() ? 44 : 30);
            for (const ui::hud::component* component : filtered)
            {
                content_height += component_height(*component, width - ui::common::scaled(30)) + ui::common::scaled(10);
            }
            if (!filtered.empty())
            {
                content_height -= ui::common::scaled(10);
            }
            const float top           = button_end.y + ui::common::scaled(20);
            const float list_height   = std::max(1.0f, std::min({content_height, ui::common::scaled(400), viewport.Pos.y + viewport.Size.y - ui::common::scaled(10) - top - search_height}));
            const float drawer_height = std::max(1.0f, (search_height + list_height) * progress);
            drawer_minimum            = {viewport.Pos.x + (viewport.Size.x - width) / 2, top};
            drawer_maximum            = {drawer_minimum.x + width, top + drawer_height};
            ImGui::SetNextWindowPos(drawer_minimum);
            ImGui::SetNextWindowSize({width, drawer_height});
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * progress);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
            ImGui::Begin("##hud_component_drawer", nullptr, flags | (is_active && is_open ? 0 : ImGuiWindowFlags_NoInputs));
            ui::common::bring_window_to_front();
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
            ui::common::draw_shadow(draw_list, drawer_minimum, drawer_maximum, common::settings_background, ui::common::scaled(5));
            draw_list.AddRectFilled(drawer_minimum, drawer_maximum, common::with_alpha(common::panel_body), ui::common::scaled(5));
            const float center = viewport.Pos.x + viewport.Size.x / 2;
            draw_list.AddTriangleFilled({center - ui::common::scaled(8), top}, {center + ui::common::scaled(8), top}, {center, top - ui::common::scaled(8)}, common::with_alpha(common::panel_body));
            draw_list.PopClipRect();
            {
                ui::common::content_scope visibility = ui::common::content_scope(is_active && is_open);
                ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 0.5f);
                ImGui::SetCursorPos(ui::common::scaled(25, 15));
                if (should_focus_search)
                {
                    ImGui::SetKeyboardFocusHere();
                    should_focus_search = false;
                }
                widgets::text_input("hud_component_search", search_query, "Search", std::max(1.0f, width - ui::common::scaled(50)), true);
                draw_list.AddRectFilled({drawer_minimum.x, top + search_height - ui::common::scaled(2)}, {drawer_maximum.x, top + search_height}, common::with_alpha(common::accent));
                ImGui::SetCursorPos({0, search_height});
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::common::scaled(15, 15));
                if (ImGui::BeginChild("components", {width, list_height}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav))
                {
                    bool first = true;
                    for (const ui::hud::component* component : filtered)
                    {
                        if (!first)
                        {
                            ui::common::space(10);
                        }
                        first = false;
                        if (render_component(*component) && ui::add_component(component->m_id))
                        {
                            close_component_drawer();
                        }
                    }
                    if (filtered.empty())
                    {
                        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(14));
                        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(common::text_dimmed), "No components found");
                        ImGui::PopFont();
                    }
                }
                ImGui::EndChild();
                ImGui::PopStyleVar(2);
            }
            ImGui::End();
            ImGui::PopStyleVar(6);
        }
    }

    void render_component_toolbar(hud::component& component, ImVec2 minimum, ImVec2 maximum, bool is_dragging, bool is_active, float opacity)
    {
        const ImGuiViewport& viewport        = *ImGui::GetMainViewport();
        const float          margin          = ui::common::scaled(10);
        const float          width           = std::min(ui::common::scaled(220), std::max(1.0f, viewport.Size.x - 2 * margin));
        const float          height          = std::min(ui::common::scaled(ui::common::setting_height + 24), std::max(1.0f, viewport.Size.y - 2 * margin));
        const float          center          = (minimum.x + maximum.x) / 2;
        const bool           below           = (minimum.y + maximum.y) / 2 < viewport.Pos.y + viewport.Size.y / 2;
        const float          gap             = ui::common::scaled(15 + (is_dragging ? 19 : 0));
        const std::string    name            = ui::common::window_name("##hud_settings_", component.m_id);
        const ImGuiID        animation       = ui::common::string_id(name);
        constexpr ImGuiID    position_id     = ui::common::animation_channel_id("overlay_relative_y");
        float                relative_target = below ? maximum.y - minimum.y + gap : -gap - height;
        float                previous_target = relative_target;
        const bool           continuing      = ui::common::previous_window_value(name.c_str(), position_id, previous_target);
        if (!is_active && continuing)
        {
            relative_target = previous_target;
        }
        if (!continuing || !is_active)
        {
            ui::common::reset_animation(animation, "overlay_position", relative_target);
        }
        const float  relative_y = ui::common::animate(animation, "overlay_position", relative_target, 0.2f);
        const float  offset     = ui::common::scaled((below ? -transition_distance : transition_distance) * (1 - opacity));
        const ImVec2 position   = {std::clamp(center - width / 2, viewport.Pos.x + margin, viewport.Pos.x + std::max(margin, viewport.Size.x - margin - width)), std::clamp(minimum.y + relative_y + offset, viewport.Pos.y + margin, viewport.Pos.y + std::max(margin, viewport.Size.y - margin - height))};
        ImGui::SetNextWindowPos(position);
        ImGui::SetNextWindowSize({width, height});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::common::scaled(10, 12));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
        constexpr ImGuiWindowFlags flags   = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
        const bool                 visible = ImGui::Begin(name.c_str(), nullptr, flags | (is_active ? 0 : ImGuiWindowFlags_NoInputs));
        ImGui::GetStateStorage()->SetFloat(position_id, relative_y);
        ui::common::bring_window_to_front();
        ImDrawList&  draw_list = *ImGui::GetWindowDrawList();
        const ImVec2 extent    = ImGui::GetWindowSize();
        const ImVec2 end       = {position.x + extent.x, position.y + extent.y};
        draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
        ui::common::draw_shadow(draw_list, position, end, common::settings_background, ui::common::scaled(5));
        draw_list.AddRectFilled(position, end, common::with_alpha(common::panel_body), ui::common::scaled(5));
        const float base_y = below ? position.y : end.y;
        const float tip_y  = base_y + ui::common::scaled(below ? -8 : 8);
        draw_list.AddTriangleFilled({center - ui::common::scaled(8), base_y}, {center + ui::common::scaled(8), base_y}, {center, tip_y}, common::with_alpha(common::panel_body));
        draw_list.PopClipRect();
        if (visible)
        {
            ui::common::content_scope visibility = ui::common::content_scope(is_active);
            const ImVec2              start      = ImGui::GetCursorScreenPos();
            const float               available  = ImGui::GetContentRegionAvail().x;
            if (ImGui::InvisibleButton("remove", ui::common::scaled(14, ui::common::setting_height)))
            {
                ui::set_component_enabled(component, false);
            }
            ui::common::draw_icon(draw_list, ui::icon_id::icon_cross, {start.x + ui::common::scaled(7), start.y + ui::common::scaled(ui::common::setting_height / 2)}, ui::common::scaled(14), common::with_alpha(common::text));
            constexpr float title_offset = 26;
            draw_list.PushClipRect({start.x + ui::common::scaled(title_offset), start.y}, {start.x + available, start.y + ui::common::scaled(ui::common::setting_height)}, true);
            draw_list.AddText(ui::get_context().get_font(font_weight::medium), ui::common::scaled(ui::common::body_size), {start.x + ui::common::scaled(title_offset), start.y + ui::common::scaled((ui::common::setting_height - ui::common::body_size) / 2)}, common::with_alpha(common::text), component.m_name.c_str());
            draw_list.PopClipRect();
        }
        ImGui::End();
        ImGui::PopStyleVar(4);
    }

    void render_component_overlay(const hud::component& component, ImVec2 size, ImVec2 position, float opacity)
    {
        const drag_state&    drag     = get_drag_state();
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        const float          scale    = get_context().get_scale();
        const ImVec2         start    = {viewport.Pos.x + ui::common::scaled(position.x), viewport.Pos.y + ui::common::scaled(position.y)};
        const ImVec2         extent   = ui::common::scaled(size.x, size.y);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
        ImDrawList& draw_list  = *ImGui::GetWindowDrawList();
        const bool  referenced = std::ranges::find(drag.m_magnetic_target_ids, component.m_id) != drag.m_magnetic_target_ids.end();
        draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
        draw_list.AddRectFilled(start, {start.x + extent.x, start.y + extent.y}, ui::common::animate_color(ImGui::GetID("editor_reference"), "background", referenced ? common::hud_editor_magnetic_reference : common::hud_editor_component_background, common::hud_editor_component_background, 0.1f));
        draw_list.AddRect(start, {start.x + extent.x, start.y + extent.y}, common::with_alpha(common::accent));
        if (drag.m_is_dragging && drag.m_component_id == component.m_id)
        {
            std::array<char, 96> text = {};
            std::snprintf(text.data(), text.size(), "%.0f \xC3\x97 %.0f", std::floor(start.x - viewport.Pos.x + 0.5f), std::floor(start.y - viewport.Pos.y + 0.5f));
            const float  y         = position.y + size.y / 2 >= viewport.Size.y / scale / 2 ? start.y - ui::common::scaled(19) : start.y + extent.y + ui::common::scaled(5);
            ImFont*      font      = get_context().get_font(font_weight::regular);
            const ImVec2 text_size = font->CalcTextSizeA(ui::common::scaled(12), 10000, 0, text.data());
            const ImVec2 label_end = {start.x + text_size.x, y + ui::common::scaled(14)};
            draw_list.AddRectFilled({start.x, y}, label_end, common::with_alpha(common::hud_editor_component_background));
            draw_list.AddRect({start.x, y}, label_end, common::with_alpha(common::accent));
            draw_list.AddText(font, ui::common::scaled(12), {start.x, y}, common::with_alpha(common::text_dimmed), text.data());
        }
        draw_list.PopClipRect();
        ImGui::PopStyleVar();
    }

    void unmount_editor()
    {
        cancel_drag();
        close_component_drawer();
    }

    void render_editor(bool is_active)
    {
        constexpr ImGuiID animation = ui::common::animation_channel_id("hud_editor");
        const float       opacity   = ui::common::animate(animation, "visibility", is_active ? 1.0f : 0.0f, 0.2f);
        if (opacity <= 0)
        {
            return;
        }
        const drag_state&    drag      = get_drag_state();
        const ImGuiViewport& viewport  = *ImGui::GetMainViewport();
        ImDrawList&          draw_list = *ImGui::GetBackgroundDrawList();
        const ImVec2         maximum   = {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y};
        if (is_active && drag.m_is_dragging)
        {
            const float step = ui::common::scaled(grid_size);
            for (float x = viewport.Pos.x; x < maximum.x; x += step)
            {
                draw_list.AddLineV(x, viewport.Pos.y, maximum.y, common::with_alpha(common::grid));
            }
            for (float y = viewport.Pos.y; y < maximum.y; y += step)
            {
                draw_list.AddLineH(viewport.Pos.x, maximum.x, y, common::with_alpha(common::grid));
            }
            for (int row = 0; row < 3; ++row)
            {
                for (int column = 0; column < 3; ++column)
                {
                    const ImVec2 minimum = {viewport.Pos.x + viewport.Size.x * static_cast<float>(column) / 3, viewport.Pos.y + viewport.Size.y * static_cast<float>(row) / 3};
                    const ImVec2 end     = {minimum.x + viewport.Size.x / 3, minimum.y + viewport.Size.y / 3};
                    const bool   active  = static_cast<int>(drag.m_horizontal_zone) == column && static_cast<int>(drag.m_vertical_zone) == row;
                    draw_list.AddRectFilled(minimum, end, common::with_alpha(active ? common::hud_editor_zone_active : common::hud_editor_zone_background));
                    draw_list.AddRect(minimum, end, common::with_alpha(active ? common::accent : common::hud_editor_zone_border));
                    constexpr ImGuiID anchor_animation = ui::common::animation_channel_id("hud_editor_anchor");
                    const ImGuiID     anchor_id        = anchor_animation + static_cast<ImGuiID>(row * 3 + column);
                    const float       activation       = ui::common::animate(anchor_id, "active", active ? 1.0f : 0.0f, 0.1f);
                    const float       radius           = ui::common::scaled(4 + 3 * activation);
                    const ImVec2      point            = {column == 0 ? viewport.Pos.x + radius : (column == 1 ? viewport.Pos.x + viewport.Size.x / 2 : maximum.x - radius), row == 0 ? viewport.Pos.y + radius : (row == 1 ? viewport.Pos.y + viewport.Size.y / 2 : maximum.y - radius)};
                    if (activation > 0)
                    {
                        ui::common::draw_shadow(draw_list, {point.x - radius, point.y - radius}, {point.x + radius, point.y + radius}, common::accent, radius, 10.0f, activation);
                        draw_list.AddCircle(point, radius + ui::common::scaled(6), common::with_alpha(common::accent, activation), 32, ui::common::scaled(2));
                    }
                    draw_list.AddCircleFilled(point, radius, common::with_alpha(active ? common::accent : common::text_dimmed, 0.55f + 0.45f * activation));
                }
            }
            if (drag.m_vertical_guide)
            {
                const float x = viewport.Pos.x + ui::common::scaled(*drag.m_vertical_guide);
                ui::common::draw_shadow(draw_list, {x, viewport.Pos.y}, {x + 1, maximum.y}, common::accent, 0, 6);
                draw_list.AddLineV(x, viewport.Pos.y, maximum.y, common::with_alpha(common::accent));
            }
            if (drag.m_horizontal_guide)
            {
                const float y = viewport.Pos.y + ui::common::scaled(*drag.m_horizontal_guide);
                ui::common::draw_shadow(draw_list, {viewport.Pos.x, y}, {maximum.x, y + 1}, common::accent, 0, 6);
                draw_list.AddLineH(viewport.Pos.x, maximum.x, y, common::with_alpha(common::accent));
            }
        }
        render_component_drawer(is_active, opacity);
    }
}
