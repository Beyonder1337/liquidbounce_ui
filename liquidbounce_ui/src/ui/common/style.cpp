#include "style.h"

#include <imgui/imgui.h>

#include "ui/context.h"

namespace ui::common
{
    void apply_style()
    {
        ImGuiStyle& style                           = ImGui::GetStyle();
        style.WindowPadding                         = {0, 0};
        style.WindowBorderSize                      = 0;
        style.ChildBorderSize                       = 0;
        style.ChildRounding                         = 0;
        style.WindowRounding                        = scaled(5);
        style.ItemSpacing                           = {0, 0};
        style.ScrollbarSize                         = scaled(2);
        style.ScrollbarRounding                     = scaled(2);
        style.ScrollbarPadding                      = 0;
        style.Colors[ImGuiCol_Text]                 = ImGui::ColorConvertU32ToFloat4(common::text);
        style.Colors[ImGuiCol_ChildBg]              = {0, 0, 0, 0};
        style.Colors[ImGuiCol_ScrollbarBg]          = {0, 0, 0, 0};
        style.Colors[ImGuiCol_ScrollbarGrab]        = ImGui::ColorConvertU32ToFloat4(common::scrollbar);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] = style.Colors[ImGuiCol_ScrollbarGrab];
        style.Colors[ImGuiCol_ScrollbarGrabActive]  = style.Colors[ImGuiCol_ScrollbarGrabHovered];
    }

    float scaled(float value)
    {
        return value * ui::get_context().get_scale();
    }
}
