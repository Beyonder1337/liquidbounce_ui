#include "ui/context.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <utility>

#include <imgui/imgui.h>

namespace ui
{
    namespace
    {
        context current_context = {};
    }

    void context::set_icon_atlas(ImTextureID icon_atlas) noexcept
    {
        m_icon_atlas = icon_atlas;
    }

    ImTextureID context::get_icon_atlas() const noexcept
    {
        return m_icon_atlas;
    }

    void context::set_scale(float scale) noexcept
    {
        m_scale = scale;
    }

    float context::get_scale() const noexcept
    {
        return m_scale;
    }

    void context::set_configs_directory(std::filesystem::path configs_directory)
    {
        m_configs_directory = std::move(configs_directory);
    }

    const std::filesystem::path& context::get_configs_directory() const noexcept
    {
        return m_configs_directory;
    }

    void context::set_font(font_weight weight, ImFont* font) noexcept
    {
        const std::size_t index = static_cast<std::size_t>(weight);
        IM_ASSERT(index < m_fonts.size());
        if (index < m_fonts.size())
        {
            m_fonts[index] = font;
        }
    }

    ImFont* context::get_font(font_weight weight) const noexcept
    {
        const std::size_t index = static_cast<std::size_t>(weight);
        IM_ASSERT(index < m_fonts.size());
        if (index >= m_fonts.size())
        {
            return nullptr;
        }
        if (ImFont* font = m_fonts[index])
        {
            return font;
        }
        ImFont* regular = m_fonts[static_cast<std::size_t>(font_weight::regular)];
        ImFont* medium  = m_fonts[static_cast<std::size_t>(font_weight::medium)];
        ImFont* light   = m_fonts[static_cast<std::size_t>(font_weight::light)];
        ImFont* bold    = m_fonts[static_cast<std::size_t>(font_weight::bold)];
        if (!regular)
        {
            regular = medium ? medium : (light ? light : bold);
        }
        return weight == font_weight::bold && medium ? medium : regular;
    }

    const context& get_context()
    {
        return current_context;
    }

    void set_context(const context& value)
    {
        current_context   = value;
        const float scale = value.get_scale();
        current_context.set_scale(std::isfinite(scale) ? std::clamp(scale, 0.5f, 8.0f) : 1.0f);
    }
}
