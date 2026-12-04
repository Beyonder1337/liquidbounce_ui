#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../runtime.h"
#include "../widgets/binding.h"
#include "components.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::hud
{
    namespace
    {
        struct item_state
        {
            ImGuiID                        m_animation_id   = 0;
            std::size_t                    m_order          = 0;
            std::string                    m_name           = {};
            std::string                    m_bind_text      = {};
            ImGuiKey                       m_key            = ImGuiKey_None;
            std::vector<ui::bind_modifier> m_modifiers      = {};
            ImFont*                        m_name_font      = nullptr;
            ImFont*                        m_bind_font      = nullptr;
            float                          m_scale          = 0;
            float                          m_name_width     = 0;
            float                          m_bind_width     = 0;
            float                          m_name_reserve   = 0;
            float                          m_label_width    = -1;
            std::string                    m_display_name   = {};
            ImVec4                         m_name_color     = {};
            ImVec4                         m_bind_color     = {};
            float                          m_opacity        = 0;
            float                          m_row_extent     = 0;
            float                          m_position_y     = 0;
            bool                           m_is_enabled     = false;
            bool                           m_is_visible     = false;
            bool                           m_is_initialized = false;
        };

        constexpr float       animation_duration = 0.2f;
        constexpr float       minimum_card_width = 150;
        constexpr float       maximum_card_width = 200;
        constexpr float       hud_font_size      = 14;
        constexpr float       bind_font_size     = 11;
        constexpr float       card_header_height = 30;
        constexpr float       card_padding       = 10;
        constexpr float       body_padding       = 6;
        constexpr float       row_spacing        = 5;
        constexpr float       text_spacing       = 12;
        constexpr float       row_extent         = hud_font_size + row_spacing;
        constexpr ImU32       card_header_color  = IM_COL32(0, 0, 0, 173);
        constexpr ImU32       card_body_color    = IM_COL32(0, 0, 0, 128);
        constexpr ImU32       enabled_color      = IM_COL32(77, 172, 104, 255);
        constexpr ImU32       muted_color        = IM_COL32(255, 255, 255, 166);
        constexpr const char* empty_text         = "No key bindings";
        constexpr const char* ellipsis           = "\xE2\x80\xA6";

        std::vector<item_state>                  g_items          = {};
        std::unordered_map<ImGuiID, std::size_t> g_item_indices   = {};
        ImGuiID                                  g_animation_id   = 0;
        bool                                     g_is_initialized = false;
        ImVec2                                   g_size           = {};
        float                                    g_opacity        = 0;
        float                                    g_empty_y        = 0;
        float                                    g_empty_opacity  = 0;
        float                                    g_empty_extent   = 0;

        float text_width(ImFont* font, float size, std::string_view text)
        {
            return font->CalcTextSizeA(ui::common::scaled(size), std::numeric_limits<float>::max(), 0, text.data(), text.data() + text.size()).x;
        }

        std::size_t synchronize_items()
        {
            for (item_state& state : g_items)
            {
                state.m_is_visible = false;
            }
            std::size_t order = 0;
            std::size_t count = 0;
            for (const ui::category& category : ui::g_categories)
            {
                ui::common::push_id(category.m_name);
                for (const ui::module& module : category.m_modules)
                {
                    ui::common::push_id(module.m_name);
                    const ImGuiID id = ImGui::GetID("item");
                    ImGui::PopID();
                    auto                    found = g_item_indices.find(id);
                    const ui::bind_setting* bind  = ui::module_bind(module);
                    if (found != g_item_indices.end())
                    {
                        g_items[found->second].m_order = order;
                    }
                    ++order;
                    if (!bind || bind->m_bound_key == ImGuiKey_None)
                    {
                        continue;
                    }
                    if (found == g_item_indices.end())
                    {
                        item_state state     = {};
                        state.m_animation_id = id;
                        g_items.push_back(std::move(state));
                        found = g_item_indices.emplace(id, g_items.size() - 1).first;
                    }
                    item_state& state              = g_items[found->second];
                    const bool  is_binding_changed = state.m_key != bind->m_bound_key || state.m_modifiers != bind->m_modifiers;
                    if (is_binding_changed)
                    {
                        state.m_key       = bind->m_bound_key;
                        state.m_modifiers = bind->m_modifiers;
                        state.m_bind_text = "[" + widgets::bind_text(bind->m_bound_key, bind->m_modifiers) + "]";
                    }
                    if (is_binding_changed || state.m_name != module.m_name)
                    {
                        state.m_name  = module.m_name;
                        state.m_scale = 0;
                    }
                    state.m_order      = order - 1;
                    state.m_is_enabled = module.m_is_enabled;
                    state.m_is_visible = true;
                    ++count;
                }
                ImGui::PopID();
            }
            if (!std::ranges::is_sorted(g_items, {}, &item_state::m_order))
            {
                std::ranges::stable_sort(g_items, {}, &item_state::m_order);
                for (std::size_t index = 0; index < g_items.size(); ++index)
                {
                    g_item_indices[g_items[index].m_animation_id] = index;
                }
            }
            return count;
        }

        float measure_width()
        {
            const ui::context& context = ui::get_context();
            float              width   = minimum_card_width;
            for (item_state& state : g_items)
            {
                ImFont*     name_font = context.get_font(font_weight::medium);
                ImFont*     bind_font = context.get_font(font_weight::regular);
                const float scale     = context.get_scale();
                if (state.m_name_font != name_font || state.m_bind_font != bind_font || state.m_scale != scale)
                {
                    state.m_name_font    = name_font;
                    state.m_bind_font    = bind_font;
                    state.m_scale        = scale;
                    state.m_name_width   = text_width(state.m_name_font, hud_font_size, state.m_name) / scale;
                    state.m_bind_width   = text_width(state.m_bind_font, bind_font_size, state.m_bind_text) / scale;
                    state.m_name_reserve = std::max(24.0f, text_width(state.m_name_font, hud_font_size, ellipsis) / scale);
                    state.m_label_width  = -1;
                }
                width = std::max(width, state.m_name_width + state.m_bind_width + 2 * card_padding + text_spacing);
            }
            return std::min(width, maximum_card_width);
        }

        ImVec4 animate_color(ImGuiID id, const char* channel, ImU32 target)
        {
            const ImVec4 color = ImGui::ColorConvertU32ToFloat4(target);
            return ui::common::animate_color(id, channel, color, color, animation_duration);
        }

        ImU32 color_with_opacity(ImVec4 color, float opacity)
        {
            color.w *= opacity;
            return ImGui::GetColorU32(color);
        }

        float update_items()
        {
            float y = 0;
            for (item_state& state : g_items)
            {
                const ImU32 name_target = state.m_is_enabled ? enabled_color : common::text;
                const ImU32 bind_target = state.m_is_enabled ? common::accent : muted_color;
                if (!state.m_is_initialized)
                {
                    ui::common::reset_animation(state.m_animation_id, "visibility", 0);
                    ui::common::reset_animation(state.m_animation_id, "row_extent", 0);
                    ui::common::reset_color_animation(state.m_animation_id, "name_color", name_target);
                    ui::common::reset_color_animation(state.m_animation_id, "bind_color", bind_target);
                    state.m_is_initialized = true;
                }
                state.m_opacity     = ui::common::animate(state.m_animation_id, "visibility", state.m_is_visible ? 1.0f : 0.0f, animation_duration);
                state.m_row_extent  = ui::common::animate(state.m_animation_id, "row_extent", state.m_is_visible ? row_extent : 0, animation_duration);
                state.m_name_color  = animate_color(state.m_animation_id, "name_color", name_target);
                state.m_bind_color  = animate_color(state.m_animation_id, "bind_color", bind_target);
                state.m_position_y  = y;
                y                  += state.m_row_extent;
            }
            return y;
        }

        void draw_item(ImDrawList& draw_list, item_state& state, ImVec2 minimum, float right, float hud_opacity)
        {
            const float opacity = hud_opacity * state.m_opacity;
            const float height  = ui::common::scaled(std::min(hud_font_size, state.m_row_extent));
            if (opacity <= 0 || height <= 0 || right <= minimum.x)
            {
                return;
            }
            const ImVec2 clip_minimum = draw_list.GetClipRectMin();
            const ImVec2 clip_maximum = draw_list.GetClipRectMax();
            if (minimum.x >= clip_maximum.x || right <= clip_minimum.x || minimum.y >= clip_maximum.y || minimum.y + height <= clip_minimum.y)
            {
                return;
            }
            const float gap            = ui::common::scaled(text_spacing);
            const float name_reserve   = ui::common::scaled(state.m_name_reserve);
            const float bind_width     = ui::common::scaled(state.m_bind_width);
            const float reserved_width = std::min(bind_width, std::max(0.0f, right - minimum.x - gap - name_reserve));
            const float bind_left      = right - reserved_width;
            const float name_right     = std::max(minimum.x, bind_left - gap);
            const float label_width    = name_right - minimum.x;
            if (state.m_label_width != label_width)
            {
                state.m_display_name = ui::common::ellipsize(state.m_name_font, ui::common::scaled(hud_font_size), state.m_name, label_width);
                state.m_label_width  = label_width;
            }
            draw_list.PushClipRect(minimum, {name_right, minimum.y + height}, true);
            draw_list.AddText(state.m_name_font, ui::common::scaled(hud_font_size), minimum, color_with_opacity(state.m_name_color, opacity), state.m_display_name.c_str());
            draw_list.PopClipRect();
            draw_list.PushClipRect({bind_left, minimum.y}, {right, minimum.y + height}, true);
            draw_list.AddText(state.m_bind_font, ui::common::scaled(bind_font_size), {right - bind_width, minimum.y + ui::common::scaled((hud_font_size - bind_font_size) * 0.5f)}, color_with_opacity(state.m_bind_color, opacity), state.m_bind_text.c_str());
            draw_list.PopClipRect();
        }

        void draw_card(ImDrawList& draw_list, ImVec2 start, ImVec2 size, float opacity, float empty_y, float empty_opacity, float empty_extent)
        {
            if (opacity <= 0 || size.x <= 0 || size.y <= 0)
            {
                return;
            }
            const ui::context& context            = ui::get_context();
            const ImVec2       end                = {start.x + size.x, start.y + size.y};
            const float        header_bottom      = start.y + ui::common::scaled(card_header_height);
            const bool         is_content_visible = end.y > header_bottom;
            draw_list.PushClipRect(start, end, true);
            draw_list.AddRectFilled(start, {end.x, header_bottom}, common::with_alpha(card_header_color, opacity), ui::common::scaled(5), is_content_visible ? ImDrawFlags_RoundTop : ImDrawFlags_RoundAll);
            if (is_content_visible)
            {
                draw_list.AddRectFilled({start.x, header_bottom}, end, common::with_alpha(card_body_color, opacity), ui::common::scaled(5), ImDrawFlags_RoundBottom);
            }
            const ImVec2 title = {start.x + ui::common::scaled(card_padding), start.y + ui::common::scaled(8)};
            draw_list.AddText(context.get_font(font_weight::bold), ui::common::scaled(hud_font_size), title, common::with_alpha(common::text, opacity), "Binds");
            ui::common::draw_icon(draw_list, ui::icon_id::icon_keybinds, {end.x - ui::common::scaled(card_padding + 10), start.y + ui::common::scaled(card_header_height * 0.5f)}, ui::common::scaled(20), common::with_alpha(common::text, opacity));
            const ImVec2 content     = {start.x + ui::common::scaled(card_padding), header_bottom + ui::common::scaled(body_padding)};
            const ImVec2 content_end = {end.x - ui::common::scaled(card_padding), end.y - ui::common::scaled(body_padding)};
            draw_list.PushClipRect(content, {std::max(content.x, content_end.x), std::max(content.y, content_end.y)}, true);
            for (item_state& state : g_items)
            {
                draw_item(draw_list, state, {content.x, content.y + ui::common::scaled(state.m_position_y)}, content_end.x, opacity);
            }
            if (empty_opacity > 0 && empty_extent > 0)
            {
                const ImVec2 empty_start = {content.x, content.y + ui::common::scaled(empty_y)};
                if (empty_start.y < draw_list.GetClipRectMax().y)
                {
                    draw_list.PushClipRect(empty_start, {content_end.x, empty_start.y + ui::common::scaled(std::min(hud_font_size, empty_extent))}, true);
                    draw_list.AddText(context.get_font(font_weight::regular), ui::common::scaled(hud_font_size), empty_start, common::with_alpha(common::text, opacity * empty_opacity), empty_text);
                    draw_list.PopClipRect();
                }
            }
            draw_list.PopClipRect();
            draw_list.PopClipRect();
        }
    }

    void init_key_binds()
    {
        for (const item_state& state : g_items)
        {
            ui::common::reset_animation(state.m_animation_id, "visibility", 0);
            ui::common::reset_animation(state.m_animation_id, "row_extent", 0);
        }
        if (g_animation_id != 0)
        {
            ui::common::reset_animation(g_animation_id, "hud_visibility", 0);
            ui::common::reset_animation(g_animation_id, "empty_visibility", 0);
            ui::common::reset_animation(g_animation_id, "empty_extent", 0);
        }
        g_items.clear();
        g_item_indices.clear();
        g_is_initialized = false;
        g_opacity        = 0;
        g_size           = {};
    }

    ImVec2 prepare_key_binds(bool is_visible)
    {
        if (!is_visible && g_opacity <= 0)
        {
            return g_size;
        }
        ImGui::PushID("keybinds");
        g_animation_id                     = ImGui::GetID("hud");
        const std::size_t count            = synchronize_items();
        const float       target_width     = measure_width();
        const float       body_height      = count == 0 ? hud_font_size : row_extent * static_cast<float>(count) - row_spacing;
        const float       collapsed_height = card_header_height;
        const float       target_height    = is_visible ? card_header_height + 2 * body_padding + body_height : collapsed_height;
        if (!g_is_initialized)
        {
            ui::common::reset_animation(g_animation_id, "hud_visibility", 0);
            ui::common::reset_animation(g_animation_id, "empty_visibility", count == 0 ? 1.0f : 0.0f);
            ui::common::reset_animation(g_animation_id, "empty_extent", count == 0 ? row_extent : 0);
            ui::common::reset_animation(g_animation_id, "width", target_width);
            ui::common::reset_animation(g_animation_id, "height", collapsed_height);
            g_is_initialized = true;
        }
        const float opacity       = ui::common::animate(g_animation_id, "hud_visibility", is_visible ? 1.0f : 0.0f, animation_duration);
        const float empty_opacity = ui::common::animate(g_animation_id, "empty_visibility", count == 0 ? 1.0f : 0.0f, animation_duration);
        const float empty_extent  = ui::common::animate(g_animation_id, "empty_extent", count == 0 ? row_extent : 0, animation_duration);
        const float width         = ui::common::animate(g_animation_id, "width", target_width, animation_duration, target_width);
        const float height        = ui::common::animate(g_animation_id, "height", target_height, animation_duration, target_height);
        g_size                    = {width, height};
        g_opacity                 = opacity;
        g_empty_opacity           = empty_opacity;
        g_empty_extent            = empty_extent;
        g_empty_y                 = update_items();
        ImGui::PopID();
        return g_size;
    }

    void render_key_binds(ImVec2 origin, ImDrawList& draw_list)
    {
        draw_card(draw_list, origin, ui::common::scaled(g_size.x, g_size.y), g_opacity, g_empty_y, g_empty_opacity, g_empty_extent);
        const std::size_t removed = std::erase_if(g_items, [](const item_state& state)
        {
            const bool remove = !state.m_is_visible && state.m_opacity <= 0 && state.m_row_extent <= 0;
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
