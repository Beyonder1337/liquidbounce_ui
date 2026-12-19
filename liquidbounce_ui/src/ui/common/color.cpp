#include "color.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <system_error>

#include <imgui/imgui.h>

namespace ui::common
{
    namespace
    {
        struct named_color
        {
            std::string_view m_name = {};
            std::uint32_t    m_rgb  = 0;
        };

        constexpr std::array named_colors = std::to_array<named_color>({
            {           "aliceblue", 0xF0F8FF},
            {        "antiquewhite", 0xFAEBD7},
            {                "aqua", 0x00FFFF},
            {          "aquamarine", 0x7FFFD4},
            {               "azure", 0xF0FFFF},
            {               "beige", 0xF5F5DC},
            {              "bisque", 0xFFE4C4},
            {               "black", 0x000000},
            {      "blanchedalmond", 0xFFEBCD},
            {                "blue", 0x0000FF},
            {          "blueviolet", 0x8A2BE2},
            {               "brown", 0xA52A2A},
            {           "burlywood", 0xDEB887},
            {           "cadetblue", 0x5F9EA0},
            {          "chartreuse", 0x7FFF00},
            {           "chocolate", 0xD2691E},
            {               "coral", 0xFF7F50},
            {      "cornflowerblue", 0x6495ED},
            {            "cornsilk", 0xFFF8DC},
            {             "crimson", 0xDC143C},
            {                "cyan", 0x00FFFF},
            {            "darkblue", 0x00008B},
            {            "darkcyan", 0x008B8B},
            {       "darkgoldenrod", 0xB8860B},
            {            "darkgray", 0xA9A9A9},
            {           "darkgreen", 0x006400},
            {            "darkgrey", 0xA9A9A9},
            {           "darkkhaki", 0xBDB76B},
            {         "darkmagenta", 0x8B008B},
            {      "darkolivegreen", 0x556B2F},
            {          "darkorange", 0xFF8C00},
            {          "darkorchid", 0x9932CC},
            {             "darkred", 0x8B0000},
            {          "darksalmon", 0xE9967A},
            {        "darkseagreen", 0x8FBC8F},
            {       "darkslateblue", 0x483D8B},
            {       "darkslategray", 0x2F4F4F},
            {       "darkslategrey", 0x2F4F4F},
            {       "darkturquoise", 0x00CED1},
            {          "darkviolet", 0x9400D3},
            {            "deeppink", 0xFF1493},
            {         "deepskyblue", 0x00BFFF},
            {             "dimgray", 0x696969},
            {             "dimgrey", 0x696969},
            {          "dodgerblue", 0x1E90FF},
            {           "firebrick", 0xB22222},
            {         "floralwhite", 0xFFFAF0},
            {         "forestgreen", 0x228B22},
            {             "fuchsia", 0xFF00FF},
            {           "gainsboro", 0xDCDCDC},
            {          "ghostwhite", 0xF8F8FF},
            {                "gold", 0xFFD700},
            {           "goldenrod", 0xDAA520},
            {                "gray", 0x808080},
            {               "green", 0x008000},
            {         "greenyellow", 0xADFF2F},
            {                "grey", 0x808080},
            {            "honeydew", 0xF0FFF0},
            {             "hotpink", 0xFF69B4},
            {           "indianred", 0xCD5C5C},
            {              "indigo", 0x4B0082},
            {               "ivory", 0xFFFFF0},
            {               "khaki", 0xF0E68C},
            {            "lavender", 0xE6E6FA},
            {       "lavenderblush", 0xFFF0F5},
            {           "lawngreen", 0x7CFC00},
            {        "lemonchiffon", 0xFFFACD},
            {           "lightblue", 0xADD8E6},
            {          "lightcoral", 0xF08080},
            {           "lightcyan", 0xE0FFFF},
            {"lightgoldenrodyellow", 0xFAFAD2},
            {           "lightgray", 0xD3D3D3},
            {          "lightgreen", 0x90EE90},
            {           "lightgrey", 0xD3D3D3},
            {           "lightpink", 0xFFB6C1},
            {         "lightsalmon", 0xFFA07A},
            {       "lightseagreen", 0x20B2AA},
            {        "lightskyblue", 0x87CEFA},
            {      "lightslategray", 0x778899},
            {      "lightslategrey", 0x778899},
            {      "lightsteelblue", 0xB0C4DE},
            {         "lightyellow", 0xFFFFE0},
            {                "lime", 0x00FF00},
            {           "limegreen", 0x32CD32},
            {               "linen", 0xFAF0E6},
            {             "magenta", 0xFF00FF},
            {              "maroon", 0x800000},
            {    "mediumaquamarine", 0x66CDAA},
            {          "mediumblue", 0x0000CD},
            {        "mediumorchid", 0xBA55D3},
            {        "mediumpurple", 0x9370DB},
            {      "mediumseagreen", 0x3CB371},
            {     "mediumslateblue", 0x7B68EE},
            {   "mediumspringgreen", 0x00FA9A},
            {     "mediumturquoise", 0x48D1CC},
            {     "mediumvioletred", 0xC71585},
            {        "midnightblue", 0x191970},
            {           "mintcream", 0xF5FFFA},
            {           "mistyrose", 0xFFE4E1},
            {            "moccasin", 0xFFE4B5},
            {         "navajowhite", 0xFFDEAD},
            {                "navy", 0x000080},
            {             "oldlace", 0xFDF5E6},
            {               "olive", 0x808000},
            {           "olivedrab", 0x6B8E23},
            {              "orange", 0xFFA500},
            {           "orangered", 0xFF4500},
            {              "orchid", 0xDA70D6},
            {       "palegoldenrod", 0xEEE8AA},
            {           "palegreen", 0x98FB98},
            {       "paleturquoise", 0xAFEEEE},
            {       "palevioletred", 0xDB7093},
            {          "papayawhip", 0xFFEFD5},
            {           "peachpuff", 0xFFDAB9},
            {                "peru", 0xCD853F},
            {                "pink", 0xFFC0CB},
            {                "plum", 0xDDA0DD},
            {          "powderblue", 0xB0E0E6},
            {              "purple", 0x800080},
            {       "rebeccapurple", 0x663399},
            {                 "red", 0xFF0000},
            {           "rosybrown", 0xBC8F8F},
            {           "royalblue", 0x4169E1},
            {         "saddlebrown", 0x8B4513},
            {              "salmon", 0xFA8072},
            {          "sandybrown", 0xF4A460},
            {            "seagreen", 0x2E8B57},
            {            "seashell", 0xFFF5EE},
            {              "sienna", 0xA0522D},
            {              "silver", 0xC0C0C0},
            {             "skyblue", 0x87CEEB},
            {           "slateblue", 0x6A5ACD},
            {           "slategray", 0x708090},
            {           "slategrey", 0x708090},
            {                "snow", 0xFFFAFA},
            {         "springgreen", 0x00FF7F},
            {           "steelblue", 0x4682B4},
            {                 "tan", 0xD2B48C},
            {                "teal", 0x008080},
            {             "thistle", 0xD8BFD8},
            {              "tomato", 0xFF6347},
            {           "turquoise", 0x40E0D0},
            {              "violet", 0xEE82EE},
            {               "wheat", 0xF5DEB3},
            {               "white", 0xFFFFFF},
            {          "whitesmoke", 0xF5F5F5},
            {              "yellow", 0xFFFF00},
            {         "yellowgreen", 0x9ACD32}
        });

