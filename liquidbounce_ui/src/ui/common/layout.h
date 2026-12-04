#pragma once

#include <string>
#include <string_view>

#include <imgui/imgui.h>

namespace ui::common
{
    struct reveal_block
    {
        ImGuiID m_height_id  = 0;
        ImVec2  m_start      = {};
        float   m_height     = 0.0f;
        float   m_width      = 0.0f;
        float   m_factor     = 0.0f;
        bool    m_is_slide   = false;
        bool    m_is_started = false;
        bool    m_is_visible = false;
    };

    class content_scope
    {
    public:
        explicit content_scope(bool is_visible);
        ~content_scope();
        content_scope(const content_scope&)            = delete;
        content_scope& operator=(const content_scope&) = delete;

    private:
        bool m_is_previously_visible = true;
    };

    class content_indent_scope
    {
    public:
        explicit content_indent_scope(float amount);
        ~content_indent_scope();
        content_indent_scope(const content_indent_scope&)            = delete;
        content_indent_scope& operator=(const content_indent_scope&) = delete;

    private:
        float m_amount                 = 0;
        float m_previous_right         = 0;
        float m_previous_content_right = 0;
    };

    class row_layout_scope
    {
    public:
        row_layout_scope(ImVec2 start, float width);
        ~row_layout_scope();
        row_layout_scope(const row_layout_scope&)            = delete;
        row_layout_scope& operator=(const row_layout_scope&) = delete;
        void              finish(float height);

    private:
        ImVec2 m_start              = {};
        ImVec2 m_previous_max       = {};
        ImVec2 m_previous_ideal_max = {};
        float  m_width              = 0;
        bool   m_is_finished        = false;
    };

    constexpr ImGuiID string_id(std::string_view value, ImGuiID seed = 2166136261u)
    {
        for (const unsigned char character : value)
        {
            seed = (seed ^ character) * 16777619u;
        }
        return seed;
    }

    void         push_id(std::string_view value);
    std::string  window_name(std::string_view prefix, std::string_view identity);
    void         bring_window_to_front(const char* name = nullptr);
    void         close_popup(ImGuiID id);
    void         clear_active_item(ImGuiID id);
    bool         previous_window_value(const char* name, ImGuiID id, float& value);
    void         label(std::string_view text);
    void         space(float height);
    void         finish_row(ImVec2 start, float width, float height);
    bool         is_content_visible();
    float        cached_height(ImGuiID id, float fallback);
    void         cache_height(ImGuiID id, float height);
    void         clear_layout_state();
    void         collect_layout_state();
    reveal_block begin_reveal(const char* id, bool is_open, float width, float estimated_height, float duration = 0.28f, bool is_slide = false, bool is_mounting = false);
    void         end_reveal(const reveal_block& block);
}
