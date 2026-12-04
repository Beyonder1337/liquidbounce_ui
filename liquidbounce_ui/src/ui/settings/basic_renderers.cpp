#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

#include <imgui/imgui.h>

#include "../common/callback.h"
#include "../common/layout.h"
#include "../common/style.h"
#include "../widgets/buttons.h"
#include "../widgets/numeric_input.h"
#include "../widgets/text_input.h"
#include "renderers.h"
#include "ui/catalog.h"
#include "ui/context.h"

namespace ui::settings
{
    namespace
    {
        void render_vector_inputs(std::string_view name, std::array<float*, 3> values, int axes)
        {
            ui::common::label(name);
            const ImVec2         start       = ImGui::GetCursorScreenPos();
            const float          width       = ImGui::GetContentRegionAvail().x;
            const float          input_width = (width - ui::common::scaled(5) * (axes - 1)) / axes;
            constexpr std::array axis_names  = std::to_array<const char*>({"X", "Y", "Z"});
            ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
            for (int index = 0; index < axes; ++index)
            {
                ImGui::SetCursorScreenPos({start.x + (input_width + ui::common::scaled(5)) * index, start.y});
                double                              number  = *values[index];
                const widgets::number_input_options options = {.m_is_inline = false, .m_hint = axis_names[index], .m_precision = std::numeric_limits<float>::max_digits10, .m_format = widgets::number_format::round_trip, .m_minimum = std::numeric_limits<float>::lowest(), .m_maximum = std::numeric_limits<float>::max()};
                if (widgets::number_input(axis_names[index], number, input_width, options))
                {
                    *values[index] = static_cast<float>(number);
                }
            }
            ImGui::PopFont();
            ui::common::finish_row(start, width, ui::common::scaled(ui::common::body_size + 10));
        }
    }

    void render_label(const ui::label_setting& value)
    {
        const std::string text = value.m_text_provider ? value.m_text_provider() : value.m_name;
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        ImGui::PushStyleColor(ImGuiCol_Text, common::text_dimmed);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    void render_button(ui::button_setting& value)
    {
        common::callback_scope callbacks = {};
        if (widgets::button("button", value.m_name, -1.0f, !value.m_is_mounted) && value.m_callback)
        {
            common::defer_action(value.m_callback);
        }
    }

    void render_boolean(ui::boolean_setting& value)
    {
        widgets::toggle_switch("boolean", value.m_name, value.m_value, -1.0f, !value.m_is_mounted);
    }

    void render_text(ui::text_setting& value)
    {
        ui::common::label(value.m_name);
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        widgets::text_input("text", value.m_value, value.m_name.c_str());
        ImGui::PopFont();
    }

    void render_int(ui::int_setting& value)
    {
        double from = value.m_value;
        if (widgets::number_row(value.m_name, from, nullptr, value.m_range.m_from, value.m_range.m_to, value.m_suffix, true, !value.m_is_mounted))
        {
            value.m_value = static_cast<int>(from);
        }
    }

    void render_int_range(ui::int_range_setting& value)
    {
        double from = value.m_value.m_from;
        double to   = value.m_value.m_to;
        if (widgets::number_row(value.m_name, from, &to, value.m_range.m_from, value.m_range.m_to, value.m_suffix, true, !value.m_is_mounted))
        {
            value.m_value = {static_cast<int>(from), static_cast<int>(to)};
        }
    }

    void render_float(ui::float_setting& value)
    {
        double     from       = value.m_value;
        const bool is_changed = widgets::number_row(value.m_name, from, nullptr, value.m_range.m_from, value.m_range.m_to, value.m_suffix, false, !value.m_is_mounted);
        if (is_changed && std::isfinite(from) && from >= std::numeric_limits<float>::lowest() && from <= std::numeric_limits<float>::max())
        {
            value.m_value = static_cast<float>(from);
        }
    }

    void render_float_range(ui::float_range_setting& value)
    {
        double     from       = value.m_value.m_from;
        double     to         = value.m_value.m_to;
        const bool is_changed = widgets::number_row(value.m_name, from, &to, value.m_range.m_from, value.m_range.m_to, value.m_suffix, false, !value.m_is_mounted);
        if (is_changed && std::isfinite(from) && std::isfinite(to) && from >= std::numeric_limits<float>::lowest() && to <= std::numeric_limits<float>::max())
        {
            value.m_value = {static_cast<float>(from), static_cast<float>(to)};
        }
    }

    void render_vector(ui::setting& value)
    {
        switch (value.m_type)
        {
            case ui::setting_type::vector2_f:
            {
                ui::vector2_f_setting& vector = static_cast<ui::vector2_f_setting&>(value);
                render_vector_inputs(value.m_name, std::to_array<float*>({&vector.m_value.m_x, &vector.m_value.m_y, nullptr}), 2);
                break;
            }
            case ui::setting_type::vector3_f:
            {
                ui::vector3_f_setting& vector = static_cast<ui::vector3_f_setting&>(value);
                render_vector_inputs(value.m_name, std::to_array({&vector.m_value.m_x, &vector.m_value.m_y, &vector.m_value.m_z}), 3);
                break;
            }
            default: break;
        }
    }
}