        bool hex_to_color(std::string_view hex, std::uint32_t& color)
        {
            if (hex.starts_with('#'))
            {
                hex.remove_prefix(1);
            }
            if (hex.size() != 3 && hex.size() != 4 && hex.size() != 6 && hex.size() != 8)
            {
                return false;
            }
            std::uint32_t                parsed = 0;
            const std::from_chars_result result = std::from_chars(hex.data(), hex.data() + hex.size(), parsed, 16);
            if (result.ec != std::errc{} || result.ptr != hex.data() + hex.size())
            {
                return false;
            }
            if (hex.size() <= 4)
            {
                const bool          has_alpha = hex.size() == 4;
                const std::uint32_t rgb       = has_alpha ? parsed >> 4 : parsed;
                const std::uint32_t red       = ((rgb >> 8) & 15) * 17;
                const std::uint32_t green     = ((rgb >> 4) & 15) * 17;
                const std::uint32_t blue      = (rgb & 15) * 17;
                const std::uint32_t alpha     = has_alpha ? (parsed & 15) * 17 : 255;
                color                         = (alpha << 24) | (red << 16) | (green << 8) | blue;
            }
            else
            {
                color = hex.size() == 6 ? 0xFF000000 | parsed : ((parsed & 255) << 24) | (parsed >> 8);
            }
            return true;
        }
    }

    ImU32 argb_to_imgui_color(std::uint32_t color)
    {
        return IM_COL32((color >> 16) & 255, (color >> 8) & 255, color & 255, (color >> 24) & 255);
    }

