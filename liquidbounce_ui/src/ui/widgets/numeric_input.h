#pragma once

#include <limits>
#include <string_view>

namespace ui::widgets
{
    enum class number_format
    {
        fixed,
        round_trip
    };

    struct number_input_options
    {
        bool          m_is_integer     = false;
        bool          m_is_inline      = true;
        bool          m_is_submit_only = false;
        const char*   m_hint           = "";
        int           m_precision      = 4;
        number_format m_format         = number_format::fixed;
        double        m_minimum        = std::numeric_limits<double>::lowest();
        double        m_maximum        = std::numeric_limits<double>::max();
    };

    bool number_input(const char* id, double& value, float width, const number_input_options& options = {});
    bool number_row(std::string_view name, double& from, double* to, double minimum, double maximum, std::string_view suffix, bool is_integer, bool is_mounting);
}
