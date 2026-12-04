#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <ImAnim/im_anim.h>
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
        struct item_state
        {
            ImGuiID     m_animation_id   = 0;
            std::size_t m_order          = 0;
            std::string m_name           = {};
            std::string m_tag            = {};
            float       m_width          = 0;
            float       m_name_width     = 0;
            float       m_tag_spacing    = 0;
            ImFont*     m_name_font      = nullptr;
            ImFont*     m_tag_font       = nullptr;
            float       m_scale          = 0;
            float       m_target_y       = 0;
            float       m_position_y     = 0;
            float       m_opacity        = 0;
            bool        m_is_visible     = false;
            bool        m_is_initialized = false;
            bool        m_is_positioned  = false;
        };

        constexpr float animation_duration = 0.2f;

        std::vector<item_state>                  g_items                    = {};
        std::unordered_map<ImGuiID, std::size_t> g_item_indices             = {};
        ImGuiID                                  g_animation_id             = 0;
        bool                                     g_is_initialized           = false;
        bool                                     g_is_alignment_initialized = false;
        bool                                     g_is_visible               = false;
        bool                                     g_is_appearing             = false;
        std::vector<std::size_t>                 g_visible                  = {};
        float                                    g_opacity                  = 0;

        void synchronize_items()
        {
            for (item_state& state : g_items)
            {
                state.m_is_visible = false;
            }
            g_visible.clear();
            const ui::context& context   = ui::get_context();
            const float        font_size = ui::common::scaled(ui::common::title_size);
            std::size_t        order     = 0;
            for (const ui::category& category : ui::g_categories)
            {
                ui::common::push_id(category.m_name);
                for (const ui::module& module : category.m_modules)
                {
                    ui::common::push_id(module.m_name);
                    const ImGuiID id = ImGui::GetID("item");
                    ImGui::PopID();
                    auto found = g_item_indices.find(id);
                    if (found == g_item_indices.end())
                    {
                        if (!module.m_is_enabled)
                        {
                            continue;
                        }
                        item_state state     = {};
                        state.m_animation_id = id;
                        g_items.push_back(std::move(state));
                        found = g_item_indices.emplace(id, g_items.size() - 1).first;
                    }
                    item_state& state     = g_items[found->second];
                    state.m_order         = order++;
                    ImFont*     name_font = context.get_font(font_weight::medium);
                    ImFont*     tag_font  = context.get_font(font_weight::light);
                    const float scale     = context.get_scale();
                    if (state.m_name != module.m_name || state.m_tag != module.m_tag || state.m_name_font != name_font || state.m_tag_font != tag_font || state.m_scale != scale)
                    {
                        state.m_name          = module.m_name;
                        state.m_tag           = module.m_tag;
                        state.m_name_font     = name_font;
                        state.m_tag_font      = tag_font;
                        state.m_scale         = scale;
                        state.m_name_width    = ui::common::text_width(state.m_name_font, font_size, state.m_name) / scale;
                        state.m_tag_spacing   = state.m_tag.empty() ? 0 : ui::common::text_width(state.m_tag_font, font_size, " ") / scale;
                        const float tag_width = ui::common::text_width(state.m_tag_font, font_size, state.m_tag) / scale;
                        state.m_width         = state.m_name_width + tag_width + state.m_tag_spacing + 20;
                    }
                    state.m_is_visible = module.m_is_enabled;
                    if (module.m_is_enabled)
                    {
                        g_visible.push_back(found->second);
                    }
                }
                ImGui::PopID();
            }
        }

        void layout_items(bool is_bottom)
        {
            std::ranges::sort(g_visible, [is_bottom](std::size_t left, std::size_t right)
            {
                if (g_items[left].m_width == g_items[right].m_width)
                {
                    return g_items[left].m_order < g_items[right].m_order;
                }
                return is_bottom ? g_items[left].m_width < g_items[right].m_width : g_items[left].m_width > g_items[right].m_width;
            });
            const float row_height      = ui::common::title_size + 10;
            bool        reset_positions = g_opacity <= 0;
            for (std::size_t index = 0; index < g_visible.size(); ++index)
            {
                item_state& state     = g_items[g_visible[index]];
                const float target_y  = static_cast<float>(index) * row_height;
                reset_positions      |= g_is_appearing && state.m_target_y != target_y;
                state.m_target_y      = target_y;
            }
            for (item_state& state : g_items)
            {
                if (!state.m_is_positioned || reset_positions)
                {
                    ui::common::reset_animation(state.m_animation_id, "sort_position", state.m_target_y);
                    state.m_is_positioned = true;
                }
                state.m_position_y = ui::common::animate(state.m_animation_id, "sort_position", state.m_target_y, animation_duration, state.m_target_y);
            }
        }

        float snap_pixel(float value)
        {
            const float tolerance = std::max(1.0f, std::abs(value)) * std::numeric_limits<float>::epsilon() * 4;
            return std::floor(value + 0.5f + tolerance);
        }

        void draw_background(ImDrawList& draw_list, ImVec2 start, ImVec2 end, ImU32 color, float alignment)
        {
            const float rounding     = ui::common::scaled(4);
            const float left_radius  = rounding * alignment < 0.5f ? 0.0f : rounding * alignment;
            const float right_radius = rounding * (1 - alignment) < 0.5f ? 0.0f : rounding * (1 - alignment);
            draw_list.PathArcToFast({start.x + left_radius, start.y + left_radius}, left_radius, 6, 9);
            draw_list.PathArcToFast({end.x - right_radius, start.y + right_radius}, right_radius, 9, 12);
            draw_list.PathArcToFast({end.x - right_radius, end.y - right_radius}, right_radius, 0, 3);
            draw_list.PathArcToFast({start.x + left_radius, end.y - left_radius}, left_radius, 3, 6);
            draw_list.PathFillConvex(color);
        }

        void draw_item_text(ImDrawList& draw_list, ImVec2 start, const item_state& state, float opacity, float alignment)
        {
            const ImVec2 text_start = {start.x + ui::common::scaled(8 + 4 * alignment), start.y + ui::common::scaled(5)};
            const float  name_x     = snap_pixel(text_start.x);
            const float  tag_x      = snap_pixel(text_start.x + ui::common::scaled(state.m_name_width + state.m_tag_spacing));
            const float  text_y     = snap_pixel(text_start.y);
            draw_list.AddText(state.m_name_font, ui::common::scaled(ui::common::title_size), {name_x, text_y}, common::with_alpha(common::text, opacity), state.m_name.c_str());
            draw_list.AddText(state.m_tag_font, ui::common::scaled(ui::common::title_size), {tag_x, text_y}, common::with_alpha(common::array_list_tag, opacity), state.m_tag.c_str());
        }

        void draw_item(ImDrawList& draw_list, ImVec2 origin, const item_state& state, float maximum_width, float hud_opacity, float alignment)
        {
            const float opacity = hud_opacity * state.m_opacity;
            if (opacity <= 0)
            {
                return;
            }
            const float  row_height  = ui::common::scaled(ui::common::title_size + 10);
            const float  width       = ui::common::scaled(state.m_width);
            const float  slide       = ui::common::scaled(50) * (1 - state.m_opacity) * (2 * alignment - 1);
            const float  x           = origin.x + ui::common::scaled(maximum_width - state.m_width) * alignment + slide;
            const ImVec2 start       = {x, origin.y + ui::common::scaled(state.m_position_y)};
            const ImVec2 pixel_start = {snap_pixel(start.x), snap_pixel(start.y)};
            const ImVec2 pixel_end   = {snap_pixel(start.x + width), snap_pixel(start.y + row_height)};
            draw_background(draw_list, pixel_start, pixel_end, common::with_alpha(common::array_list_background, opacity), alignment);
            draw_list.AddRectFilled(pixel_start, {snap_pixel(start.x + ui::common::scaled(4)), pixel_end.y}, common::with_alpha(common::accent, opacity * alignment), ui::common::scaled(4), ImDrawFlags_RoundLeft);
            draw_list.AddRectFilled({snap_pixel(start.x + width - ui::common::scaled(4)), pixel_start.y}, pixel_end, common::with_alpha(common::accent, opacity * (1 - alignment)), ui::common::scaled(4), ImDrawFlags_RoundRight);
            draw_item_text(draw_list, start, state, opacity, alignment);
        }
    }

    void init_array_list()
    {
        for (const item_state& state : g_items)
        {
            ui::common::reset_animation(state.m_animation_id, "visibility", 0);
            ui::common::reset_animation(state.m_animation_id, "sort_position", 0);
        }
        if (g_animation_id != 0)
        {
            ui::common::reset_animation(g_animation_id, "hud_visibility", 0);
            ui::common::reset_animation(g_animation_id, "alignment_width", 0);
            ui::common::reset_animation(g_animation_id, "alignment_height", 0);
            ui::common::reset_animation(g_animation_id, "side_alignment", 0);
        }
        g_items.clear();
        g_item_indices.clear();
        g_visible.clear();
        g_opacity                  = 0;
        g_is_initialized           = false;
        g_is_alignment_initialized = false;
        g_is_visible               = false;
        g_is_appearing             = false;
    }

    ImVec2 prepare_array_list(bool is_visible)
    {
        g_is_appearing = is_visible && (!g_is_visible || g_is_appearing);
        g_is_visible   = is_visible;
        if (!is_visible && g_opacity <= 0)
        {
            return {};
        }
        ImGui::PushID("arraylist");
        g_animation_id = ImGui::GetID("hud");
        synchronize_items();
        float maximum_width = 0;
        for (const std::size_t index : g_visible)
        {
            maximum_width = std::max(maximum_width, g_items[index].m_width);
        }
        const float target_height = static_cast<float>(g_visible.size()) * (ui::common::title_size + 10);
        if (!g_is_initialized)
        {
            ui::common::reset_animation(g_animation_id, "hud_visibility", 0);
            ui::common::reset_animation(g_animation_id, "alignment_width", maximum_width);
            ui::common::reset_animation(g_animation_id, "alignment_height", target_height);
            g_is_initialized = true;
        }
        g_opacity = ui::common::animate(g_animation_id, "hud_visibility", is_visible ? 1.0f : 0.0f, animation_duration);
        for (item_state& state : g_items)
        {
            if (!state.m_is_initialized)
            {
                ui::common::reset_animation(state.m_animation_id, "visibility", 0);
                state.m_is_initialized = true;
            }
            state.m_opacity = ui::common::animate(state.m_animation_id, "visibility", state.m_is_visible ? 1.0f : 0.0f, animation_duration);
        }
        maximum_width      = ui::common::animate(g_animation_id, "alignment_width", maximum_width, animation_duration, maximum_width);
        const float height = ui::common::animate(g_animation_id, "alignment_height", target_height, animation_duration, target_height);
        ImGui::PopID();
        return {maximum_width, height};
    }

    void render_array_list(ImVec2 origin, ImVec2 size, ImDrawList& draw_list)
    {
        const ImGuiViewport& viewport         = *ImGui::GetMainViewport();
        const bool           is_right         = origin.x + ui::common::scaled(size.x) / 2 >= viewport.Pos.x + viewport.Size.x / 2;
        const bool           is_bottom        = origin.y + ui::common::scaled(size.y) / 2 >= viewport.Pos.y + viewport.Size.y / 2;
        const float          alignment_target = is_right ? 1.0f : 0.0f;
        if (!g_is_alignment_initialized || g_opacity <= 0)
        {
            ui::common::reset_animation(g_animation_id, "side_alignment", alignment_target);
            g_is_alignment_initialized = true;
        }
        const float alignment = std::clamp(ui::common::animate(g_animation_id, "side_alignment", alignment_target, animation_duration, alignment_target), 0.0f, 1.0f);
        layout_items(is_bottom);
        g_is_appearing = false;
        if (g_opacity > 0)
        {
            origin.x += ui::common::scaled(30) * (1 - g_opacity) * (2 * alignment - 1);
            for (const item_state& state : g_items)
            {
                if (!state.m_is_visible)
                {
                    draw_item(draw_list, origin, state, size.x, g_opacity, alignment);
                }
            }
            for (const std::size_t index : g_visible)
            {
                draw_item(draw_list, origin, g_items[index], size.x, g_opacity, alignment);
            }
        }
        const std::size_t removed = std::erase_if(g_items, [](const item_state& state)
        {
            const bool remove = !state.m_is_visible && state.m_opacity <= 0;
            if (remove)
            {
                g_item_indices.erase(state.m_animation_id);
            }
            return remove;
        });
        if (removed != 0)
        {
            for (std::size_t index = 0; index < g_items.size(); ++index)
            {
                g_item_indices.at(g_items[index].m_animation_id) = index;
            }
        }
    }
}
