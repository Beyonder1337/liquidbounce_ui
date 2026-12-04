#include "numeric_input.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>

#include <imgui/imgui.h>

#include "../common/animation.h"
#include "../common/drawing.h"
#include "../common/layout.h"
#include "../common/state_cache.h"
#include "../common/style.h"
#include "state.h"
#include "text_input.h"
#include "ui/context.h"

namespace ui::widgets
{
    namespace
    {
        struct number_state
        {
            std::string m_text            = {};
            bool        m_is_active       = false;
            bool        m_is_edited       = false;
            bool        m_is_empty        = false;
            int         m_frame           = -1;
            int         m_last_seen_frame = -1;
            double      m_value           = 0;
        };

        struct slider_track
        {
            double m_minimum = 0;
            double m_maximum = 0;
            double m_step    = 1;
        };

        struct slider_state
        {
            struct handle_state
            {
                double m_start_value = 0;
                float  m_start_mouse = 0;
                int    m_frame       = -1;
                bool   m_is_dragging = false;
            };

            slider_track                m_track            = {};
            std::array<handle_state, 2> m_handles          = {};
            std::array<float, 2>        m_positions        = {};
            std::array<double, 2>       m_values           = {};
            bool                        m_has_upper_value  = false;
            double                      m_declared_minimum = 0;
            double                      m_declared_maximum = 0;
            bool                        m_is_integer       = false;
            bool                        m_is_initialized   = false;
            int                         m_last_seen_frame  = -1;
        };

        std::unordered_map<ImGuiID, number_state> g_number_states = {};
        std::unordered_map<ImGuiID, slider_state> g_slider_states = {};

        double snap_slider_value(double value, const slider_track& track)
        {
            if (!std::isfinite(value))
            {
                return track.m_minimum;
            }
            const double limited = std::clamp(value, track.m_minimum, track.m_maximum);
            if (limited == track.m_maximum || track.m_minimum == track.m_maximum)
            {
                return limited;
            }
            return std::clamp(track.m_minimum + std::round((limited - track.m_minimum) / track.m_step) * track.m_step, track.m_minimum, track.m_maximum);
        }

        slider_track prepare_slider(const char* id, double from, const double* to, double minimum, double maximum, bool is_integer, bool is_mounting)
        {
            minimum = std::isfinite(minimum) ? minimum : 0;
            maximum = std::isfinite(maximum) ? maximum : minimum;
            if (minimum > maximum)
            {
                std::swap(minimum, maximum);
            }
            slider_state& state      = g_slider_states[ImGui::GetID(id)];
            state.m_last_seen_frame  = ImGui::GetFrameCount();
            const auto matches_value = [is_integer](double previous, double current)
            {
                return previous == current || (!is_integer && std::isfinite(previous) && previous >= std::numeric_limits<float>::lowest() && previous <= std::numeric_limits<float>::max() && static_cast<double>(static_cast<float>(previous)) == current);
            };
            const bool is_external_update = !matches_value(state.m_values[0], from) || state.m_has_upper_value != (to != nullptr) || (to && !matches_value(state.m_values[1], *to));
            if (is_mounting || !state.m_is_initialized || is_external_update || minimum != state.m_declared_minimum || maximum != state.m_declared_maximum || is_integer != state.m_is_integer)
            {
                const double first         = std::isfinite(from) ? from : minimum;
                const double last          = to && std::isfinite(*to) ? *to : first;
                const double low           = std::min({minimum, first, last});
                const double high          = std::max({maximum, first, last});
                const double basis         = maximum + (high - low) - (maximum - minimum);
                const double step          = is_integer ? 1 : (basis > 100 ? 0.1 : (basis <= 0.1 ? 0.0001 : (basis <= 1 ? 0.001 : 0.01)));
                state.m_track              = {low, high, step};
                state.m_declared_minimum   = minimum;
                state.m_declared_maximum   = maximum;
                state.m_is_integer         = is_integer;
                state.m_is_initialized     = true;
                state.m_handles            = {};
                const double  span         = high - low;
                const ImGuiID animation_id = ImGui::GetID(id);
                state.m_positions          = {span > 0 ? static_cast<float>((first - low) / span) : 0, span > 0 ? static_cast<float>((last - low) / span) : 1};
                ui::common::reset_animation(animation_id, "from_position", state.m_positions[0]);
                ui::common::reset_animation(animation_id, "to_position", state.m_positions[1]);
            }
            return state.m_track;
        }

