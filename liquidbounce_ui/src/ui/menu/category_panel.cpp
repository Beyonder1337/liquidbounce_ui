#include "category_panel.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <memory>
#include <numbers>
#include <string>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include "../common/animation.h"
#include "../common/callback.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/panel_clip.h"
#include "../common/style.h"
#include "../runtime.h"
#include "../settings/view.h"
#include "clickgui.h"
#include "menu.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::menu
{
    namespace
    {
        struct panel_scroll_result
        {
            float m_value       = 0;
            bool  m_is_external = false;
        };

        constexpr float scroll_animation_duration = 0.3f;

        bool render_module_row(ui::module& module, bool is_visible, ImDrawListSplitter& layers)
        {
            const ImVec2 start       = ImGui::GetCursorScreenPos();
            const float  width       = ImGui::GetContentRegionAvail().x;
            const float  height      = ui::common::scaled(ui::common::module_height);
            const bool   has_mounted = std::ranges::any_of(module.m_settings, [](const std::shared_ptr<ui::setting>& setting)
            {
                return setting->m_is_mounted;
            });
            if (!(module.m_is_expanded && is_visible) && !has_mounted && !ImGui::IsAnyItemActive() && !ImGui::IsRectVisible(start, {start.x + width, start.y + height}))
            {
                ImGui::Dummy({width, height});
                return false;
            }
            ui::common::push_id(module.m_name);
            const bool  show_expand_control = !module.m_settings.empty() && module.m_show_expand_control.value_or(std::ranges::any_of(module.m_settings, [](const std::shared_ptr<ui::setting>& setting)
            {
                return setting->m_name != ui::module_bind_setting_name && setting->m_name != ui::module_hidden_setting_name;
            }));
            const float arrow_width         = show_expand_control ? ui::common::scaled(40) : 0;
            const bool  is_toggled          = ImGui::InvisibleButton("name", {width - arrow_width, ui::common::scaled(ui::common::module_height)});
            if (ImGui::IsItemActivated())
            {
                ui::block_module_press(module, ImGuiKey_MouseLeft);
            }
            if (is_toggled)
            {
                ui::set_module_enabled(module, !module.m_is_enabled);
            }
            if (!module.m_settings.empty() && ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                module.m_is_expanded = !module.m_is_expanded;
            }
            bool is_hovered = ImGui::IsItemHovered();
            if (show_expand_control)
            {
                ImGui::SetCursorScreenPos({start.x + width - arrow_width, start.y});
                if (ImGui::InvisibleButton("arrow", {arrow_width, ui::common::scaled(ui::common::module_height)}))
                {
                    module.m_is_expanded = !module.m_is_expanded;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                {
                    module.m_is_expanded = !module.m_is_expanded;
                }
                is_hovered |= ImGui::IsItemHovered();
            }
            ImDrawList&   draw_list = *ImGui::GetWindowDrawList();
            const ImGuiID id        = ImGui::GetID("module");
            draw_list.AddRectFilled(start, {start.x + width, start.y + ui::common::scaled(ui::common::module_height)}, ui::common::animate_color(id, "hover_background", is_hovered ? common::module_hover : IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0)));
            const ImU32 target     = module.m_is_enabled ? common::accent : (is_hovered ? common::text : common::text_dimmed);
            const ImU32 text_color = ui::common::animate_color(id, "name_color", target, common::text_dimmed);
            draw_list.PushClipRect(start, {start.x + width - arrow_width, start.y + ui::common::scaled(ui::common::module_height)}, true);
            draw_list.AddText(ui::get_context().get_font(font_weight::medium), ui::common::scaled(ui::common::body_size), {start.x + ui::common::scaled(10), start.y + ui::common::scaled((ui::common::module_height - ui::common::body_size) * 0.5f)}, text_color, module.m_name.c_str());
            draw_list.PopClipRect();
            if (show_expand_control)
            {
                const float angle = ui::common::animate(id, "arrow_rotation", module.m_is_expanded ? 0 : -std::numbers::pi_v<float> * 0.5f, ui::common::expansion_duration, -std::numbers::pi_v<float> * 0.5f);
                const float alpha = ui::common::animate(id, "arrow_opacity", module.m_is_expanded ? 1 : 0.5f, ui::common::expansion_duration, 0.5f);
                ui::common::draw_icon(draw_list, ui::icon_id::icon_settings_expand, {start.x + width - arrow_width * 0.5f, start.y + ui::common::scaled(ui::common::module_height * 0.5f)}, ui::common::scaled(14), common::with_alpha(common::text, alpha), angle);
            }
            ui::common::finish_row(start, width, height);
            if (!(module.m_is_expanded && is_visible && !module.m_settings.empty()) && !has_mounted)
            {
                ImGui::PopID();
                return false;
            }
            const ImVec2 settings_start = ImGui::GetCursorScreenPos();
            layers.Split(&draw_list, 2);
            layers.SetCurrentChannel(&draw_list, 1);
            {
                ui::common::content_indent_scope indent = ui::common::content_indent_scope(ui::common::scaled(11));
                settings::render_settings(module.m_settings, module.m_is_expanded && is_visible, 0, module.m_is_enabled);
            }
            const float settings_height = ImGui::GetCursorScreenPos().y - settings_start.y;
            layers.SetCurrentChannel(&draw_list, 0);
            draw_list.AddRectFilled(settings_start, {settings_start.x + width, settings_start.y + settings_height}, common::with_alpha(common::settings_background));
            draw_list.AddRectFilled(settings_start, {settings_start.x + ui::common::scaled(4), settings_start.y + settings_height}, common::with_alpha(common::accent));
            layers.Merge(&draw_list);
            ImGui::PopID();
            return true;
        }

        ImVec2 clamp_position(ImVec2 position, float width, float height)
        {
            const ImGuiViewport& viewport = *ImGui::GetMainViewport();
            position.x                    = std::clamp(position.x, viewport.Pos.x, viewport.Pos.x + std::max(0.0f, viewport.Size.x - width));
            position.y                    = std::clamp(position.y, viewport.Pos.y, viewport.Pos.y + std::max(0.0f, viewport.Size.y - height));
            return position;
        }

        void draw_panel_toggle(ImVec2 center, ImGuiID id, bool is_expanded)
        {
            const float factor         = ui::common::animate(id, "toggle_rotation", is_expanded ? 1.0f : 0.0f, ui::common::expansion_duration);
            const float half           = ui::common::scaled(ui::common::expand_icon_size * 0.5f);
            const float half_thickness = ui::common::scaled(1);
            center                     = {std::round(center.x), std::round(center.y)};
            ImDrawList& draw_list      = *ImGui::GetWindowDrawList();
            const auto  bar            = [&](float initial_angle, float rotation)
            {
                const float  angle  = initial_angle + factor * rotation;
                const float  cosine = std::cos(angle);
                const float  sine   = std::sin(angle);
                const ImVec2 offset = {cosine * half, sine * half};
                const ImVec2 edge   = {-sine * half_thickness, cosine * half_thickness};
                draw_list.AddQuadFilled({center.x - offset.x - edge.x, center.y - offset.y - edge.y}, {center.x + offset.x - edge.x, center.y + offset.y - edge.y}, {center.x + offset.x + edge.x, center.y + offset.y + edge.y}, {center.x - offset.x + edge.x, center.y - offset.y + edge.y}, common::with_alpha(common::text));
            };
            bar(0, std::numbers::pi_v<float>);
            bar(std::numbers::pi_v<float> * 0.5f, std::numbers::pi_v<float> * 0.5f);
        }

        void update_panel_drag(category_panel_state& state, bool is_visible, float width, float height)
        {
            if (state.m_drag_button >= 0)
            {
                if (is_visible && !ImGui::GetIO().AppFocusLost && ImGui::IsMouseDown(state.m_drag_button) && ImGui::IsMousePosValid())
                {
                    if (ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0)
                    {
                        ImVec2 next = {ImGui::GetIO().MousePos.x - state.m_drag_offset.x, ImGui::GetIO().MousePos.y - state.m_drag_offset.y};
                        if (!ImGui::IsKeyDown(ImGuiKey_LeftShift))
                        {
                            const ImVec2 origin = ImGui::GetMainViewport()->Pos;
                            const float  step   = ui::common::scaled(ui::common::panel_grid_size);
                            next.x              = origin.x + std::floor((next.x - origin.x) / step + 0.5f) * step;
                            next.y              = origin.y + std::floor((next.y - origin.y) / step + 0.5f) * step;
                        }
                        state.m_position = clamp_position(next, width, height);
                    }
                }
                else
                {
                    state.m_drag_button = -1;
                    state.m_show_grid   = false;
                }
            }
        }

        void render_panel_header(const ui::category& category, category_panel_state& state, unsigned int& z_order, ImVec2 start, float width, float header_height, bool is_visible)
        {
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            ImGui::SetCursorScreenPos(start);
            ImGui::InvisibleButton("header", {width - ui::common::scaled(35), header_height}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                state.m_is_expanded = !state.m_is_expanded;
            }
            if (ImGui::IsItemHovered())
            {
                for (int button : {ImGuiMouseButton_Left, ImGuiMouseButton_Middle})
                {
                    if (ImGui::IsMouseClicked(button))
                    {
                        state.m_drag_button = button;
                        state.m_show_grid   = true;
                        state.m_drag_offset = {ImGui::GetIO().MousePos.x - start.x, ImGui::GetIO().MousePos.y - start.y};
                        state.m_z_order     = ++z_order;
                        ImGui::SetWindowFocus();
                    }
                }
            }
            ui::common::draw_icon(draw_list, category.m_icon, {start.x + ui::common::scaled(25), start.y + ui::common::scaled(20)}, ui::common::scaled(20), common::with_alpha(common::text));
            draw_list.AddText(ui::get_context().get_font(font_weight::bold), ui::common::scaled(ui::common::title_size), {start.x + ui::common::scaled(47), start.y + ui::common::scaled((ui::common::header_height - 2 - ui::common::title_size) * 0.5f)}, common::with_alpha(common::text), category.m_name.c_str());
            ImGui::SetCursorScreenPos({start.x + width - ui::common::scaled(35), start.y});
            if (ImGui::InvisibleButton("toggle", {ui::common::scaled(35), header_height}))
            {
                state.m_is_expanded = !state.m_is_expanded;
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                state.m_is_expanded = !state.m_is_expanded;
            }
            if (ImGui::IsItemHovered())
            {
                for (int button : {ImGuiMouseButton_Left, ImGuiMouseButton_Middle})
                {
                    if (ImGui::IsMouseClicked(button))
                    {
                        state.m_drag_button = button;
                        state.m_show_grid   = false;
                        state.m_drag_offset = {ImGui::GetIO().MousePos.x - start.x, ImGui::GetIO().MousePos.y - start.y};
                    }
                }
            }
            draw_panel_toggle({start.x + width - ui::common::scaled(21), start.y + ui::common::scaled(20)}, ImGui::GetID("toggle"), is_visible && state.m_is_expanded);
        }

        panel_scroll_result update_panel_scroll(category_panel_state& state, ImGuiID panel_id, bool is_visible, float viewport_height)
        {
            const bool is_restoring_body = is_visible && state.m_is_expanded && (!state.m_is_body_visible || state.m_is_scroll_restore_pending);
            if (is_restoring_body)
            {
                state.m_scroll_restore_until = ImGui::GetTime() + 0.5;
                state.m_scroll_target        = state.m_scroll;
                state.m_is_scroll_animating  = false;
                ui::common::reset_animation(panel_id, "module_scroll", state.m_scroll);
                state.m_is_scroll_restore_pending = false;
            }
            const bool   is_body_hovered              = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
            const bool   is_popup_open                = ImGui::IsPopupOpen(static_cast<ImGuiID>(0), ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
            ImGuiWindow* modules_window               = ImGui::FindWindowByID(state.m_scroll_window_id);
            const bool   is_external_scroll_requested = is_visible && state.m_is_expanded && !is_restoring_body && modules_window && modules_window->ScrollTarget.y != std::numeric_limits<float>::max();
            const float  maximum_scroll               = std::max(ImGui::GetTime() < state.m_scroll_restore_until ? state.m_scroll : 0.0f, state.m_content_height - viewport_height);
            float        scroll                       = state.m_is_scroll_animating ? ui::common::animate(panel_id, "module_scroll", state.m_scroll_target, scroll_animation_duration, state.m_scroll) : state.m_scroll;
            if (is_external_scroll_requested)
            {
                scroll                      = modules_window->Scroll.y;
                state.m_scroll_target       = scroll;
                state.m_is_scroll_animating = false;
                ui::common::reset_animation(panel_id, "module_scroll", scroll);
            }
            const ImGuiIO& io = ImGui::GetIO();
            if (is_visible && state.m_is_expanded && is_body_hovered && !is_popup_open && !is_external_scroll_requested && !io.KeyCtrl && !io.MouseWheelRequestAxisSwap && io.MouseWheelH == 0 && io.MouseWheel != 0 && maximum_scroll > 0)
            {
                const float scroll_step = std::floor(std::min(5 * ImGui::GetFontSize(), viewport_height * 0.67f));
                if (scroll_step > 0)
                {
                    if (!state.m_is_scroll_animating)
                    {
                        scroll                = modules_window ? modules_window->Scroll.y : state.m_scroll;
                        state.m_scroll_target = scroll;
                        ui::common::reset_animation(panel_id, "module_scroll", scroll);
                    }
                    state.m_scroll_target       = std::clamp(state.m_scroll_target - io.MouseWheel * scroll_step, 0.0f, maximum_scroll);
                    state.m_is_scroll_animating = true;
                    scroll                      = ui::common::animate(panel_id, "module_scroll", state.m_scroll_target, scroll_animation_duration, state.m_scroll);
                }
            }
            if (is_body_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                scroll                      = modules_window ? modules_window->Scroll.y : scroll;
                state.m_scroll_target       = scroll;
                state.m_is_scroll_animating = false;
                ui::common::reset_animation(panel_id, "module_scroll", scroll);
            }
            return {scroll, is_external_scroll_requested};
        }
    }

    void render_category_panel(ui::category& category, category_panel_state& state, unsigned int& z_order, bool is_mounting, bool is_visible)
    {
        common::callback_scope callbacks           = {};
        const std::string      category_name       = category.m_name;
        const bool             is_catalog_category = std::ranges::any_of(ui::g_categories, [&category](const ui::category& entry)
        {
            return &entry == &category;
        });
        ui::common::push_id(category.m_name);
        const ImGuiID panel_id = ImGui::GetID("panel");
        if (is_mounting)
        {
            ui::common::reset_animation(panel_id, "height", 0);
            ui::common::reset_animation(panel_id, "visibility", 0);
            state.m_is_body_visible           = false;
            state.m_is_scroll_restore_pending = true;
            state.m_is_scroll_animating       = false;
            state.m_scroll_restore_until      = 0;
        }
        if (!is_visible)
        {
            state.m_is_scroll_restore_pending = true;
            state.m_is_scroll_animating       = false;
            state.m_scroll_target             = state.m_scroll;
            state.m_scroll_restore_until      = 0;
        }
        const float factor  = ui::common::animate(panel_id, "height", is_visible && state.m_is_expanded ? 1.0f : 0.0f, ui::common::expansion_duration);
        const float opacity = ui::common::animate(panel_id, "visibility", is_visible ? 1.0f : 0.0f);
        ImGui::PopID();
        const float minimum_content_height = ui::common::scaled(ui::common::module_height) * static_cast<float>(category.m_modules.size());
        state.m_content_height             = category.m_modules.empty() ? 0 : std::max(state.m_content_height, minimum_content_height);
        const float width                  = ui::common::scaled(ui::common::panel_width);
        const float header_height          = ui::common::scaled(ui::common::header_height);
        const float viewport_height        = std::ceil(std::min(state.m_content_height, ui::common::scaled(ui::common::max_panel_height)));
        const float body_height            = std::ceil(viewport_height * factor);
        const float height                 = header_height + body_height;
        update_panel_drag(state, is_visible, width, height);
        const ImVec2 position = clamp_position(state.m_position, width, height);
        ImGui::SetNextWindowPos(position);
        ImGui::SetNextWindowSize({width, height});
        ImGui::SetNextWindowBgAlpha(0);
        const std::string          name         = ui::common::window_name("##category_", category.m_name);
        constexpr ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;
        const ImGuiWindowFlags     input_flags  = g_is_visible && ui::common::is_content_visible() ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs;
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * opacity);
        const bool is_panel_visible = ImGui::Begin(name.c_str(), nullptr, window_flags | input_flags);
        if (is_mounting)
        {
            ui::common::reset_animation(ImGui::GetID("toggle"), "toggle_rotation", 0);
        }
        if (is_panel_visible)
        {
            ImDrawList&          draw_list = *ImGui::GetWindowDrawList();
            const ImVec2         start     = position;
            const float          rounding  = ui::common::scaled(5);
            const ImGuiViewport& viewport  = *ImGui::GetMainViewport();
            draw_list.PushClipRect(viewport.Pos, {viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y});
            ui::common::draw_shadow(draw_list, start, {start.x + width, start.y + height}, common::settings_background, rounding);
            draw_list.PopClipRect();
            if (body_height > ui::common::scaled(0.5f))
            {
                draw_list.AddRectFilled({start.x, start.y + header_height}, {start.x + width, start.y + height}, common::with_alpha(common::panel_body), rounding, ImDrawFlags_RoundBottom);
            }
            draw_list.AddRectFilled(start, {start.x + width, start.y + header_height}, common::with_alpha(common::panel_header), rounding, body_height > ui::common::scaled(0.5f) ? ImDrawFlags_RoundTop : ImDrawFlags_RoundAll);
            draw_list.AddRectFilled({start.x, start.y + header_height - ui::common::scaled(2)}, {start.x + width, start.y + header_height}, common::with_alpha(common::accent));
            render_panel_header(category, state, z_order, start, width, header_height, is_visible);
            if (!state.m_is_expanded)
            {
                state.m_is_scroll_restore_pending = true;
                state.m_is_scroll_animating       = false;
                state.m_scroll_target             = state.m_scroll;
                state.m_scroll_restore_until      = 0;
            }
            if (body_height > ui::common::scaled(0.5f))
            {
                ui::common::panel_clip_scope clip = {
                    {        start.x, start.y + header_height},
                    {start.x + width,        start.y + height},
                    rounding
                };
                ImGui::SetCursorScreenPos({start.x, start.y + header_height});
                ImGui::SetNextWindowScroll({0, 0});
                bool is_body_visible = false;
                if (ImGui::BeginChild("body", {width, body_height}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | input_flags))
                {
                    const panel_scroll_result scroll_result                = update_panel_scroll(state, panel_id, is_visible, viewport_height);
                    const float               scroll                       = scroll_result.m_value;
                    const bool                is_external_scroll_requested = scroll_result.m_is_external;
                    const bool                preserve_scroll              = !is_visible || !state.m_is_expanded || ImGui::GetTime() < state.m_scroll_restore_until;
                    const float               content_height               = preserve_scroll ? std::max(state.m_content_height, viewport_height + state.m_scroll) : state.m_content_height;
                    ImGui::SetNextWindowContentSize({0, content_height});
                    if (state.m_is_scroll_animating)
                    {
                        ImGui::SetNextWindowScroll({0, scroll});
                    }
                    else if (preserve_scroll && !is_external_scroll_requested)
                    {
                        ImGui::SetNextWindowScroll({0, state.m_scroll});
                    }
                    const ImGuiWindowFlags scrollbar_flags    = state.m_content_height > viewport_height ? ImGuiWindowFlags_AlwaysVerticalScrollbar : ImGuiWindowFlags_NoScrollbar;
                    const bool             is_modules_visible = ImGui::BeginChild("modules", {width, viewport_height}, ImGuiChildFlags_None, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav | scrollbar_flags | input_flags);
                    state.m_scroll_window_id                  = ImGui::GetCurrentWindow()->ID;
                    if (is_modules_visible)
                    {
                        ui::common::content_scope visibility       = ui::common::content_scope(state.m_is_expanded);
                        const ImVec2              content_start    = ImGui::GetCursorScreenPos();
                        ui::category*             current_category = &category;
                        ImDrawListSplitter        layers           = {};
                        for (std::size_t index = 0; index < current_category->m_modules.size(); ++index)
                        {
                            if (render_module_row(current_category->m_modules[index], is_visible, layers) && is_catalog_category)
                            {
                                const auto current = std::ranges::find(ui::g_categories, category_name, &ui::category::m_name);
                                if (current == ui::g_categories.end())
                                {
                                    break;
                                }
                                current_category = &*current;
                            }
                        }
                        state.m_content_height     = std::ceil(ImGui::GetCursorScreenPos().y - content_start.y);
                        const float current_scroll = ImGui::GetScrollY();
                        if (is_visible && state.m_is_expanded)
                        {
                            state.m_scroll = current_scroll;
                            if (!state.m_is_scroll_animating || std::abs(current_scroll - scroll) > 1.0f || scroll == state.m_scroll_target)
                            {
                                state.m_scroll_target       = current_scroll;
                                state.m_is_scroll_animating = false;
                                ui::common::reset_animation(panel_id, "module_scroll", current_scroll);
                            }
                        }
                        is_body_visible = true;
                    }
                    ui::common::track_draw_list();
                    ImGui::EndChild();
                }
                ui::common::track_draw_list();
                ImGui::EndChild();
                state.m_is_body_visible = is_body_visible;
            }
            else
            {
                state.m_is_body_visible = false;
            }
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle)))
            {
                state.m_z_order = ++z_order;
                ImGui::SetWindowFocus();
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
}
