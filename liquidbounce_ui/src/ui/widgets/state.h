#pragma once

namespace ui::widgets
{
    void clear_input_state();
    void clear_key_capture_state();
    void clear_dropdown_state();
    void clear_numeric_input_state();
    void collect_dropdown_state();
    void collect_numeric_input_state();

    inline void reset_widget_state()
    {
        clear_key_capture_state();
        clear_dropdown_state();
        clear_input_state();
        clear_numeric_input_state();
    }

    inline void collect_widget_state()
    {
        collect_dropdown_state();
        collect_numeric_input_state();
    }
}