        void set_slider_values(double& from, double* to, const slider_track& track)
        {
            from = snap_slider_value(from, track);
            if (to)
            {
                *to = std::max(from, snap_slider_value(*to, track));
            }
        }

        bool slider(const char* id, double& from, double* to, const slider_track& track, bool is_set)
        {
            const ImVec2  start        = ImGui::GetCursorScreenPos();
            const float   width        = std::max(2.0f, ImGui::GetContentRegionAvail().x);
            const double  span         = track.m_maximum - track.m_minimum;
            const float   radius       = ui::common::scaled(6);
            const float   inset        = std::min(radius, width * 0.5f);
            const float   left         = start.x + inset;
            const float   length       = width - 2 * inset;
            const ImGuiID animation_id = ImGui::GetID(id);
            slider_state& state        = g_slider_states[animation_id];
            state.m_last_seen_frame    = ImGui::GetFrameCount();
            const float from_display   = state.m_positions[0];
            const float to_display     = state.m_positions[1];
            const float from_center    = left + length * from_display;
            const float to_center      = left + length * to_display;
            bool        is_changed     = false;
            const float split          = to ? std::clamp((from_center + to_center) * 0.5f, start.x + 1, start.x + width - 1) : start.x + width;
            if (is_set)
            {
                state.m_handles = {};
            }
            ImGui::PushID(id);
            for (int handle = 0; handle < (to ? 2 : 1); ++handle)
            {
                const float hit_left  = handle == 0 ? start.x : split;
                const float hit_right = handle == 0 ? split : start.x + width;
                ImGui::SetCursorScreenPos({hit_left, start.y});
                ImGui::InvisibleButton(handle == 0 ? "from_handle" : "to_handle", {hit_right - hit_left, ui::common::scaled(22)});
                double&                     value     = handle == 0 ? from : *to;
                double                      next      = value;
                bool                        is_edited = false;
                slider_state::handle_state& drag      = state.m_handles[handle];
                const int                   frame     = ImGui::GetFrameCount();
                if (drag.m_frame != frame - 1 || !ui::common::is_content_visible() || ImGui::GetIO().AppFocusLost)
                {
                    drag.m_is_dragging = false;
                }
                drag.m_frame               = frame;
                const bool is_mouse_active = length > 0 && ui::common::is_content_visible() && !ImGui::GetIO().AppFocusLost && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
                if (is_mouse_active && ImGui::IsItemActivated())
                {
                    const ImVec2 mouse = ImGui::GetIO().MousePos;
                    drag.m_start_value = track.m_minimum + static_cast<double>(handle == 0 ? from_display : to_display) * span;
                    drag.m_start_mouse = mouse.x;
                    drag.m_is_dragging = std::abs(mouse.x - (handle == 0 ? from_center : to_center)) <= radius && std::abs(mouse.y - start.y - ui::common::scaled(11)) <= radius;
                    if (drag.m_is_dragging)
                    {
                        ui::common::reset_animation(animation_id, handle == 0 ? "from_position" : "to_position", handle == 0 ? from_display : to_display);
                    }
                    if (!drag.m_is_dragging)
                    {
                        next      = snap_slider_value(track.m_minimum + (mouse.x - left) / length * span, track);
                        is_edited = true;
                    }
                }
                if (is_mouse_active && drag.m_is_dragging)
                {
                    next      = snap_slider_value(drag.m_start_value + static_cast<double>((ImGui::GetIO().MousePos.x - drag.m_start_mouse) / length) * span, track);
                    is_edited = true;
                }
                if (!ImGui::IsItemActive())
                {
                    drag.m_is_dragging = false;
                }
                if (is_edited)
                {
                    next        = handle == 1 ? std::max(snap_slider_value(from, track), next) : (to ? std::min(snap_slider_value(*to, track), next) : next);
                    is_changed |= next != value;
                    value       = next;
                }
            }
            ImGui::PopID();
            const float from_target   = span > 0 && std::isfinite(from) ? static_cast<float>((from - track.m_minimum) / span) : 0;
            const float to_target     = to && span > 0 && std::isfinite(*to) ? static_cast<float>((*to - track.m_minimum) / span) : (to ? 1.0f : from_target);
            state.m_positions[0]      = ui::common::animate(animation_id, "from_position", from_target, ui::common::interaction_duration, from_target);
            state.m_positions[1]      = ui::common::animate(animation_id, "to_position", to_target, ui::common::interaction_duration, to_target);
            const float from_position = left + length * state.m_positions[0];
            const float to_position   = left + length * state.m_positions[1];
            const float y             = start.y + ui::common::scaled(11);
            ImDrawList& draw_list     = *ImGui::GetWindowDrawList();
            draw_list.AddRectFilled({left, y - ui::common::scaled(1)}, {left + length, y + ui::common::scaled(1)}, common::with_alpha(common::slider_track), ui::common::scaled(1));
            draw_list.AddRectFilled({to ? from_position : left, y - ui::common::scaled(1)}, {to ? to_position : from_position, y + ui::common::scaled(1)}, common::with_alpha(common::accent));
            draw_list.AddCircleFilled({from_position, y}, radius, common::with_alpha(common::accent));
            if (to)
            {
                draw_list.AddCircleFilled({to_position, y}, radius, common::with_alpha(common::accent));
            }
            ui::common::finish_row(start, width, ui::common::scaled(22));
            return is_changed;
        }

