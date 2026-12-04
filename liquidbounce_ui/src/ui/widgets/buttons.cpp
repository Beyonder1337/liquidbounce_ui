#include "buttons.h"

#include <algorithm>
#include <numbers>
#include <string>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/style.h"

namespace ui::widgets
{
    namespace
    {
        void draw_switch(ImGuiID id, ImVec2 position, bool is_enabled, bool is_mounting)
        {
            ImDrawList& draw_list       = *ImGui::GetWindowDrawList();
            const float target_position = is_enabled ? 1.0f : 0.0f;
            const ImU32 target_track    = is_enabled ? common::switch_active : common::switch_track;
            const ImU32 target_thumb    = is_enabled ? common::accent : common::text;
            if (is_mounting)
            {
                ui::common::reset_animation(id, "switch_position", target_position);
                ui::common::reset_color_animation(id, "switch_track", target_track);
                ui::common::reset_color_animation(id, "switch_thumb", target_thumb);
            }
            const float factor = ui::common::animate(id, "switch_position", target_position, ui::common::expansion_duration, target_position);
            const ImU32 track  = ui::common::animate_color(id, "switch_track", target_track, target_track, ui::common::expansion_duration);
            const ImU32 thumb  = ui::common::animate_color(id, "switch_thumb", target_thumb, target_thumb, ui::common::expansion_duration);
            draw_list.AddRectFilled({position.x, position.y + ui::common::scaled(2)}, {position.x + ui::common::scaled(22), position.y + ui::common::scaled(10)}, track, ui::common::scaled(4));
            draw_list.AddCircleFilled({position.x + ui::common::scaled(6 + 10 * factor), position.y + ui::common::scaled(6)}, ui::common::scaled(6), thumb);
        }
    }

    bool button(const char* id, std::string_view name, float width, bool is_mounting)
    {
        if (width < 0)
        {
            width = ImGui::GetContentRegionAvail().x;
        }
        const ImVec2  start      = ImGui::GetCursorScreenPos();
        const float   height     = ui::common::scaled(24);
        const bool    is_clicked = ImGui::InvisibleButton(id, {width, height});
        const ImGuiID button_id  = ImGui::GetID(id);
        if (is_mounting)
        {
            ui::common::reset_color_animation(button_id, "background", common::accent);
        }
        const ImU32 background = ui::common::animate_color(button_id, "background", ImGui::IsItemHovered() || ImGui::IsItemActive() ? common::accent_hover : common::accent, common::accent);
        ImGui::GetWindowDrawList()->AddRectFilled(start, {start.x + width, start.y + height}, background, ui::common::scaled(3));
        const std::string display_name = ui::common::ellipsize(name, std::max(0.0f, width - ui::common::scaled(12)));
        ui::common::draw_text({start.x + (width - ui::common::text_width(display_name)) * 0.5f, start.y + (height - ui::common::scaled(ui::common::body_size)) * 0.5f}, display_name, common::text, width);
        return is_clicked;
    }

    bool expand_arrow(const char* id, bool& is_expanded, float height)
    {
        const ImVec2 start      = ImGui::GetCursorScreenPos();
        const bool   is_clicked = ImGui::InvisibleButton(id, ui::common::scaled(20, height));
        const bool   is_changed = is_clicked || ImGui::IsItemClicked(ImGuiMouseButton_Right);
        if (is_changed)
        {
            is_expanded = !is_expanded;
        }
        const float angle  = ui::common::animate(ImGui::GetID(id), "arrow_rotation", is_expanded ? 0 : -std::numbers::pi_v<float> * 0.5f, ui::common::expansion_duration, -std::numbers::pi_v<float> * 0.5f);
        const float offset = ui::common::animate(ImGui::GetID(id), "arrow_offset", is_expanded ? 0.0f : -1.0f, ui::common::expansion_duration, -1.0f);
        ui::common::draw_icon(*ImGui::GetWindowDrawList(), ui::icon_id::icon_settings_expand, {start.x + ui::common::scaled(14), start.y + ui::common::scaled(height * 0.5f + offset)}, ui::common::scaled(14), common::with_alpha(common::text), angle);
        return is_changed;
    }

    bool toggle_switch(const char* id, std::string_view name, bool& is_enabled, float width, bool is_mounting)
    {
        if (width < 0)
        {
            width = ImGui::GetContentRegionAvail().x;
        }
        const ImVec2 start      = ImGui::GetCursorScreenPos();
        const bool   is_clicked = ImGui::InvisibleButton(id, {std::max(1.0f, width), ui::common::scaled(ui::common::setting_height)});
        if (is_clicked)
        {
            is_enabled = !is_enabled;
        }
        draw_switch(ImGui::GetID(id), {start.x + width - ui::common::scaled(22), start.y + ui::common::scaled((ui::common::setting_height - 12) * 0.5f)}, is_enabled, is_mounting);
        const float       name_width   = std::max(0.0f, width - ui::common::scaled(29));
        const std::string display_name = ui::common::ellipsize(name, name_width);
        ui::common::draw_text({start.x, start.y + ui::common::scaled(1)}, display_name, common::text, name_width);
        return is_clicked;
    }
}
