#pragma once

#include "ui/catalog.h"

namespace ui::settings
{
    void  clear_group_renderer_state();
    void  clear_color_renderer_state();
    void  clear_binding_renderer_state();
    void  collect_group_renderer_state();
    void  collect_color_renderer_state();
    void  collect_binding_renderer_state();
    void  render_label(const ui::label_setting& value);
    void  render_button(ui::button_setting& value);
    void  render_boolean(ui::boolean_setting& value);
    void  render_text(ui::text_setting& value);
    void  render_int(ui::int_setting& value);
    void  render_int_range(ui::int_range_setting& value);
    void  render_float(ui::float_setting& value);
    void  render_float_range(ui::float_range_setting& value);
    void  render_color(ui::color_setting& value);
    void  render_choose(ui::choose_setting& value);
    void  cancel_choice_transition(const ui::choice_setting& value);
    void  render_choice(ui::choice_setting& value);
    float multi_choose_height(const ui::multi_choose_setting& value, float width);
    void  render_multi_choose(ui::multi_choose_setting& value);
    void  render_configurable(ui::configurable_setting& value);
    void  render_togglable(ui::togglable_setting& value);
    void  render_bind(ui::bind_setting& value);
    void  render_key(ui::key_setting& value);
    void  render_vector(ui::setting& value);
}