        std::optional<double> parse_number(std::string_view text, bool is_integer, bool is_prefix_allowed)
        {
            const std::size_t first = text.find_first_not_of(" \t\r\n\f\v");
            if (first == std::string_view::npos)
            {
                return {};
            }
            text.remove_prefix(first);
            if (text.starts_with('+'))
            {
                text.remove_prefix(1);
                if (text.starts_with('-') || text.starts_with('+'))
                {
                    return {};
                }
            }
            double      number = 0;
            const char* end    = text.data();
            std::errc   error  = {};
            if (is_integer && is_prefix_allowed)
            {
                const bool is_negative = text.starts_with('-');
                if (is_negative)
                {
                    text.remove_prefix(1);
                }
                const int base = text.starts_with("0x") || text.starts_with("0X") ? 16 : 10;
                if (base == 16)
                {
                    text.remove_prefix(2);
                }
                std::size_t count = 0;
                for (const char character : text)
                {
                    const int digit = character >= '0' && character <= '9' ? character - '0' : (character >= 'a' && character <= 'f' ? character - 'a' + 10 : (character >= 'A' && character <= 'F' ? character - 'A' + 10 : -1));
                    if (digit < 0 || digit >= base)
                    {
                        break;
                    }
                    const double maximum = std::numeric_limits<double>::max();
                    number               = number > (maximum - digit) / base ? maximum : number * base + digit;
                    ++count;
                }
                return count == 0 ? std::optional<double>{} : std::optional<double>(is_negative ? -number : number);
            }
            if (is_integer)
            {
                int                          integer = 0;
                const std::from_chars_result result  = std::from_chars(text.data(), text.data() + text.size(), integer);
                number                               = integer;
                end                                  = result.ptr;
                error                                = result.ec;
            }
            else
            {
                const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), number);
                end                                 = result.ptr;
                error                               = result.ec;
            }
            if (error != std::errc{} || !std::isfinite(number) || (!is_prefix_allowed && end != text.data() + text.size()))
            {
                return {};
            }
            return number;
        }

        std::string format_number(double value, bool is_integer, int precision = 4, number_format format = number_format::fixed)
        {
            std::array<char, 384> buffer = {};
            if (is_integer)
            {
                std::snprintf(buffer.data(), buffer.size(), "%.0f", value);
            }
            else if (format == number_format::round_trip)
            {
                char* const                end    = buffer.data() + buffer.size();
                const std::to_chars_result result = precision == std::numeric_limits<float>::max_digits10 ? std::to_chars(buffer.data(), end, static_cast<float>(value)) : std::to_chars(buffer.data(), end, value);
                return result.ec == std::errc{} ? std::string(buffer.data(), result.ptr) : std::string{};
            }
            else
            {
                std::snprintf(buffer.data(), buffer.size(), "%.*f", precision, value);
            }
            std::string result = buffer.data();
            if (!is_integer && result.find('.') != std::string::npos)
            {
                while (result.ends_with('0'))
                {
                    result.pop_back();
                }
                if (result.ends_with('.'))
                {
                    result.pop_back();
                }
            }
            return result;
        }
    }

    void clear_numeric_input_state()
    {
        g_number_states.clear();
        g_slider_states.clear();
    }

    void collect_numeric_input_state()
    {
        ui::common::collect_unused_states(g_number_states);
        ui::common::collect_unused_states(g_slider_states);
    }

    bool number_input(const char* id, double& value, float width, const number_input_options& options)
    {
        const bool   is_integer     = options.m_is_integer;
        const bool   is_inline      = options.m_is_inline;
        const bool   is_submit_only = options.m_is_submit_only;
        const double minimum        = options.m_minimum;
        const double maximum        = options.m_maximum;
        if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum > maximum)
        {
            return false;
        }
        number_state& state     = g_number_states[ImGui::GetID(id)];
        const int     frame     = ImGui::GetFrameCount();
        state.m_last_seen_frame = frame;
        if ((!state.m_is_active && (!state.m_is_empty || state.m_value != value)) || state.m_frame != frame - 1)
        {
            state.m_text      = format_number(value, is_integer, options.m_precision, options.m_format);
            state.m_is_edited = false;
            state.m_is_empty  = false;
        }
        state.m_value                = value;
        state.m_frame                = frame;
        const std::string   previous = state.m_text;
        ImGuiInputTextFlags flags    = ImGuiInputTextFlags_EnterReturnsTrue;
        if (!is_inline)
        {
            flags |= ImGuiInputTextFlags_CharsScientific;
        }
        const bool is_entered      = text_input(id, state.m_text, options.m_hint, width, is_inline, flags, 2);
        const bool is_committed    = is_entered || (!is_submit_only && ImGui::IsItemDeactivatedAfterEdit());
        state.m_is_active          = ImGui::IsItemActive();
        const ImGuiKeyData& escape = ImGui::GetIO().KeysData[ImGuiKey_Escape - ImGuiKey_NamedKey_BEGIN];
        if (ImGui::IsItemDeactivated() && ((escape.Down && escape.DownDuration == 0) || (is_submit_only && !is_entered)))
        {
            state.m_text      = format_number(value, is_integer, options.m_precision, options.m_format);
            state.m_is_edited = false;
            state.m_is_empty  = false;
            return false;
        }
        state.m_is_edited |= state.m_text != previous;
        if (!state.m_is_edited || (is_submit_only && !is_committed) || (!is_submit_only && state.m_text == previous && !is_committed))
        {
            return false;
        }
        const std::optional<double> parsed = parse_number(state.m_text, is_integer, is_inline);
        if (!parsed)
        {
            state.m_is_empty = !is_inline;
            if (!is_inline && !state.m_is_active)
            {
                state.m_text.clear();
            }
            return false;
        }
        state.m_is_empty  = false;
        const double next = is_inline && is_integer ? std::clamp(*parsed, minimum, maximum) : *parsed;
        if (next < minimum || next > maximum || next == value)
        {
            return false;
        }
        value = next;
        return true;
    }

    bool number_row(std::string_view name, double& from, double* to, double minimum, double maximum, std::string_view suffix, bool is_integer, bool is_mounting)
    {
        const slider_track         track         = prepare_slider("slider", from, to, minimum, maximum, is_integer, is_mounting);
        const double               type_minimum  = is_integer ? std::numeric_limits<int>::lowest() : static_cast<double>(std::numeric_limits<float>::lowest());
        const double               type_maximum  = is_integer ? std::numeric_limits<int>::max() : static_cast<double>(std::numeric_limits<float>::max());
        const double               input_minimum = is_integer ? track.m_minimum : type_minimum;
        const double               input_maximum = is_integer ? track.m_maximum : type_maximum;
        const number_input_options options       = {.m_is_integer = is_integer, .m_is_submit_only = true, .m_minimum = input_minimum, .m_maximum = input_maximum};
        const ImVec2               start         = ImGui::GetCursorScreenPos();
        const float                width         = ImGui::GetContentRegionAvail().x;
        const float                label_width   = ui::common::text_width(name);
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        const float suffix_width        = suffix.empty() ? 0 : ui::common::text_width(suffix) + ui::common::scaled(5);
        const float dash_text_width     = to ? ui::common::text_width("-") : 0;
        const float dash_width          = to ? dash_text_width + ui::common::scaled(4) : 0;
        const float maximum_input_width = std::max(ui::common::scaled(20), (width - suffix_width - dash_width - std::min(label_width, width * 0.4f)) / (to ? 2 : 1));
        const float minimum_input_width = ui::common::scaled(to ? 5 : 18);
        const float from_text_width     = ui::common::text_width(format_number(from, is_integer));
        const float from_width          = std::clamp(from_text_width + ui::common::scaled(4), minimum_input_width, maximum_input_width);
        const float to_width            = to ? std::clamp(ui::common::text_width(format_number(*to, is_integer)) + ui::common::scaled(4), minimum_input_width, maximum_input_width) : 0;
        const float input_left          = start.x + width - suffix_width - from_width - to_width - dash_width;
        bool        is_set              = false;
        ImGui::PopFont();
        ui::common::draw_text(start, name, common::text, std::max(1.0f, input_left - start.x - ui::common::scaled(5)));
        ImGui::PushFont(ui::get_context().get_font(font_weight::regular), ui::common::scaled(ui::common::body_size));
        ImGui::SetCursorScreenPos({input_left, start.y});
        if (number_input("from", from, from_width, options))
        {
            set_slider_values(from, to, track);
            is_set = true;
        }
        if (to)
        {
            const float to_left    = input_left + from_width + dash_width;
            const float from_right = input_left + std::min(from_text_width, from_width);
            ui::common::draw_text({(from_right + to_left - dash_text_width) * 0.5f, start.y}, "-");
            ImGui::SetCursorScreenPos({to_left, start.y});
            if (number_input("to", *to, to_width, options))
            {
                set_slider_values(from, to, track);
                is_set = true;
            }
        }
        if (!suffix.empty())
        {
            ui::common::draw_text({start.x + width - ui::common::text_width(suffix), start.y}, suffix);
        }
        ImGui::PopFont();
        ui::common::finish_row(start, width, ui::common::scaled(ui::common::body_size));
        const bool    is_changed = slider("slider", from, to, track, is_set) || is_set;
        slider_state& state      = g_slider_states[ImGui::GetID("slider")];
        state.m_values           = {from, to ? *to : from};
        state.m_has_upper_value  = to != nullptr;
        return is_changed;
    }
}
