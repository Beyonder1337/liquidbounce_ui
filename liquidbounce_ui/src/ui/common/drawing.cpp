#include "drawing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>

#include <imgui/imgui.h>

#include "style.h"
#include "ui/context.h"

namespace ui::common
{
    namespace
    {
        struct icon_region
        {
            ImVec2 m_uv_min = {};
            ImVec2 m_uv_max = {};
            ImVec2 m_size   = {};
        };

        const std::array icon_regions = std::to_array<icon_region>({
            {{0.003906f, 0.031250f}, {0.066406f, 0.531250f}, {32.0f, 32.0f}},
            {{0.070312f, 0.031250f}, {0.132812f, 0.531250f}, {32.0f, 32.0f}},
            {{0.136719f, 0.031250f}, {0.199219f, 0.531250f}, {32.0f, 32.0f}},
            {{0.203125f, 0.031250f}, {0.265625f, 0.531250f}, {32.0f, 32.0f}},
            {{0.269531f, 0.031250f}, {0.332031f, 0.531250f}, {32.0f, 32.0f}},
            {{0.335938f, 0.031250f}, {0.398438f, 0.531250f}, {32.0f, 32.0f}},
            {{0.402344f, 0.031250f}, {0.464844f, 0.531250f}, {32.0f, 32.0f}},
            {{0.468750f, 0.031250f}, {0.531250f, 0.531250f}, {32.0f, 32.0f}},
            {{0.535156f, 0.031250f}, {0.597656f, 0.531250f}, {32.0f, 32.0f}},
            {{0.601562f, 0.031250f}, {0.664062f, 0.531250f}, {32.0f, 32.0f}},
            {{0.667969f, 0.031250f}, {0.730469f, 0.531250f}, {32.0f, 32.0f}}
        });
    }

    float text_width(std::string_view text)
    {
        return ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
    }

    float text_width(ImFont* font, float font_size, std::string_view text)
    {
        if (text.empty())
        {
            return 0;
        }
        return std::ceil(font->CalcTextSizeA(font_size, std::numeric_limits<float>::max(), 0, text.data(), text.data() + text.size()).x);
    }

    std::string ellipsize(std::string_view text, float maximum_width)
    {
        return ellipsize(ImGui::GetFont(), scaled(body_size), text, maximum_width);
    }

    std::string ellipsize(ImFont* font, float font_size, std::string_view text, float maximum_width)
    {
        if (text.empty() || maximum_width <= 0.0f)
        {
            return {};
        }
        constexpr const char* ellipsis   = "\xE2\x80\xA6";
        const float           full_width = font->CalcTextSizeA(font_size, std::numeric_limits<float>::max(), 0, text.data(), text.data() + text.size()).x;
        if (full_width <= maximum_width)
        {
            return std::string(text);
        }
        const float ellipsis_width = font->CalcTextSizeA(font_size, std::numeric_limits<float>::max(), 0, ellipsis).x;
        if (maximum_width < ellipsis_width)
        {
            return {};
        }
        const char* remaining = text.data();
        font->CalcTextSizeA(font_size, maximum_width - ellipsis_width, 0, text.data(), text.data() + text.size(), &remaining);
        return std::string(text.data(), remaining) + ellipsis;
    }

    void draw_text(ImVec2 position, std::string_view text, ImU32 color, float maximum_width, bool is_bold)
    {
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        if (maximum_width > 0.0f)
        {
            draw_list.PushClipRect(position, {position.x + maximum_width, position.y + scaled(body_size + 4)}, true);
        }
        ImFont* font = is_bold ? ui::get_context().get_font(font_weight::bold) : ImGui::GetFont();
        draw_list.AddText(font, scaled(body_size), position, common::with_alpha(color), text.data(), text.data() + text.size());
        if (maximum_width > 0.0f)
        {
            draw_list.PopClipRect();
        }
    }

    void draw_shadow(ImDrawList& draw_list, ImVec2 minimum, ImVec2 maximum, ImU32 color, float rounding, float radius, float opacity)
    {
        if (!std::isfinite(radius) || radius <= 0 || !std::isfinite(opacity) || opacity <= 0)
        {
            return;
        }
        const float extent = std::min(scaled(radius), 64.0f);
        const int   layers = static_cast<int>(extent);
        for (int layer = 0; layer < layers; ++layer)
        {
            const float distance = extent - static_cast<float>(layer);
            const float factor   = 1 - distance / (extent + 1);
            draw_list.AddRect({minimum.x - distance, minimum.y - distance}, {maximum.x + distance, maximum.y + distance}, common::with_alpha(color, opacity * factor * factor * 0.15f), rounding + distance, 1.0f);
        }
    }

    void draw_icon(ImDrawList& draw_list, icon_id icon, ImVec2 center, float size, ImU32 tint, float angle)
    {
        const ImTextureID texture = ui::get_context().get_icon_atlas();
        const std::size_t index   = static_cast<std::size_t>(icon);
        if (texture == ImTextureID_Invalid || index >= icon_regions.size() || size <= 0)
        {
            return;
        }
        const icon_region& info   = icon_regions[index];
        const float        cosine = std::cos(angle);
        const float        sine   = std::sin(angle);
        const float        extent = std::max(info.m_size.x, info.m_size.y);
        const float        half_x = size * 0.5f * info.m_size.x / extent;
        const float        half_y = size * 0.5f * info.m_size.y / extent;
        const auto         rotate = [&](float x, float y)
        {
            return ImVec2(center.x + x * cosine - y * sine, center.y + x * sine + y * cosine);
        };
        draw_list.AddImageQuad(texture, rotate(-half_x, -half_y), rotate(half_x, -half_y), rotate(half_x, half_y), rotate(-half_x, half_y), info.m_uv_min, {info.m_uv_max.x, info.m_uv_min.y}, info.m_uv_max, {info.m_uv_min.x, info.m_uv_max.y}, tint);
    }
}