    std::string color_to_hex(std::uint32_t color)
    {
        std::array<char, 10> buffer = {};
        if ((color >> 24) == 255)
        {
            std::snprintf(buffer.data(), buffer.size(), "#%06X", color & 0xFFFFFF);
        }
        else
        {
            std::snprintf(buffer.data(), buffer.size(), "#%06X%02X", color & 0xFFFFFF, color >> 24);
        }
        return buffer.data();
    }

    bool parse_color(std::string_view text, std::uint32_t& color)
    {
        const std::size_t first = text.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos)
        {
            return false;
        }
        text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        if (hex_to_color(text, color))
        {
            return true;
        }
        std::string input = std::string(text);
        std::ranges::transform(input, input.begin(), [](unsigned char character)
        {
            return static_cast<char>(std::tolower(character));
        });
        if (input == "transparent")
        {
            color = 0;
            return true;
        }
        const decltype(named_colors)::const_iterator named = std::ranges::lower_bound(named_colors, input, {}, &named_color::m_name);
        if (named != named_colors.end() && named->m_name == input)
        {
            color = 0xFF000000u | named->m_rgb;
            return true;
        }
        const std::size_t opening = input.find('(');
        if (opening == std::string::npos || input.back() != ')')
        {
            return false;
        }
        const std::string_view type    = {input.data(), opening};
        const bool             is_rgb  = type == "rgb" || type == "rgba";
        const bool             is_hsl  = type == "hsl" || type == "hsla";
        const bool             is_hsv  = type == "hsv" || type == "hsva";
        const bool             is_cmyk = type == "cmyk";
        if (!is_rgb && !is_hsl && !is_hsv && !is_cmyk)
        {
            return false;
        }
        std::array          values    = std::to_array({0.0, 0.0, 0.0, 1.0});
        std::array<bool, 4> percents  = {};
        std::size_t         count     = 0;
        std::string_view    remaining = {input.data() + opening + 1, input.size() - opening - 2};
        while (!remaining.empty())
        {
            const std::size_t next = remaining.find_first_not_of(" ,/\t\r\n");
            if (next == std::string_view::npos)
            {
                break;
            }
            remaining.remove_prefix(next);
            if (count == values.size())
            {
                return false;
            }
            const std::from_chars_result parsed = std::from_chars(remaining.data(), remaining.data() + remaining.size(), values[count]);
            if (parsed.ec != std::errc{} || !std::isfinite(values[count]) || values[count] < 0)
            {
                return false;
            }
            remaining.remove_prefix(static_cast<std::size_t>(parsed.ptr - remaining.data()));
            if (remaining.starts_with('%'))
            {
                percents[count] = true;
                remaining.remove_prefix(1);
            }
            if (!remaining.empty() && remaining.find_first_of(" ,/\t\r\n") != 0)
            {
                return false;
            }
            ++count;
        }
        if ((count != 3 && count != 4) || (is_cmyk && count != 4) || ((type == "rgba" || type == "hsla" || type == "hsva") && count != 4))
        {
            return false;
        }
        double alpha = is_cmyk || count == 3 ? 1 : values[3] / (percents[3] ? 100 : 1);
        if (alpha > 1)
        {
            return false;
        }
        std::array<double, 3> rgb = {};
        if (is_rgb)
        {
            for (std::size_t index = 0; index < 3; ++index)
            {
                if (values[index] > (percents[index] ? 100 : 255))
                {
                    return false;
                }
                rgb[index] = values[index] / (percents[index] ? 100 : 255);
            }
        }
        else if (is_cmyk)
        {
            for (const double component : values)
            {
                if (component > 100)
                {
                    return false;
                }
            }
            for (std::size_t index = 0; index < 3; ++index)
            {
                rgb[index] = (1 - values[index] / 100) * (1 - values[3] / 100);
            }
        }
        else
        {
            if (values[0] > 360 || values[1] > 100 || values[2] > 100)
            {
                return false;
            }
            double saturation = values[1] / 100;
            double brightness = values[2] / 100;
            if (is_hsl)
            {
                const double chroma  = saturation * std::min(brightness, 1 - brightness);
                saturation           = brightness + chroma > 0 ? 2 * chroma / (brightness + chroma) : 0;
                brightness          += chroma;
            }
            float red   = 0;
            float green = 0;
            float blue  = 0;
            ImGui::ColorConvertHSVtoRGB(static_cast<float>(values[0] / 360), static_cast<float>(saturation), static_cast<float>(brightness), red, green, blue);
            rgb = {red, green, blue};
        }
        const auto byte = [](double value)
        {
            return static_cast<std::uint32_t>(std::clamp(value * 255, 0.0, 255.0));
        };
        color = (byte(alpha) << 24) | (byte(rgb[0]) << 16) | (byte(rgb[1]) << 8) | byte(rgb[2]);
        return true;
    }
}
