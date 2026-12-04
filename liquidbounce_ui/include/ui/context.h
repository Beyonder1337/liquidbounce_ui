#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>

#include <imgui/imgui.h>

namespace ui
{
    enum class font_weight : std::uint8_t
    {
        light,
        regular,
        medium,
        bold,
        count
    };

    class context
    {
    public:
        void                         set_icon_atlas(ImTextureID icon_atlas) noexcept;
        ImTextureID                  get_icon_atlas() const noexcept;
        void                         set_scale(float scale) noexcept;
        float                        get_scale() const noexcept;
        void                         set_configs_directory(std::filesystem::path configs_directory);
        const std::filesystem::path& get_configs_directory() const noexcept;
        void                         set_font(font_weight weight, ImFont* font) noexcept;
        ImFont*                      get_font(font_weight weight) const noexcept;

    private:
        ImTextureID                                                       m_icon_atlas        = ImTextureID_Invalid;
        float                                                             m_scale             = 1.0f;
        std::filesystem::path                                             m_configs_directory = {};
        std::array<ImFont*, static_cast<std::size_t>(font_weight::count)> m_fonts             = {};
    };

    const context& get_context();
    void           set_context(const context& value);
}
