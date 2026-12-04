#pragma once

#include <cstdint>
#include <string>

namespace ui::hud
{
    enum class component_type : std::uint8_t
    {
        array_list,
        key_binds,
        keystrokes,
        notifications
    };

    enum class horizontal_alignment : std::uint8_t
    {
        left,
        right,
        center,
        center_translated
    };

    enum class vertical_alignment : std::uint8_t
    {
        top,
        bottom,
        center,
        center_translated
    };

    struct alignment
    {
        horizontal_alignment m_horizontal        = horizontal_alignment::left;
        vertical_alignment   m_vertical          = vertical_alignment::top;
        float                m_horizontal_offset = 0;
        float                m_vertical_offset   = 0;
    };

    struct component
    {
        component_type m_type              = component_type::array_list;
        std::string    m_id                = "";
        std::string    m_name              = "";
        std::string    m_description       = "";
        alignment      m_alignment         = {};
        alignment      m_default_alignment = {};
        int            m_z_index           = 0;
        bool           m_is_singleton      = true;
        bool           m_is_enabled        = true;
    };
}
