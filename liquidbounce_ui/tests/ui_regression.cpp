#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <windows.h>

#include <ImAnim/im_anim.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <nlohmann/json.hpp>

#include "demo/demo.h"
#include "ui/app.h"
#include "ui/catalog.h"
#include "ui/common/animation.h"
#include "ui/common/color.h"
#include "ui/common/drawing.h"
#include "ui/common/layout.h"
#include "ui/common/panel_clip.h"
#include "ui/common/style.h"
#include "ui/config/snapshot.h"
#include "ui/config/store.h"
#include "ui/context.h"
#include "ui/hud/component.h"
#include "ui/hud/components.h"
#include "ui/hud/editor.h"
#include "ui/hud/hud.h"
#include "ui/menu/category_panel.h"
#include "ui/menu/clickgui.h"
#include "ui/menu/configs.h"
#include "ui/menu/menu.h"
#include "ui/runtime.h"
#include "ui/settings/renderers.h"
#include "ui/settings/view.h"
#include "ui/widgets/binding.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/dropdown.h"
#include "ui/widgets/numeric_input.h"
#include "ui/widgets/state.h"
#include "ui/widgets/text_input.h"

namespace
{
    struct alignas(std::max_align_t) allocation_header
    {
        std::size_t m_size = 0;
    };

    std::size_t g_allocated = 0;

    void* allocate(std::size_t size, void*)
    {
        allocation_header* block = static_cast<allocation_header*>(std::malloc(sizeof(allocation_header) + size));
        if (!block)
        {
            std::abort();
        }
        block->m_size  = size;
        g_allocated   += size;
        return block + 1;
    }

    void release(void* pointer, void*)
    {
        if (pointer)
        {
            allocation_header* block  = static_cast<allocation_header*>(pointer) - 1;
            g_allocated              -= block->m_size;
            std::free(block);
        }
    }

    void check(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename value_type>
    void rejects(value_type action)
    {
        bool rejected = false;
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        check(rejected, "Invalid input was accepted");
    }

    template <typename value_type>
    void frame(value_type draw, bool advance_animation = true)
    {
        ImGui::NewFrame();
        if (advance_animation)
        {
            ui::common::begin_animation_frame();
        }
        draw();
        ImGui::Render();
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
            {
                texture->SetTexID(1);
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if (texture->Status == ImTextureStatus_WantDestroy)
            {
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
        }
    }

    void benchmark()
    {
        for (const int count : {100, 1000})
        {
            ui::setting_list values = {};
            for (int index = 0; index < count / 10; ++index)
            {
                std::shared_ptr<ui::configurable_setting> group = std::make_shared<ui::configurable_setting>(std::to_string(index));
                group->m_is_expanded                            = true;
                for (int child = 0; child < 10; ++child)
                {
                    group->m_settings.push_back(std::make_shared<ui::boolean_setting>(std::to_string(child)));
                }
                values.push_back(std::move(group));
            }
            const auto draw = [&]()
            {
                ImGui::SetNextWindowPos({0, 0});
                ImGui::SetNextWindowSize({320, 700});
                ImGui::Begin("benchmark", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ui::settings::render_settings(values);
                ImGui::End();
            };
            for (int index = 0; index < 60; ++index)
            {
                frame(draw);
            }
            const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            for (int index = 0; index < 600; ++index)
            {
                frame(draw);
            }
            const double elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            std::printf("%d settings: %.2f us/frame\n", count, elapsed / 600);
        }
    }

#ifndef UI_BASELINE
    ui::module& demo_module(std::string_view category_name, std::string_view module_name)
    {
        const auto category = std::ranges::find(ui::g_categories, category_name, &ui::category::m_name);
        check(category != ui::g_categories.end(), "Demo category is missing");
        const auto module = std::ranges::find(category->m_modules, module_name, &ui::module::m_name);
        check(module != category->m_modules.end(), "Demo module is missing");
        return *module;
    }

    template <typename value_type>
    std::shared_ptr<value_type> demo_setting(std::string_view category_name, std::string_view module_name, std::string_view setting_name)
    {
        const ui::module& module  = demo_module(category_name, module_name);
        const auto        setting = std::ranges::find_if(module.m_settings, [&](const std::shared_ptr<ui::setting>& value)
        {
            return value->m_name == setting_name;
        });
        check(setting != module.m_settings.end(), "Demo setting is missing");
        std::shared_ptr<value_type> result = std::dynamic_pointer_cast<value_type>(*setting);
        check(result != nullptr, "Demo setting has the wrong type");
        return result;
    }

    template <typename value_type>
    void click(value_type draw, ImVec2 position, ImGuiMouseButton button = ImGuiMouseButton_Left)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(position.x, position.y);
        frame(draw);
        io.AddMouseButtonEvent(button, true);
        frame(draw);
        io.AddMouseButtonEvent(button, false);
        frame(draw);
        io.AddMousePosEvent(-100, -100);
    }

    template <typename value_type>
    void settle(value_type draw, float seconds = 0.4f)
    {
        const int count = static_cast<int>(std::ceil(seconds / ImGui::GetIO().DeltaTime)) + 1;
        for (int index = 0; index < count; ++index)
        {
            frame(draw);
        }
    }

    ImVec2 vertex_center(const ImDrawList& draw_list, int first, int count)
    {
        if (first < 0 || first + count > draw_list.VtxBuffer.Size)
        {
            std::fprintf(stderr, "Handle geometry: first=%d count=%d total=%d scale=%.2f window=%s\n", first, count, draw_list.VtxBuffer.Size, ui::get_context().get_scale(), ImGui::GetCurrentWindow()->Name);
        }
        check(first >= 0 && first + count <= draw_list.VtxBuffer.Size, "Missing rendered handle geometry");
        ImVec2 minimum = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        ImVec2 maximum = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (int index = first; index < first + count; ++index)
        {
            minimum.x = std::min(minimum.x, draw_list.VtxBuffer[index].pos.x);
            minimum.y = std::min(minimum.y, draw_list.VtxBuffer[index].pos.y);
            maximum.x = std::max(maximum.x, draw_list.VtxBuffer[index].pos.x);
            maximum.y = std::max(maximum.y, draw_list.VtxBuffer[index].pos.y);
        }
        return {(minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f};
    }

    int circle_vertices(float radius, bool is_filled)
    {
        ImDrawList draw_list = ImGui::GetDrawListSharedData();
        draw_list._ResetForNewFrame();
        draw_list._SetPixelDensity(ImGui::GetPixelDensity());
        draw_list.PushClipRectFullScreen();
        if (is_filled)
        {
            draw_list.AddCircleFilled({0, 0}, radius, ui::common::accent);
        }
        else
        {
            draw_list.AddCircle({0, 0}, radius, ui::common::text, 0, ui::common::scaled(2));
        }
        return draw_list.VtxBuffer.Size;
    }

    int checkerboard_vertices(ImVec2 minimum, ImVec2 maximum, float cell_size)
    {
        ImDrawList draw_list = ImGui::GetDrawListSharedData();
        draw_list._ResetForNewFrame();
        draw_list._SetPixelDensity(ImGui::GetPixelDensity());
        draw_list.PushClipRectFullScreen();
        for (float y = minimum.y; y < maximum.y; y += cell_size)
        {
            for (float x = minimum.x; x < maximum.x; x += cell_size)
            {
                draw_list.AddRectFilled({x, y}, {std::min(x + cell_size, maximum.x), std::min(y + cell_size, maximum.y)}, ui::common::text);
            }
        }
        return draw_list.VtxBuffer.Size;
    }

    float ease_out_quad(float progress)
    {
        const float remaining = 1 - std::clamp(progress, 0.0f, 1.0f);
        return 1 - remaining * remaining;
    }

    ImRect scrollbar_grab_bounds(ImGuiWindow& window)
    {
        check(window.ScrollbarY && window.ScrollMax.y > 0, "Expected a scrollable window with a vertical scrollbar");
        const ImRect frame_bounds = ImGui::GetWindowScrollbarRect(&window, ImGuiAxis_Y);
        ImRect       bounds       = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (const ImDrawList* draw_list_pointer : {window.DrawList, window.ParentWindow ? window.ParentWindow->DrawList : nullptr})
        {
            if (!draw_list_pointer)
            {
                continue;
            }
            const ImDrawList& draw_list = *draw_list_pointer;
            for (const ImDrawCmd& command : draw_list.CmdBuffer)
            {
                if (command.UserCallback)
                {
                    continue;
                }
                ImRect clip = command.ClipRect;
                clip.ClipWith(frame_bounds);
                for (unsigned int index = command.IdxOffset; index < command.IdxOffset + command.ElemCount; index += 3)
                {
                    const ImDrawVert& a   = draw_list.VtxBuffer[command.VtxOffset + draw_list.IdxBuffer[index]];
                    const ImDrawVert& b   = draw_list.VtxBuffer[command.VtxOffset + draw_list.IdxBuffer[index + 1]];
                    const ImDrawVert& c   = draw_list.VtxBuffer[command.VtxOffset + draw_list.IdxBuffer[index + 2]];
                    const ImU32       rgb = ui::common::scrollbar & ~IM_COL32_A_MASK;
                    if ((a.col & ~IM_COL32_A_MASK) != rgb || (b.col & ~IM_COL32_A_MASK) != rgb || (c.col & ~IM_COL32_A_MASK) != rgb || ((a.col | b.col | c.col) & IM_COL32_A_MASK) == 0)
                    {
                        continue;
                    }
                    const float area     = std::abs((b.pos.x - a.pos.x) * (c.pos.y - a.pos.y) - (b.pos.y - a.pos.y) * (c.pos.x - a.pos.x));
                    ImRect      triangle = {a.pos, a.pos};
                    triangle.Add(b.pos);
                    triangle.Add(c.pos);
                    triangle.ClipWith(clip);
                    if (area > 0.0001f && triangle.GetWidth() > 0 && triangle.GetHeight() > 0)
                    {
                        bounds.Add(triangle);
                    }
                }
            }
        }
        if (bounds.GetWidth() <= 0 || bounds.GetHeight() <= 0)
        {
            std::fprintf(stderr, "Missing scrollbar geometry: window=%s scale=%.2f scroll=%.2f max=%.2f frame=(%.2f,%.2f)-(%.2f,%.2f)\n", window.Name, ui::get_context().get_scale(), window.Scroll.y, window.ScrollMax.y, frame_bounds.Min.x, frame_bounds.Min.y, frame_bounds.Max.x, frame_bounds.Max.y);
        }
        check(bounds.GetWidth() > 0 && bounds.GetHeight() > 0, "Native scrollbar grab has no visible area");
        return bounds;
    }

    void regression_category_scrollbar()
    {
        const ui::context original_host    = ui::get_context();
        ImGuiIO&          io               = ImGui::GetIO();
        const ImVec2      original_display = io.DisplaySize;
        const bool        was_visible      = ui::menu::g_is_visible;
        io.DisplaySize                     = {2560, 1800};
        ui::menu::g_is_visible             = true;
        for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f})
        {
            ui::context host = original_host;
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            ui::category category = {};
            category.m_name       = "Native scrollbar " + std::to_string(scale);
            for (int index = 0; index < 40; ++index)
            {
                category.m_modules.push_back({.m_name = std::to_string(index)});
            }
            ui::menu::category_panel_state state = {};
            state.m_position                     = {20, 80};
            state.m_is_expanded                  = true;
            unsigned int order                   = 0;
            bool         mounting                = true;
            bool         visible                 = true;
            const auto   draw                    = [&]()
            {
                ImGui::PushFont(host.get_font(ui::font_weight::regular), ui::common::scaled(ui::common::body_size));
                ui::menu::render_category_panel(category, state, order, mounting, visible);
                ImGui::PopFont();
            };
            io.AddMousePosEvent(-100, -100);
            frame(draw);
            mounting = false;
            settle(draw, 0.6f);
            ImGuiWindow* window = ImGui::FindWindowByID(state.m_scroll_window_id);
            check(window != nullptr, "Category scroll window is missing");
            const float initial_thumb_y = scrollbar_grab_bounds(*window).Min.y;
            io.AddMousePosEvent(window->Pos.x + ui::common::scaled(10), window->Pos.y + ui::common::scaled(10));
            frame(draw);
            io.AddMouseWheelEvent(0, -1);
            frame(draw);
            check(state.m_is_scroll_animating && state.m_scroll_target > 0, "Category wheel scrolling did not start a tween");
            frame(draw);
            check(window->Scroll.y > 0 && window->Scroll.y < state.m_scroll_target, "Category wheel scrolling jumped instead of animating");
            settle(draw);
            check(std::abs(window->Scroll.y - state.m_scroll_target) <= 1, "Category wheel scrolling did not settle");

            io.AddMouseWheelEvent(0, -1);
            frame(draw);
            const ImRect grab  = scrollbar_grab_bounds(*window);
            const ImRect track = ImGui::GetWindowScrollbarRect(window, ImGuiAxis_Y);
            io.AddMousePosEvent(grab.GetCenter().x, grab.GetCenter().y);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            check(ImGui::GetActiveID() == ImGui::GetWindowScrollbarID(window, ImGuiAxis_Y), "Clicking the category scrollbar did not activate its grab");
            io.AddMousePosEvent(track.GetCenter().x, track.Max.y - ui::common::scaled(2));
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            check(!state.m_is_scroll_animating && window->Scroll.y > window->ScrollMax.y * 0.9f, "Dragging the category scrollbar did not override its wheel tween");
            check(scrollbar_grab_bounds(*window).Min.y > initial_thumb_y, "Category scrollbar grab did not follow the displayed offset");
            io.AddMousePosEvent(-100, -100);
            const float saved_scroll = state.m_scroll;
            state.m_is_expanded      = false;
            settle(draw);
            state.m_is_expanded = true;
            settle(draw, 0.6f);
            check(std::abs(state.m_scroll - saved_scroll) <= 1, "Collapsing a category lost its scroll position");
            visible = false;
            settle(draw);
            visible  = true;
            mounting = true;
            frame(draw);
            mounting = false;
            settle(draw, 0.6f);
            check(std::abs(state.m_scroll - saved_scroll) <= 1, "Remounting a category lost its scroll position");
            scrollbar_grab_bounds(*window);
            category.m_modules.resize(2);
            settle(draw, 0.6f);
            check(!window->ScrollbarY && window->ScrollMax.y == 0 && state.m_scroll == 0, "A shortened category retained a stale scrollbar or scroll offset");
        }
        ui::set_context(original_host);
        ui::common::apply_style();
        io.DisplaySize         = original_display;
        ui::menu::g_is_visible = was_visible;
        frame([]() {});
    }

    void regression_config_scrollbar(const std::filesystem::path& directory)
    {
        const ui::context           original_host = ui::get_context();
        const std::filesystem::path configs       = directory / "native_scrollbar_configs";
        std::filesystem::create_directories(configs);
        for (int index = 0; index < 80; ++index)
        {
            std::ofstream output = std::ofstream(configs / (std::to_string(index) + ".json"));
            output << "{}";
            output.close();
            check(static_cast<bool>(output), "Cannot create scrollbar configuration fixtures");
        }
        ui::config::init(configs);
        ui::menu::init_config_page();
        ImGuiIO&     io               = ImGui::GetIO();
        const ImVec2 original_display = io.DisplaySize;
        const bool   was_visible      = ui::menu::g_is_visible;
        io.DisplaySize                = {2560, 1800};
        ui::menu::g_is_visible        = true;
        for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f})
        {
            ui::context host = original_host;
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            bool       visible = true;
            const auto draw    = [&]()
            {
                ImGui::PushFont(host.get_font(ui::font_weight::regular), ui::common::scaled(ui::common::body_size));
                ui::menu::render_config_page(visible);
                ImGui::PopFont();
            };
            io.AddMousePosEvent(-100, -100);
            settle(draw);
            ImGuiWindow* parent = ImGui::FindWindowByName("##configs");
            ImGuiWindow* list   = nullptr;
            for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
            {
                if (window->ParentWindow == parent && window->LastFrameActive == ImGui::GetFrameCount())
                {
                    list = window;
                }
            }
            check(list != nullptr, "Configuration list window is missing");
            scrollbar_grab_bounds(*list);
            const float before_wheel = list->Scroll.y;
            io.AddMousePosEvent(list->Pos.x + ui::common::scaled(10), list->Pos.y + ui::common::scaled(10));
            frame(draw);
            io.AddMouseWheelEvent(0, -1);
            frame(draw);
            check(list->Scroll.y > before_wheel, "Configuration list did not respond to the mouse wheel");
            const ImRect grab  = scrollbar_grab_bounds(*list);
            const ImRect track = ImGui::GetWindowScrollbarRect(list, ImGuiAxis_Y);
            io.AddMousePosEvent(grab.GetCenter().x, grab.GetCenter().y);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            io.AddMousePosEvent(track.GetCenter().x, track.Max.y - ui::common::scaled(2));
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            check(list->Scroll.y > list->ScrollMax.y * 0.9f, "Configuration scrollbar could not be dragged to the bottom");
            io.AddMousePosEvent(-100, -100);
            const float saved_scroll = list->Scroll.y;
            visible                  = false;
            settle(draw);
            visible = true;
            settle(draw);
            check(std::abs(list->Scroll.y - saved_scroll) <= 1, "Reopening Configs lost its scroll position");
            scrollbar_grab_bounds(*list);
            list->Scroll.y = 0;
        }
        ui::config::init(original_host.get_configs_directory());
        ui::menu::init_config_page();
        ui::set_context(original_host);
        ui::common::apply_style();
        io.DisplaySize         = original_display;
        ui::menu::g_is_visible = was_visible;
        frame([]() {});
    }

    void regression_animation_curves()
    {
        static_assert(ui::common::animation_ease == iam_ease_out_quad);
        ImGuiIO&    io             = ImGui::GetIO();
        const float original_delta = io.DeltaTime;
        for (const int fps : {30, 60, 144})
        {
            io.DeltaTime                   = 1.0f / fps;
            const ImGuiID     id           = static_cast<ImGuiID>(0xE100 + fps);
            const ImGuiID     clip_id      = static_cast<ImGuiID>(0xE500 + fps);
            const ImGuiID     instance_id  = static_cast<ImGuiID>(0xE900 + fps);
            constexpr ImGuiID clip_channel = ui::common::animation_channel_id("curve_regression");
            bool              mounting     = true;
            float             position     = 0;
            float             slide        = 0;
            float             clip         = 0;
            ImU32             color        = 0;
            const auto        draw         = [&]()
            {
                if (mounting)
                {
                    ui::common::reset_animation(id, "position", 0);
                    ui::common::reset_color_animation(id, "color", IM_COL32(0, 0, 0, 255));
                    iam_clip::begin(clip_id).key_float(clip_channel, 0, 0, ui::common::animation_ease).key_float(clip_channel, ui::common::expansion_duration, 1, ui::common::animation_ease).end();
                    iam_play(clip_id, instance_id);
                }
                position = ui::common::animate(id, "position", 1, ui::common::expansion_duration);
                slide    = ui::common::slide_progress(id, true, mounting);
                color    = ui::common::animate_color(id, "color", IM_COL32(255, 255, 255, 255), IM_COL32(0, 0, 0, 255), ui::common::expansion_duration);
                check(iam_get_instance(instance_id).get_float(clip_channel, &clip), "Animation clip did not expose its curve channel");
            };
            frame(draw);
            mounting             = false;
            const double started = ImGui::GetTime();
            for (int index = 0; index < fps / 2; ++index)
            {
                frame(draw);
                const float expected = ease_out_quad(static_cast<float>((ImGui::GetTime() - started) / ui::common::expansion_duration));
                check(std::abs(position - expected) < 0.001f, "Float animation does not follow the global easeOutQuad curve");
                check(std::abs(slide - expected) < 0.001f, "Slide animation does not follow the global easeOutQuad curve");
                check(std::abs(ImGui::ColorConvertU32ToFloat4(color).x - expected) < 0.005f, "Color animation does not follow the global easeOutQuad curve");
                check(std::abs(clip - expected) < 0.001f, "Keyframe animation does not follow the global easeOutQuad curve");
            }
            iam_get_instance(instance_id).destroy();
            bool       is_open = true;
            const auto reverse = [&]()
            {
                slide = ui::common::slide_progress(id, is_open);
            };
            is_open = false;
            frame(reverse);
            const double closing_started = ImGui::GetTime();
            for (int index = 0; index < fps / 10; ++index)
            {
                frame(reverse);
            }
            const float previous = slide;
            is_open              = true;
            frame(reverse);
            const float expected_at_reversal = 1 - ease_out_quad(static_cast<float>((ImGui::GetTime() - closing_started) / ui::common::expansion_duration));
            check(std::abs(slide - expected_at_reversal) < 0.001f && slide <= previous && slide < 1, "Reversing a slide jumped to its destination");
            const float  reversed          = slide;
            const double reversal_started  = ImGui::GetTime();
            const float  reversal_duration = ui::common::expansion_duration * (1 - reversed);
            for (int index = 0; index < fps / 2; ++index)
            {
                const float before = slide;
                frame(reverse);
                const float expected = reversed + (1 - reversed) * ease_out_quad(static_cast<float>((ImGui::GetTime() - reversal_started) / reversal_duration));
                check(std::abs(slide - expected) < 0.001f && slide >= before && slide <= 1, "A reversed slide did not retain the global easeOutQuad curve");
            }
        }
        io.DeltaTime = original_delta;
    }

    void regression_animation_retargeting()
    {
        constexpr ImGuiID id       = 0xEA01;
        float             target   = 1;
        float             position = 0;
        ImVec4            color    = {};
        const auto        draw     = [&]()
        {
            position = ui::common::animate(id, "retarget", target, 0.4f);
            color    = ui::common::animate_color(id, "retarget", {target, target, target, target}, {}, 0.4f);
        };
        frame(draw);
        const double started = ui::common::animation_time();
        settle(draw, 0.1f);
        target = 0;
        frame(draw);
        const float reversed = ease_out_quad(static_cast<float>((ui::common::animation_time() - started) / 0.4f));
        check(std::abs(position - reversed) < 0.001f && std::abs(color.x - reversed) < 0.001f, "Retargeting a float or color animation jumped instead of crossfading");
        const double reversal_started = ui::common::animation_time();
        for (int index = 0; index < 30; ++index)
        {
            frame(draw);
            const float expected = reversed * (1 - ease_out_quad(static_cast<float>((ui::common::animation_time() - reversal_started) / 0.4f)));
            check(std::abs(position - expected) < 0.001f && std::abs(color.x - expected) < 0.001f, "Retargeted float and color curves diverged");
        }
        frame([&]()
        {
            ui::common::reset_animation(id, "retarget", 0.75f);
            ui::common::reset_color_animation(id, "retarget", IM_COL32(51, 102, 153, 204));
            check(ui::common::animate(id, "retarget", 1) == 0.75f, "Reset did not immediately replace the float value");
            check(ui::common::animate(id, "other", 0.25f, 0.2f, 0.25f) == 0.25f, "Channels on the same widget interfered");
            check(ui::common::animate(id + 1, "retarget", 0.5f, 0.2f, 0.5f) == 0.5f, "Widgets using the same channel interfered");
            const ImVec4 reset = ui::common::animate_color(id, "retarget", {1, 1, 1, 1}, {});
            check(std::abs(reset.x - 0.2f) < 0.001f && std::abs(reset.w - 0.8f) < 0.001f, "Reset did not immediately replace the color value");
        });

        const float original_scale = iam_get_global_time_scale();
        iam_set_global_time_scale(0);
        for (int index = 0; index < 30; ++index)
        {
            frame([&]()
            {
                check(ui::common::animate(id, "retarget", 1) == 0.75f, "A paused animation advanced");
            });
        }
        iam_set_global_time_scale(0.5f);
        const double resumed = ui::common::animation_time();
        for (int index = 0; index < 12; ++index)
        {
            frame([&]()
            {
                const float expected = 0.75f + 0.25f * ease_out_quad(static_cast<float>((ui::common::animation_time() - resumed) / 0.2f));
                check(std::abs(ui::common::animate(id, "retarget", 1) - expected) < 0.001f, "UI animation ignored ImAnim's global time scale");
            });
        }
        iam_set_global_time_scale(original_scale);
        for (int index = 0; index < 750; ++index)
        {
            frame([]() {});
        }
        frame([&]()
        {
            check(ui::common::animate(id, "retarget", 0.25f, 0.2f, 0.25f) == 0.25f, "An expired animation resumed stale state");
        });
    }

    void regression_animation_clock()
    {
        ImGuiIO&    io             = ImGui::GetIO();
        const float original_delta = io.DeltaTime;
        const float original_scale = iam_get_global_time_scale();
        ImGuiID     id             = 0xEB00;
        for (const int fps : {30, 60, 144})
        {
            io.DeltaTime = 1.0f / fps;
            for (const float speed : {0.5f, 2.0f})
            {
                ++id;
                iam_set_global_time_scale(speed);
                bool        mounting = true;
                bool        is_open  = true;
                float       slide    = 0;
                float       position = 0;
                ImVec4      color    = {};
                const float duration = ui::common::expansion_duration;
                const auto  draw     = [&]()
                {
                    const float target = is_open ? 1.0f : 0.0f;
                    position           = ui::common::animate(id, "clock", target, duration);
                    color              = ui::common::animate_color(id, "clock", {target, target, target, target}, {}, duration);
                    slide              = ui::common::slide_progress(id, is_open, mounting, duration);
                };
                frame(draw);
                mounting             = false;
                const double started = ui::common::animation_time();
                const int    frames  = std::max(1, static_cast<int>(duration * 0.3f / (io.DeltaTime * speed)));
                for (int index = 0; index < frames; ++index)
                {
                    frame(draw);
                    const float expected = ease_out_quad(static_cast<float>((ui::common::animation_time() - started) / duration));
                    check(std::abs(position - expected) < 0.001f && std::abs(color.x - expected) < 0.001f && std::abs(slide - expected) < 0.001f, "Float, color and slide animations do not share the scaled UI clock");
                }
                iam_set_global_time_scale(0);
                const float paused = slide;
                for (int index = 0; index < fps / 2; ++index)
                {
                    frame(draw);
                    check(slide == paused && std::abs(position - paused) < 0.001f && std::abs(color.x - paused) < 0.001f, "A paused slide advanced while the other UI animations were frozen");
                }
                is_open = false;
                frame(draw);
                check(slide == paused, "Reversing a paused slide changed its displayed position");
                const double reversed_at = ui::common::animation_time();
                iam_set_global_time_scale(speed);
                for (int index = 0; index < static_cast<int>(std::ceil(duration / (io.DeltaTime * speed))) + 2; ++index)
                {
                    frame(draw);
                    const float elapsed        = static_cast<float>(ui::common::animation_time() - reversed_at);
                    const float expected       = paused * (1 - ease_out_quad(elapsed / duration));
                    const float expected_slide = paused * (1 - ease_out_quad(elapsed / (duration * paused)));
                    check(std::abs(position - expected) < 0.001f && std::abs(color.x - expected) < 0.001f && std::abs(slide - expected_slide) < 0.001f, "A resumed or reversed animation ignored the scaled UI clock");
                }
            }
        }
        io.DeltaTime = original_delta;
        iam_set_global_time_scale(original_scale);
    }

    void regression_render_animation_clock()
    {
        for (int index = 0; index < 2; ++index)
        {
            const double before = ui::common::animation_time();
            frame([&]()
            {
                ui::render();
                const double advanced = ui::common::animation_time();
                check(std::abs(advanced - before - ImGui::GetIO().DeltaTime * iam_get_global_time_scale()) < 1e-6, "UI render did not advance its animation clock");
                ui::common::begin_animation_frame();
                check(ui::common::animation_time() == advanced, "UI animation clock advanced twice in one frame");
            }, false);
        }
    }

    void regression_bind_action_timing()
    {
        const ui::context original_host = ui::get_context();
        ui::context       host          = original_host;
        host.set_icon_atlas(ImTextureID_Invalid);
        ui::set_context(host);
        ImGuiIO&                             io             = ImGui::GetIO();
        const float                          original_delta = io.DeltaTime;
        constexpr std::array<const char*, 3> actions        = {"Toggle", "Hold", "Smart"};
        for (const int fps : {30, 60, 144})
        {
            io.DeltaTime          = 1.0f / fps;
            ui::bind_setting bind = ui::bind_setting("");
            bind.m_bound_key      = ImGuiKey_F6;
            int        outgoing   = 0;
            double     started    = ui::common::animation_time() - 0.2;
            bool       restart    = false;
            const auto draw       = [&]()
            {
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({400, 100});
                ImGui::Begin("bind_action_timing", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ImGui::PushFont(ui::get_context().get_font(ui::font_weight::medium), ui::common::scaled(ui::common::body_size));
                const ImVec2 start        = ImGui::GetCursorScreenPos();
                const float  width        = ImGui::GetContentRegionAvail().x;
                const float  action_width = std::max({ui::common::text_width(actions[0]), ui::common::text_width(actions[1]), ui::common::text_width(actions[2])}) + ui::common::scaled(13);
                const ImVec2 action       = {start.x + width - action_width - ui::common::scaled(4), start.y + ui::common::scaled(4)};
                if (restart)
                {
                    started = ui::common::animation_time();
                    restart = false;
                }
                if (!bind.m_is_mounted)
                {
                    started  = ui::common::animation_time() - 0.2;
                    outgoing = static_cast<int>(bind.m_action);
                }
                ui::settings::render_bind(bind);
                bind.m_is_mounted    = true;
                const float elapsed  = static_cast<float>(ui::common::animation_time() - started);
                const float exit     = ease_out_quad(elapsed / 0.1f);
                const float enter    = ease_out_quad((elapsed - 0.1f) / 0.1f);
                ImDrawList  expected = ImGui::GetDrawListSharedData();
                expected._ResetForNewFrame();
                expected._SetPixelDensity(ImGui::GetPixelDensity());
                expected.PushTexture(io.Fonts->TexRef);
                expected.PushClipRect(action, {action.x + action_width, action.y + ui::common::scaled(ui::common::body_size)});
                expected.AddText(ui::get_context().get_font(ui::font_weight::medium), ui::common::scaled(ui::common::body_size), {action.x - ui::common::scaled(5) * exit, action.y}, ui::common::with_alpha(ui::common::text, 1 - exit), actions[outgoing]);
                expected.AddText(ui::get_context().get_font(ui::font_weight::medium), ui::common::scaled(ui::common::body_size), {action.x + ui::common::scaled(5) * (1 - enter), action.y}, ui::common::with_alpha(ui::common::text, enter), actions[static_cast<int>(bind.m_action)]);
                const auto text_vertices = [&](const ImDrawList& list)
                {
                    std::vector<ImDrawVert> result = {};
                    for (const ImDrawVert& vertex : list.VtxBuffer)
                    {
                        if ((vertex.col & ~IM_COL32_A_MASK) == (ui::common::text & ~IM_COL32_A_MASK) && vertex.pos.x >= action.x && vertex.pos.x <= action.x + action_width && vertex.pos.y >= action.y && vertex.pos.y <= action.y + ui::common::scaled(ui::common::body_size))
                        {
                            result.push_back(vertex);
                        }
                    }
                    return result;
                };
                const std::vector<ImDrawVert> actual_vertices   = text_vertices(*ImGui::GetWindowDrawList());
                const std::vector<ImDrawVert> expected_vertices = text_vertices(expected);
                check(actual_vertices.size() == expected_vertices.size(), "BIND timeline did not retain its exit/entry delay");
                for (std::size_t index = 0; index < actual_vertices.size(); ++index)
                {
                    check(actual_vertices[index].col == expected_vertices[index].col && std::abs(actual_vertices[index].pos.x - expected_vertices[index].pos.x) < 0.001f, "BIND timeline changed its easing or text position");
                }
                ImGui::PopFont();
                ImGui::End();
            };
            frame(draw);
            for (const ui::bind_action action : {ui::bind_action::hold, ui::bind_action::smart, ui::bind_action::toggle})
            {
                outgoing      = static_cast<int>(bind.m_action);
                bind.m_action = action;
                restart       = true;
                frame(draw);
                frame(draw);
                if (action == ui::bind_action::hold)
                {
                    for (int index = 0; index < fps / 3; ++index)
                    {
                        frame(draw);
                    }
                }
                if (action == ui::bind_action::smart)
                {
                    settle([]() {}, 0.3f);
                }
                frame(draw);
            }
            bind.m_is_mounted = false;
            frame(draw);
        }
        io.DeltaTime = original_delta;
        ui::set_context(original_host);
    }

    void regression_category_timing()
    {
        for (const int count : {2, 20})
        {
            ui::category category = {};
            category.m_name       = "Animation category " + std::to_string(count);
            for (int index = 0; index < count; ++index)
            {
                category.m_modules.push_back({.m_name = std::to_string(index)});
            }
            ui::menu::category_panel_state state = {};
            state.m_position                     = {20, 20};
            state.m_is_expanded                  = true;
            state.m_content_height               = ui::common::scaled(ui::common::module_height * count);
            unsigned int      z_order            = 0;
            bool              mounting           = true;
            bool              visible            = true;
            const std::string name               = ui::common::window_name("##category_", category.m_name);
            const auto        draw               = [&]()
            {
                ui::menu::render_category_panel(category, state, z_order, mounting, visible);
            };
            frame(draw);
            mounting                  = false;
            const float full_height   = std::min(state.m_content_height, ui::common::scaled(ui::common::max_panel_height));
            const float header_height = ui::common::scaled(ui::common::header_height);
            const auto  check_height  = [&](float expected)
            {
                const ImGuiWindow* window = ImGui::FindWindowByName(name.c_str());
                check(window && std::abs(window->Size.y - header_height - expected) <= 1.1f, "Category height did not follow the expansion/collapse curve");
            };
            const auto check_transition = [&](bool is_open)
            {
                const double started = ImGui::GetTime();
                const int    frames  = static_cast<int>(std::ceil(ui::common::expansion_duration / ImGui::GetIO().DeltaTime)) + 2;
                for (int index = 0; index < frames; ++index)
                {
                    const float progress = ease_out_quad(static_cast<float>((ImGui::GetTime() - started) / ui::common::expansion_duration));
                    check_height(full_height * (is_open ? progress : 1 - progress));
                    frame(draw);
                }
            };
            check_transition(true);
            for (const bool is_open : {false, true})
            {
                state.m_is_expanded = is_open;
                frame(draw);
                check_transition(is_open);
            }
            visible = false;
            frame(draw);
            const double closing_started = ImGui::GetTime();
            frame(draw);
            visible = true;
            frame(draw);
            const float closing_progress = ease_out_quad(static_cast<float>((ImGui::GetTime() - closing_started) / ui::common::expansion_duration));
            check_height(full_height * (1 - closing_progress));
            settle(draw);
            check_height(full_height);

            visible = false;
            frame(draw);
            check_transition(false);
            check(state.m_is_expanded, "Hiding the page changed the category expansion state");
            visible  = true;
            mounting = true;
            frame(draw);
            mounting = false;
            check_transition(true);

            state.m_is_expanded = false;
            settle(draw);
            visible = false;
            settle(draw);
            check_height(0);
            visible  = true;
            mounting = true;
            frame(draw);
            mounting = false;
            settle(draw);
            check_height(0);
        }
    }

    void regression_category_toggle_symmetry()
    {
        const ui::context original_host = ui::get_context();
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = original_host;
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            ui::category category                = {};
            category.m_name                      = "Toggle " + std::to_string(scale);
            ui::menu::category_panel_state state = {};
            state.m_position                     = {20, 20};
            state.m_is_expanded                  = false;
            unsigned int            z_order      = 0;
            bool                    mounting     = true;
            ImVec2                  center       = {};
            std::vector<ImDrawVert> vertices     = {};
            const std::string       name         = ui::common::window_name("##category_", category.m_name);
            const auto              draw         = [&]()
            {
                ui::menu::render_category_panel(category, state, z_order, mounting, true);
                const ImGuiWindow* window = ImGui::FindWindowByName(name.c_str());
                check(window != nullptr, "Toggle symmetry panel was not created");
                center = {std::round(state.m_position.x + ui::common::scaled(ui::common::panel_width - 21)), std::round(state.m_position.y + ui::common::scaled(20))};
                vertices.clear();
                for (const ImDrawVert& vertex : window->DrawList->VtxBuffer)
                {
                    if ((vertex.col & ~IM_COL32_A_MASK) == (ui::common::text & ~IM_COL32_A_MASK) && std::abs(vertex.pos.x - center.x) < ui::common::scaled(9) && std::abs(vertex.pos.y - center.y) < ui::common::scaled(9))
                    {
                        vertices.push_back(vertex);
                    }
                }
            };
            const auto check_symmetry = [&](bool is_plus)
            {
                check(!vertices.empty(), "Category toggle geometry is missing");
                for (const ImDrawVert& vertex : vertices)
                {
                    const ImVec2 opposite = is_plus ? ImVec2(center.x - (vertex.pos.y - center.y), center.y + (vertex.pos.x - center.x)) : ImVec2(2 * center.x - vertex.pos.x, 2 * center.y - vertex.pos.y);
                    check(std::ranges::any_of(vertices, [&](const ImDrawVert& candidate)
                    {
                        return candidate.col == vertex.col && std::abs(candidate.pos.x - opposite.x) < 0.001f && std::abs(candidate.pos.y - opposite.y) < 0.001f;
                    }),
                          "Category toggle strokes are not symmetric around their pixel-aligned center");
                }
            };
            frame(draw);
            mounting = false;
            settle(draw);
            check_symmetry(true);
            for (const bool is_open : {true, false})
            {
                state.m_is_expanded = is_open;
                const int frames    = static_cast<int>(std::ceil(ui::common::expansion_duration / ImGui::GetIO().DeltaTime)) + 2;
                for (int index = 0; index < frames; ++index)
                {
                    frame(draw);
                    check_symmetry(false);
                }
                check_symmetry(!is_open);
            }
        }
        ui::set_context(original_host);
        ui::common::apply_style();
    }

    void regression_slider_text_submission()
    {
        const ui::context original_host = ui::get_context();
        ImGuiIO&          io            = ImGui::GetIO();
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = original_host;
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            for (const bool is_integer : {false, true})
            {
                for (const bool is_range : {false, true})
                {
                    double                 from        = is_integer ? 2 : 0.25;
                    double                 to          = is_integer ? 8 : 0.75;
                    const double           maximum     = is_integer ? 10 : 1;
                    bool                   mounting    = true;
                    int                    focus_input = -1;
                    int                    changes     = 0;
                    ImVec2                 outside     = {};
                    std::array<ImGuiID, 2> input_ids   = {};
                    std::array<ImVec2, 2>  handles     = {};
                    const std::string      name        = "slider_text_submission_" + std::to_string(scale) + (is_integer ? "_int" : "_float") + (is_range ? "_range" : "_single");
                    const auto             draw        = [&]()
                    {
                        ImGui::SetNextWindowPos({20, 20});
                        ImGui::SetNextWindowSize(ui::common::scaled(320, 140));
                        ImGui::Begin(name.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                        const ImVec2 start = ImGui::GetCursorScreenPos();
                        outside            = {start.x + ui::common::scaled(10), start.y + ui::common::scaled(90)};
                        input_ids          = {ImGui::GetID("##from"), ImGui::GetID("##to")};
                        if (focus_input >= 0)
                        {
                            ImGui::SetWindowFocus();
                            ImGui::SetKeyboardFocusHere(focus_input);
                            focus_input = -1;
                        }
                        if (ui::widgets::number_row("Value", from, is_range ? &to : nullptr, 0, maximum, "", is_integer, mounting))
                        {
                            ++changes;
                        }
                        const ImDrawList& draw_list = *ImGui::GetWindowDrawList();
                        const int         vertices  = circle_vertices(ui::common::scaled(6), true);
                        handles[0]                  = vertex_center(draw_list, draw_list.VtxBuffer.Size - vertices * (is_range ? 2 : 1), vertices);
                        if (is_range)
                        {
                            handles[1] = vertex_center(draw_list, draw_list.VtxBuffer.Size - vertices, vertices);
                        }
                        ImGui::End();
                    };
                    const auto press = [&](ImGuiKey key)
                    {
                        io.AddKeyEvent(key, true);
                        frame(draw);
                        io.AddKeyEvent(key, false);
                        frame(draw);
                    };
                    const auto edit = [&](int endpoint, std::string_view text)
                    {
                        settle(draw);
                        const double                previous_from    = from;
                        const double                previous_to      = to;
                        const int                   previous_changes = changes;
                        const std::array<ImVec2, 2> previous_handles = handles;
                        focus_input                                  = endpoint;
                        settle(draw, 0.05f);
                        ImGuiInputTextState* input = ImGui::GetInputTextState(input_ids[endpoint]);
                        check(ImGui::GetActiveID() == input_ids[endpoint] && input != nullptr, "Could not focus a slider numeric input");
                        char expected[32] = {};
                        std::snprintf(expected, sizeof(expected), "%g", endpoint == 0 ? from : to);
                        check(std::string_view(input->GetText()) == expected, "A cancelled or submitted slider draft survived refocusing");
                        io.AddKeyEvent(ImGuiMod_Ctrl, true);
                        press(ImGuiKey_A);
                        io.AddKeyEvent(ImGuiMod_Ctrl, false);
                        frame(draw);
                        press(ImGuiKey_Backspace);
                        input = ImGui::GetInputTextState(input_ids[endpoint]);
                        check(input != nullptr && input->GetText()[0] == '\0', "Could not clear a slider numeric input");
                        std::string draft = {};
                        for (const char character : text)
                        {
                            io.AddInputCharacter(static_cast<unsigned int>(character));
                            frame(draw);
                            draft += character;
                            input  = ImGui::GetInputTextState(input_ids[endpoint]);
                            if (input == nullptr || std::string_view(input->GetText()) != draft)
                            {
                                std::fprintf(stderr, "Slider draft: %s endpoint=%d expected='%s' actual='%s'\n", name.c_str(), endpoint, draft.c_str(), input ? input->GetText() : "<inactive>");
                            }
                            check(input != nullptr && std::string_view(input->GetText()) == draft, "Slider typing did not preserve its input draft");
                            check(from == previous_from && to == previous_to && changes == previous_changes, "Typing an unconfirmed slider value changed the model");
                            for (int handle = 0; handle < (is_range ? 2 : 1); ++handle)
                            {
                                check(std::abs(handles[handle].x - previous_handles[handle].x) < 0.01f, "Typing an unconfirmed slider value moved a handle");
                            }
                        }
                    };
                    frame(draw);
                    mounting = false;
                    for (int endpoint = 0; endpoint < (is_range ? 2 : 1); ++endpoint)
                    {
                        const double previous_from    = from;
                        const double previous_to      = to;
                        const int    previous_changes = changes;
                        edit(endpoint, is_integer ? "6" : "6e-1");
                        press(ImGuiKey_Escape);
                        check(from == previous_from && to == previous_to && changes == previous_changes, "Escape committed a slider draft");
                        edit(endpoint, is_integer ? "6" : "6e-1");
                        click(draw, outside);
                        press(ImGuiKey_Enter);
                        check(from == previous_from && to == previous_to && changes == previous_changes, "Clicking away committed a slider draft");
                        edit(endpoint, is_integer ? "6" : "6e-1");
                        io.AddFocusEvent(false);
                        frame(draw);
                        io.AddFocusEvent(true);
                        frame(draw);
                        press(ImGuiKey_Escape);
                        check(from == previous_from && to == previous_to && changes == previous_changes, "Losing application focus committed a slider draft");
                        edit(endpoint, is_integer ? (endpoint == 0 ? "5" : "7") : (endpoint == 0 ? "5e-1" : "7e-1"));
                        press(ImGuiKey_Enter);
                        const double expected_from = endpoint == 0 ? (is_integer ? 5 : 0.5) : previous_from;
                        const double expected_to   = endpoint == 1 ? (is_integer ? 7 : 0.7) : previous_to;
                        check(std::abs(from - expected_from) < 1e-12 && std::abs(to - expected_to) < 1e-12 && changes == previous_changes + 1, "Enter did not submit exactly one complete slider value");
                    }
                    const double previous_from    = from;
                    const double previous_to      = to;
                    const int    previous_changes = changes;
                    for (const std::string_view invalid : {"", "invalid"})
                    {
                        edit(0, invalid);
                        press(ImGuiKey_Enter);
                        check(from == previous_from && to == previous_to && changes == previous_changes, "An empty or invalid slider submission changed the model");
                    }
                    edit(0, is_integer ? "999" : "5");
                    press(ImGuiKey_Enter);
                    check(from == maximum && (!is_range || to == maximum), "Slider submission lost its clamping or range ordering");
                    io.AddMousePosEvent(-100, -100);
                }
            }
        }
        ui::set_context(original_host);
        ui::common::apply_style();
    }

    void regression_slider_smoothing()
    {
        ImGuiIO& io = ImGui::GetIO();
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = ui::get_context();
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            for (const bool is_range : {false, true})
            {
                double                from       = 20;
                double                to         = 80;
                bool                  mounting   = true;
                float                 track_left = 0;
                std::array<ImVec2, 2> handles    = {};
                float                 length     = 0;
                const std::string     name       = "smooth_slider_" + std::to_string(scale) + (is_range ? "_range" : "_single");
                const auto            draw       = [&]()
                {
                    ImGui::SetNextWindowPos({20, 20});
                    ImGui::SetNextWindowSize({ui::common::scaled(320), ui::common::scaled(140)});
                    ImGui::Begin(name.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                    ui::widgets::number_row("Value", from, is_range ? &to : nullptr, 0, 100, "", false, mounting);
                    const float handle_radius   = ui::common::scaled(6);
                    track_left                  = ImGui::GetItemRectMin().x + handle_radius;
                    length                      = ImGui::GetItemRectSize().x - 2 * handle_radius;
                    const ImDrawList& draw_list = *ImGui::GetWindowDrawList();
                    const int         vertices  = circle_vertices(handle_radius, true);
                    handles[is_range ? 1 : 0]   = vertex_center(draw_list, draw_list.VtxBuffer.Size - vertices, vertices);
                    if (is_range)
                    {
                        handles[0] = vertex_center(draw_list, draw_list.VtxBuffer.Size - vertices * 2, vertices);
                    }
                    ImGui::End();
                };
                frame(draw);
                mounting = false;
                frame(draw);
                const ImVec2 original = handles[0];
                io.AddMousePosEvent(original.x, original.y);
                frame(draw);
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
                frame(draw);
                io.AddMousePosEvent(original.x + length * 0.35f, original.y);
                frame(draw);
                check(from > 50 && from <= to, "Dragging a slider did not update its target value immediately");
                const float target_x = track_left + length * static_cast<float>(from / 100);
                check(handles[0].x < target_x - ui::common::scaled(5), "Dragging bypassed slider smoothing");
                frame(draw);
                check(handles[0].x > original.x && handles[0].x < target_x, "A dragged handle did not move smoothly toward its target");
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                frame(draw);
                settle(draw, 0.2f);
                check(std::abs(handles[0].x - target_x) < 0.1f, "A released slider failed to settle exactly");
                click(draw, {track_left + length * 0.1f, handles[0].y});
                check(from < 20 && handles[0].x > track_left + length * 0.15f, "Track clicking did not retain smooth handle motion");
                io.AddMousePosEvent(handles[0].x, handles[0].y);
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
                frame(draw);
                io.AddMousePosEvent(handles[0].x + length * 0.05f, handles[0].y);
                frame(draw);
                check(from > 15 && from <= to, "A moving slider handle could not be re-grabbed");
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                frame(draw);
                if (is_range)
                {
                    settle(draw, 0.2f);
                    io.AddMousePosEvent(handles[1].x, handles[1].y);
                    frame(draw);
                    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
                    frame(draw);
                    io.AddMousePosEvent(track_left - length, handles[1].y);
                    frame(draw);
                    check(to == from && handles[1].x > handles[0].x, "The upper range handle crossed its lower bound or lost smoothing");
                    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                    frame(draw);
                }
                io.AddMousePosEvent(-100, -100);
            }
        }
        ui::context host = ui::get_context();
        host.set_scale(1);
        ui::set_context(host);
        ui::common::apply_style();
    }

    void regression_color_smoothing()
    {
        ImGuiIO& io = ImGui::GetIO();
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = ui::get_context();
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            ui::color_setting color             = ui::color_setting("Smooth color");
            color.m_is_expanded                 = true;
            color.m_value                       = 0xFFFF0000;
            std::array<ImVec2, 3> rings         = {};
            ImVec2                start         = {};
            bool                  is_clipped    = false;
            float                 palette_width = 0;
            const float           height        = ui::common::scaled(ui::common::body_size * 8);
            const float           bar_width     = ui::common::scaled(8);
            const float           gap           = ui::common::scaled(ui::common::body_size * 0.75f);
            const std::string     name          = "smooth_color_" + std::to_string(scale);
            const auto            draw          = [&]()
            {
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({ui::common::scaled(320), ui::common::scaled(200)});
                ImGui::Begin(name.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ImGuiWindow* parent = ImGui::GetCurrentWindow();
                if (is_clipped)
                {
                    ImGui::PushClipRect({-100, -100}, {-50, -50}, true);
                }
                ui::settings::render_color(color);
                color.m_is_mounted = true;
                if (is_clipped)
                {
                    ImGui::PopClipRect();
                    ImGui::End();
                    return;
                }
                const ImGuiWindow* picker = nullptr;
                for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
                {
                    if (window->ParentWindow == parent && window->LastFrameActive == ImGui::GetFrameCount())
                    {
                        picker = window;
                    }
                }
                check(picker != nullptr, "Expanded color picker was not rendered");
                start                              = {picker->Pos.x, picker->Pos.y + ui::common::scaled(8)};
                palette_width                      = picker->Size.x - 2 * (bar_width + gap);
                const ImDrawList& draw_list        = *picker->DrawList;
                const int         outline          = circle_vertices(ui::common::scaled(8), false);
                const int         fill             = circle_vertices(ui::common::scaled(7), true);
                const ImVec2      alpha_start      = {start.x + palette_width + 2 * gap + bar_width, start.y};
                const int         checker_vertices = checkerboard_vertices(alpha_start, {alpha_start.x + bar_width, alpha_start.y + height}, bar_width * 0.5f);
                const int         alpha_outline    = draw_list.VtxBuffer.Size - outline;
                const int         hue_outline      = alpha_outline - fill - 4 - checker_vertices - outline;
                const int         palette_outline  = hue_outline - fill - 6 * 4 - outline;
                rings[0]                           = vertex_center(draw_list, palette_outline, outline);
                rings[1]                           = vertex_center(draw_list, hue_outline, outline);
                rings[2]                           = vertex_center(draw_list, alpha_outline, outline);
                ImGui::End();
            };
            frame(draw);
            settle(draw);
            const ImVec2 original = rings[0];
            io.AddMousePosEvent(start.x + palette_width * 0.25f, start.y + height * 0.65f);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            check(color.m_value != 0xFFFF0000 && rings[0].x > start.x + palette_width * 0.5f, "Clicking the color palette jumped its ring or delayed the actual value");
            frame(draw);
            check(rings[0].x < original.x && rings[0].x > start.x + palette_width * 0.25f, "Color palette clicks did not produce an intermediate ring position");
            const ImVec2 palette_target = {std::floor(start.x + palette_width * 0.75f), std::floor(start.y + height * 0.2f)};
            io.AddMousePosEvent(palette_target.x, palette_target.y);
            frame(draw);
            check(std::abs(rings[0].x - start.x - palette_width * 0.75f) > 1, "Dragging the color ring bypassed smoothing");
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            settle(draw, 0.2f);
            check(std::abs(rings[0].x - palette_target.x) < 0.5f && std::abs(rings[0].y - palette_target.y) < 0.5f, "Color palette ring did not settle at the requested position");

            const float hue_x = start.x + palette_width + gap + bar_width * 0.5f;
            io.AddMousePosEvent(hue_x, start.y + height * 0.6f);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            check(rings[1].y < start.y + height * 0.3f, "A hue track click jumped to its destination");
            frame(draw);
            check(rings[1].y > start.y && rings[1].y < start.y + height * 0.6f, "A hue track click did not animate");
            io.AddMousePosEvent(hue_x, start.y + height * 0.9f);
            frame(draw);
            check(rings[1].y < start.y + height * 0.9f - 1, "Dragging the hue track bypassed smoothing");
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            settle(draw, 0.2f);
            check(std::abs(rings[1].y - std::floor(start.y + height * 0.9f)) < 0.5f, "Hue position did not settle or wrapped across the track");

            const float alpha_x = hue_x + bar_width + gap;
            io.AddMousePosEvent(alpha_x, start.y + height * 0.3f);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            check((color.m_value >> 24) >= 75 && (color.m_value >> 24) <= 77 && rings[2].y > start.y + height * 0.5f, "Opacity clicking bypassed smoothing or delayed the actual alpha value");
            frame(draw);
            check(rings[2].y < start.y + height && rings[2].y > start.y + height * 0.3f, "Opacity clicking did not animate");
            io.AddMousePosEvent(alpha_x, start.y + height * 0.7f);
            frame(draw);
            check(std::abs(rings[2].y - start.y - height * 0.7f) > 1, "Dragging the opacity track bypassed smoothing");
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            settle(draw, 0.2f);
            check(std::abs(rings[2].y - start.y - height * 0.7f) < 0.5f, "Opacity position failed to settle");

            color.m_value = 0x8000FF00;
            frame(draw);
            check(color.m_value == 0x8000FF00 && std::abs(rings[1].y - start.y - height / 3) < 0.5f && std::abs(rings[2].y - start.y - height * (128.0f / 255)) < 0.5f, "An external color update resumed stale ring animations or was overwritten");
            io.AddMousePosEvent(hue_x, start.y + height * 0.8f);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            const ImVec4 rgba = ImGui::ColorConvertU32ToFloat4(ui::common::argb_to_imgui_color(color.m_value));
            float        hue = 0, saturation = 0, brightness = 0;
            ImGui::ColorConvertRGBtoHSV(rgba.x, rgba.y, rgba.z, hue, saturation, brightness);
            color.m_is_mounted = false;
            is_clipped         = true;
            frame(draw);
            is_clipped = false;
            frame(draw);
            check(std::abs(rings[1].y - start.y - height * hue) < 0.5f, "A clipped remount retained the old picker animation");
            color.m_value = 0x8000FF00;
            frame(draw);
            io.AddFocusEvent(false);
            io.AddMousePosEvent(start.x, start.y + height);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            check(color.m_value == 0x8000FF00, "An unfocused color picker changed its value");
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            io.AddFocusEvent(true);
            io.AddMousePosEvent(-100, -100);
            frame(draw);
        }
        ui::context host = ui::get_context();
        host.set_scale(1);
        ui::set_context(host);
        ui::common::apply_style();
    }

    void regression_button()
    {
        const std::shared_ptr<ui::button_setting> button = demo_setting<ui::button_setting>("Aimbot", "Button", "Trigger");
        const std::shared_ptr<ui::label_setting>  label  = demo_setting<ui::label_setting>("Aimbot", "Button", "TriggerCount");
        check(label->m_text_provider() == "Triggered: 0", "Button counter did not start at zero");
        bool       is_visible  = true;
        bool       is_disabled = false;
        ImVec2     position    = {};
        const auto draw        = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({300, 120});
            ImGui::Begin("button_setting", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            const ImVec2 start = ImGui::GetCursorScreenPos();
            position           = {start.x + ImGui::GetContentRegionAvail().x * 0.5f, start.y + ui::common::scaled(19)};
            ImGui::BeginDisabled(is_disabled);
            ui::settings::render_settings({button, label}, is_visible);
            ImGui::EndDisabled();
            ImGui::End();
        };
        settle(draw);
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(position.x, position.y);
        frame(draw);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        settle(draw);
        check(label->m_text_provider() == "Triggered: 0", "Button fired before release or repeated while held");
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame(draw);
        settle(draw);
        check(label->m_text_provider() == "Triggered: 1", "Button did not fire exactly once");
        click(draw, position);
        check(label->m_text_provider() == "Triggered: 2", "Button could not be triggered again");

        is_disabled = true;
        click(draw, position);
        is_disabled = false;
        is_visible  = false;
        settle(draw);
        click(draw, position);
        check(label->m_text_provider() == "Triggered: 2", "Disabled or hidden button fired");
        is_visible = true;
        settle(draw);

        const std::string     snapshot = ui::config::encode_snapshot();
        const nlohmann::json  document = nlohmann::json::parse(snapshot);
        const nlohmann::json& settings = document.at("categories").at("Aimbot").at("modules").at("Button").at("settings");
        check(!settings.contains("Trigger"), "Button action was persisted");
        check(!settings.contains("TriggerCount"), "Label text was persisted");
        std::istringstream input = std::istringstream(snapshot);
        ui::config::decode_snapshot(input);
        check(label->m_text_provider() == "Triggered: 2", "Loading settings triggered a button action");
        click(draw, position);
        check(label->m_text_provider() == "Triggered: 3", "Loading settings replaced the button callback");

        std::function<void()> callback = std::move(button->m_callback);
        int                   calls    = 0;
        button->m_callback             = [&calls]()
        {
            ++calls;
            throw std::runtime_error("expected button failure");
        };
        click(draw, position);
        settle(draw);
        check(calls == 1, "Throwing button callback escaped or repeated");
        button->m_callback = {};
        click(draw, position);
        button->m_callback = std::move(callback);
        ui::settings::unmount_settings({button});
    }

    void regression_module_button()
    {
        for (const ui::setting_type parent_type : {ui::setting_type::button, ui::setting_type::configurable, ui::setting_type::choice, ui::setting_type::togglable})
        {
            int                                       calls  = 0;
            const std::shared_ptr<ui::button_setting> button = std::make_shared<ui::button_setting>("Trigger");
            button->m_callback                               = [&calls]()
            {
                ++calls;
            };
            const std::shared_ptr<ui::boolean_setting> editable        = std::make_shared<ui::boolean_setting>("Editable");
            ui::setting_list                           values          = {button, editable};
            float                                      ancestor_height = 0;
            switch (parent_type)
            {
                case ui::setting_type::configurable:
                {
                    const std::shared_ptr<ui::configurable_setting> group = std::make_shared<ui::configurable_setting>("Group");
                    group->m_is_expanded                                  = true;
                    group->m_settings                                     = std::move(values);
                    values                                                = {group};
                    ancestor_height                                       = 7 + ui::common::setting_height + 10;
                    break;
                }
                case ui::setting_type::choice:
                {
                    const std::shared_ptr<ui::choice_setting> mode = std::make_shared<ui::choice_setting>("Choice");
                    mode->m_is_expanded                            = true;
                    mode->m_active                                 = "Active";
                    mode->m_modes                                  = {
                        {"Active", std::move(values)}
                    };
                    values          = {mode};
                    ancestor_height = 7 + 24 + 10;
                    break;
                }
                case ui::setting_type::togglable:
                {
                    const std::shared_ptr<ui::boolean_setting> enabled = std::make_shared<ui::boolean_setting>("Enabled");
                    enabled->m_value                                   = true;
                    values.insert(values.begin(), enabled);
                    const std::shared_ptr<ui::togglable_setting> group = std::make_shared<ui::togglable_setting>("Togglable");
                    group->m_is_expanded                               = true;
                    group->m_settings                                  = std::move(values);
                    values                                             = {group};
                    ancestor_height                                    = 7 + ui::common::setting_height + 10;
                    break;
                }
                default: break;
            }
            ui::module fixture                      = {};
            fixture.m_name                          = "Parent";
            fixture.m_is_expanded                   = true;
            fixture.m_settings                      = std::move(values);
            ui::category                   category = {"Button activation " + std::to_string(static_cast<unsigned int>(parent_type)), ui::icon_id::icon_misc, {std::move(fixture)}};
            ui::module&                    module   = category.m_modules.front();
            ui::menu::category_panel_state state    = {};
            state.m_position                        = {20, 20};
            state.m_is_expanded                     = true;
            state.m_content_height                  = ui::common::scaled(ui::common::module_height);
            unsigned int z_order                    = 0;
            bool         mounting                   = true;
            const auto   draw                       = [&]()
            {
                ui::menu::render_category_panel(category, state, z_order, mounting, true);
            };
            frame(draw);
            mounting = false;
            settle(draw);
            check(button->m_is_mounted, "Module button was not rendered");
            const ImGuiWindow* window = ImGui::FindWindowByID(state.m_scroll_window_id);
            check(window && window->Active, "Module button panel was not rendered");
            const float  settings_y        = window->DC.CursorStartPos.y + ui::common::scaled(ui::common::module_height + ancestor_height);
            const float  center_x          = window->Pos.x + ui::common::scaled(ui::common::panel_width * 0.5f);
            const ImVec2 button_position   = {center_x, settings_y + ui::common::scaled(19)};
            const ImVec2 editable_position = {center_x, settings_y + ui::common::scaled(38 + 7 + ui::common::setting_height * 0.5f)};
            const ImVec2 module_position   = {state.m_position.x + ui::common::scaled(20), state.m_position.y + ui::common::scaled(ui::common::header_height + ui::common::module_height * 0.5f)};
            click(draw, button_position);
            check(calls == 0, "Button fired while its parent module was disabled");
            click(draw, editable_position);
            check(editable->m_value && !module.m_is_enabled, "Disabled module prevented editing an ordinary setting");
            click(draw, module_position);
            check(module.m_is_enabled, "Module could not be enabled from its row");
            click(draw, button_position);
            check(calls == 1, "Enabled module button did not fire exactly once");

            int      expected_calls = 1;
            ImGuiIO& io             = ImGui::GetIO();
            for (const bool reenable_before_release : {false, true})
            {
                io.AddMousePosEvent(button_position.x, button_position.y);
                frame(draw);
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
                frame(draw);
                ui::set_module_enabled(module, false);
                frame(draw);
                if (reenable_before_release)
                {
                    ui::set_module_enabled(module, true);
                    frame(draw);
                }
                io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
                frame(draw);
                check(calls == expected_calls, "Disabling a module did not cancel its pending button click");
                ui::set_module_enabled(module, true);
                frame(draw);
                click(draw, button_position);
                ++expected_calls;
                check(calls == expected_calls, "Re-enabling the module did not restore its button");
            }
            ui::set_module_enabled(module, false);
            frame(draw);
            io.AddMousePosEvent(button_position.x, button_position.y);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(draw);
            ui::set_module_enabled(module, true);
            frame(draw);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(draw);
            check(calls == expected_calls, "Enabling a module completed a click begun while disabled");
            ui::set_module_enabled(module, false);
            frame(draw);
            ui::settings::unmount_settings(module.m_settings);
        }
    }

    void regression_demo_catalog()
    {
        std::array<bool, static_cast<std::size_t>(ui::setting_type::vector3_f) + 1> covered = {};
        const std::function<void(const ui::setting_list&)>                          visit   = [&](const ui::setting_list& settings)
        {
            for (const std::shared_ptr<ui::setting>& value : settings)
            {
                covered[static_cast<std::size_t>(value->m_type)] = true;
                switch (value->m_type)
                {
                    case ui::setting_type::configurable: visit(static_cast<const ui::configurable_setting&>(*value).m_settings); break;
                    case ui::setting_type::togglable:    visit(static_cast<const ui::togglable_setting&>(*value).m_settings); break;
                    case ui::setting_type::choice:
                        for (const ui::choice_setting::mode& mode : static_cast<const ui::choice_setting&>(*value).m_modes)
                        {
                            visit(mode.m_settings);
                        }
                        break;
                    default: break;
                }
            }
        };
        std::vector<std::string> names = {};
        for (const ui::category& category : ui::g_categories)
        {
            names.push_back(category.m_name);
            for (const ui::module& module : category.m_modules)
            {
                check(module.m_name != "Controls", "Demo retained the removed Controls module");
                visit(module.m_settings);
            }
        }
        check(std::ranges::all_of(covered, [](bool value)
        {
            return value;
        }),
              "Demo no longer covers every setting type");
        check(std::ranges::find(names, "Empty") == names.end(), "Demo retained the removed Empty category");
        check(std::ranges::find(names, "Demo") == names.end(), "Standalone Demo category was not removed");
        check(std::ranges::find(names, "Demo Dynamic") == names.end(), "Demo retained the removed dynamic category");
        const ui::category& aimbot = ui::g_categories.front();
        check(aimbot.m_name == "Aimbot" && aimbot.m_modules.size() >= 2 && aimbot.m_modules[0].m_name == "Label" && aimbot.m_modules[1].m_name == "Button", "Aimbot does not start with Label followed by Button");
        check(demo_setting<ui::choose_setting>("Player", "Choose", "NoOptions")->m_choices.empty(), "Empty Choose example is not empty");
        check(demo_setting<ui::choice_setting>("Player", "Choice", "NoModes")->m_modes.empty(), "Empty Choice example is not empty");
        check(demo_setting<ui::multi_choose_setting>("Player", "MultiChoose", "NoChoices")->m_choices.empty(), "Empty MultiChoose example is not empty");
        check(demo_module("Misc", "Bind").m_show_expand_control == true, "Bind demo does not explicitly show its arrow");
        check(std::ranges::none_of(demo_module("Render", "Togglable").m_settings, [](const std::shared_ptr<ui::setting>& value)
        {
            return value->m_name == "CustomHeader";
        }),
              "Togglable retained the removed custom-header demo");
        check(demo_setting<ui::configurable_setting>("Render", "Configurable", "EmptyGroup")->m_settings.empty(), "Empty group example is not empty");
        const std::shared_ptr<ui::configurable_setting> always = demo_setting<ui::configurable_setting>("Render", "Configurable", "AlwaysExpanded");
        check(always->m_hide_expand_control, "Always-expanded group does not hide its arrow");
        always->m_is_expanded  = false;
        ImVec2     heading     = {};
        const auto draw_always = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({320, 200});
            ImGui::Begin("demo_always_expanded", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            const ImVec2 start = ImGui::GetCursorScreenPos();
            heading            = {start.x + 10, start.y + ui::common::scaled(7 + ui::common::setting_height * 0.5f)};
            ui::settings::render_settings({always});
            check(always->m_is_expanded, "Always-expanded group collapsed during submission");
            ImGui::End();
        };
        settle(draw_always);
        click(draw_always, heading);
        click(draw_always, heading, ImGuiMouseButton_Right);

        const std::shared_ptr<ui::choice_setting> choice = demo_setting<ui::choice_setting>("Player", "Choice", "Mode");
        choice->m_is_expanded                            = true;
        const auto draw_choice                           = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({320, 400});
            ImGui::Begin("choice_lifecycle", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            ui::settings::render_settings({choice});
            ImGui::End();
        };
        settle(draw_choice);
        for (const char* active : {"Nested", "Basic", "Empty"})
        {
            choice->m_active = active;
            frame(draw_choice);
        }
        settle(draw_choice);
        for (const ui::choice_setting::mode& mode : choice->m_modes)
        {
            check(std::ranges::none_of(mode.m_settings, [](const std::shared_ptr<ui::setting>& value)
            {
                return value->m_is_mounted;
            }),
                  "Rapid Choice changes retained an inactive mode");
        }
        choice->m_active = "Basic";
        settle(draw_choice);
        check(choice->m_modes.front().m_settings.front()->m_is_mounted, "Choice did not remount its active mode");
        ui::settings::unmount_settings({choice});
        choice->m_is_expanded = false;
    }

    void regression_setting_names()
    {
        using json = nlohmann::json;

        struct named_setting
        {
            const char* m_category = "";
            const char* m_module   = "";
            const char* m_setting  = "";
            const char* m_type     = "";
        };

        const std::array<named_setting, 16> names = {
            {{"Aimbot", "Boolean", "InitiallyOff", "boolean"},
             {"Aimbot", "Slider Float", "UnitInterval", "float"},
             {"Aimbot", "Slider Int", "Positive", "int"},
             {"Aimbot", "Range Float", "Interval", "float_range"},
             {"Aimbot", "Range Int", "Interval", "int_range"},
             {"Misc", "Text", "Empty", "text"},
             {"Misc", "Bind", "Bind", "bind"},
             {"Misc", "Key", "TriggerKey", "key"},
             {"Player", "Choose", "Options", "choose"},
             {"Player", "MultiChoose", "Required", "multi_choose"},
             {"Player", "Choice", "Mode", "choice"},
             {"Render", "Color", "Opaque", "color"},
             {"Render", "Configurable", "NestedGroup", "configurable"},
             {"Render", "Togglable", "EnabledGroup", "togglable"},
             {"World", "VECTOR2_F", "Precision", "vector2_f"},
             {"World", "VECTOR3_F", "Precision", "vector3_f"}}
        };
        const std::string snapshot = ui::config::encode_snapshot();
        const json        document = json::parse(snapshot);
        for (const named_setting& name : names)
        {
            check(document.at("categories").at(name.m_category).at("modules").at(name.m_module).at("settings").at(name.m_setting).at("type") == name.m_type, "Setting type tag does not match its upstream name");
        }
        check(document.at("categories").at("Aimbot").at("modules").contains("Range Int"), "IntRange demo retained its old Int spelling");

        json expected                                                                              = document;
        expected["categories"]["Aimbot"]["modules"]["Slider Int"]["settings"]["Positive"]["value"] = 37;
        expected["categories"]["Aimbot"]["modules"]["Range Int"]["settings"]["Interval"]["value"]  = {
            {"from", 3},
            {  "to", 7}
        };
        expected["categories"]["Render"]["modules"]["Togglable"]["settings"]["EnabledGroup"]["settings"]["Enabled"]["value"] = false;
        expected["categories"]["World"]["modules"]["VECTOR2_F"]["settings"]["Precision"]["value"]["x"]                       = 0.125;
        expected["categories"]["World"]["modules"]["VECTOR3_F"]["settings"]["Precision"]["value"]                            = {
            {"x", 42.125},
            {"y",    -45},
            {"z",  0.375}
        };
        std::istringstream current_input = std::istringstream(expected.dump());
        ui::config::decode_snapshot(current_input);
        check(json::parse(ui::config::encode_snapshot()) == expected, "Renamed settings did not load with their canonical type tags");
        json  old_names                                               = expected;
        json& modules                                                 = old_names["categories"]["Aimbot"]["modules"];
        modules["Slider Integer"]                                     = modules.at("Slider Int");
        modules.at("Slider Integer")["settings"]["Positive"]["value"] = 99;
        modules.erase("Slider Int");
        std::istringstream old_names_input = std::istringstream(old_names.dump());
        ui::config::decode_snapshot(old_names_input);
        check(json::parse(ui::config::encode_snapshot()) == expected, "An old module name changed the current module value");

        {
            json malformed                                                                             = expected;
            malformed["categories"]["Aimbot"]["modules"]["Slider Int"]["settings"]["Positive"]["type"] = "integer";
            std::istringstream bad_input                                                               = std::istringstream(malformed.dump());
            rejects([&]()
            {
                ui::config::decode_snapshot(bad_input);
            });
            check(json::parse(ui::config::encode_snapshot()) == expected, "The old integer type tag partially changed settings");
        }

        for (const char* type : {"vector2f", "vector3_i", "vector3_d", "vector3i", "vector3d", "unknown"})
        {
            json malformed                                                                              = expected;
            malformed["categories"]["Aimbot"]["modules"]["Slider Int"]["settings"]["Positive"]["value"] = 99;
            json&       world_modules                                                                   = malformed["categories"]["World"]["modules"];
            const char* module                                                                          = std::string_view(type) == "vector2f" ? "VECTOR2_F" : "VECTOR3_F";
            world_modules[module]["settings"]["Precision"]["type"]                                      = type;
            std::istringstream bad_input                                                                = std::istringstream(malformed.dump());
            rejects([&]()
            {
                ui::config::decode_snapshot(bad_input);
            });
            check(json::parse(ui::config::encode_snapshot()) == expected, "Invalid type tag partially changed settings");
        }
        std::istringstream restore_input = std::istringstream(snapshot);
        ui::config::decode_snapshot(restore_input);
        check(ui::config::encode_snapshot() == snapshot, "Setting name regressions did not restore the original values");
    }

    void regression_dynamic_catalog()
    {
        std::vector<ui::category> original = std::move(ui::g_categories);
        ui::g_categories                   = {
            { "Catalog first", ui::icon_id::icon_misc, {}},
            {"Catalog second", ui::icon_id::icon_misc, {}}
        };
        ui::validate_catalog();
        frame(ui::render);
        const std::string  panel_name = ui::common::window_name("##category_", "Catalog first");
        const ImGuiWindow* panel      = ImGui::FindWindowByName(panel_name.c_str());
        check(panel && panel->Active, "Catalog test panel was not created");
        const ImVec2 saved_position = panel->Pos;

        const std::shared_ptr<ui::text_setting> text     = std::make_shared<ui::text_setting>("Text");
        ui::module                              stateful = {};
        stateful.m_name                                  = "Stateful";
        stateful.m_settings                              = {text};
        ui::category detached                            = {"Catalog dynamic", ui::icon_id::icon_misc, {std::move(stateful)}};
        ui::g_categories.push_back(std::move(detached));
        ui::validate_catalog();
        frame(ui::render);
        const std::string  dynamic_name = ui::common::window_name("##category_", "Catalog dynamic");
        const ImGuiWindow* dynamic      = ImGui::FindWindowByName(dynamic_name.c_str());
        check(dynamic && dynamic->Active, "Appended category panel was not created");
        text->m_value = "Preserved dynamic value";

        std::ranges::reverse(ui::g_categories);
        ui::validate_catalog();
        frame(ui::render);
        check(ui::g_categories.front().m_name == "Catalog dynamic" && ui::g_categories.back().m_name == "Catalog first", "Category reorder did not apply");
        panel = ImGui::FindWindowByName(panel_name.c_str());
        check(panel && panel->Pos.x == saved_position.x && panel->Pos.y == saved_position.y, "Reordering changed an existing panel position");

        detached = std::move(ui::g_categories.front());
        ui::g_categories.erase(ui::g_categories.begin());
        ui::validate_catalog();
        frame(ui::render);
        dynamic = ImGui::FindWindowByName(dynamic_name.c_str());
        check(ui::g_categories.size() == 2 && dynamic && !dynamic->Active, "Removed category panel remained active");
        ui::g_categories.insert(ui::g_categories.begin(), std::move(detached));
        ui::validate_catalog();
        frame(ui::render);
        dynamic = ImGui::FindWindowByName(dynamic_name.c_str());
        check(dynamic && dynamic->Active && ui::g_categories.front().m_name == "Catalog dynamic", "Re-added category panel was not restored");
        check(ui::g_categories.front().m_modules.front().m_settings.front() == text && text->m_value == "Preserved dynamic value", "Re-adding the category lost its setting identity or values");

        detached = std::move(ui::g_categories.front());
        ui::g_categories.erase(ui::g_categories.begin());
        std::ranges::reverse(ui::g_categories);
        ui::validate_catalog();
        frame(ui::render);
        check(ui::g_categories.size() == 2 && ui::g_categories.front().m_name == "Catalog first" && ui::g_categories.back().m_name == "Catalog second", "Restoring category order changed the original catalog");
        ui::g_categories = std::move(original);
        ui::validate_catalog();
        frame(ui::render);
    }

    void regression_module_expand_controls()
    {
        for (const bool is_bind : {true, false})
        {
            for (const bool use_override : {true, false})
            {
                ui::module fixture = {};
                fixture.m_name     = is_bind ? "Bind only" : "With options";
                if (!is_bind)
                {
                    fixture.m_settings.push_back(std::make_shared<ui::boolean_setting>("Flag"));
                }
                fixture.m_settings.push_back(std::make_shared<ui::bind_setting>("Bind"));
                if (use_override)
                {
                    fixture.m_show_expand_control = is_bind;
                }
                ui::category category                              = {};
                category.m_name                                    = "Arrow " + fixture.m_name + (use_override ? " override" : " automatic");
                category.m_modules                                 = {std::move(fixture)};
                ui::module&                    module              = category.m_modules.front();
                const bool                     show_expand_control = use_override ? is_bind : !is_bind;
                ui::menu::category_panel_state state               = {};
                state.m_position                                   = {20, 20};
                state.m_is_expanded                                = true;
                state.m_content_height                             = ui::common::scaled(ui::common::module_height);
                unsigned int z_order                               = 0;
                bool         mounting                              = true;
                const auto   draw                                  = [&]()
                {
                    ui::menu::render_category_panel(category, state, z_order, mounting, true);
                };
                frame(draw);
                mounting = false;
                settle(draw);
                const float row_y = state.m_position.y + ui::common::scaled(ui::common::header_height + ui::common::module_height * 0.5f);
                click(draw, {state.m_position.x + ui::common::scaled(ui::common::panel_width - 20), row_y});
                check(module.m_is_expanded == show_expand_control, "Module arrow visibility did not control the trailing click region");
                check(module.m_is_enabled == !show_expand_control, "Module arrow and name click regions were not separated");
                const bool was_expanded = module.m_is_expanded;
                const bool was_enabled  = module.m_is_enabled;
                click(draw, {state.m_position.x + ui::common::scaled(10), row_y}, ImGuiMouseButton_Right);
                check(module.m_is_expanded != was_expanded && module.m_is_enabled == was_enabled, "Module right-click expansion depended on arrow visibility");
                settle(draw);
                if (module.m_is_expanded)
                {
                    check(module.m_settings.front()->m_is_mounted, "An arrowless expanded module did not render its settings");
                }
                ui::settings::unmount_settings(module.m_settings);
            }
        }
    }

    void regression_togglable_header()
    {
        const std::shared_ptr<ui::boolean_setting> enabled  = std::make_shared<ui::boolean_setting>("Enabled");
        enabled->m_value                                    = true;
        const std::shared_ptr<ui::togglable_setting> custom = std::make_shared<ui::togglable_setting>("Header callback");
        custom->m_settings                                  = {enabled, std::make_shared<ui::boolean_setting>("Flag")};
        ImVec2 disable_position                             = {};
        ImVec2 enable_position                              = {};
        int    disables                                     = 0;
        custom->m_control                                   = [&](std::string_view name, const std::function<void()>& disable, float width)
        {
            const ImVec2 start        = ImGui::GetCursorScreenPos();
            const float  button_width = ui::common::scaled(60);
            ui::widgets::toggle_switch("enabled", name, enabled->m_value, width - button_width - ui::common::scaled(5));
            enable_position = {start.x + ui::common::scaled(10), start.y + ui::common::scaled(ui::common::setting_height * 0.5f)};
            ImGui::SetCursorScreenPos({start.x + width - button_width, start.y});
            if (ImGui::Button("Disable", {button_width, ui::common::scaled(ui::common::setting_height)}))
            {
                disable();
                ++disables;
            }
            disable_position = {ImGui::GetItemRectMin().x + ImGui::GetItemRectSize().x * 0.5f, enable_position.y};
        };
        const auto draw = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({300, 100});
            ImGui::Begin("togglable_header_callback", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            ui::settings::render_settings({custom});
            ImGui::End();
        };
        settle(draw);
        click(draw, disable_position);
        check(!enabled->m_value && disables == 1, "Custom header did not invoke its supplied disable action exactly once");
        click(draw, enable_position);
        check(enabled->m_value && disables == 1, "Custom header cannot re-enable its group");
        ui::settings::unmount_settings({custom});
    }

    void regression_boolean_alignment()
    {
        bool       aligned_value = false;
        ImVec2     boolean_start = {};
        float      boolean_width = 0;
        float      switch_left   = std::numeric_limits<float>::max();
        float      label_left    = std::numeric_limits<float>::max();
        const auto draw_boolean  = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({300, 100});
            ImGui::Begin("boolean_alignment", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            boolean_start            = ImGui::GetCursorScreenPos();
            boolean_width            = ImGui::GetContentRegionAvail().x;
            ImDrawList& draw_list    = *ImGui::GetWindowDrawList();
            const int   first_vertex = draw_list.VtxBuffer.Size;
            ui::widgets::toggle_switch("toggle", "Boolean", aligned_value, boolean_width, true);
            const int last_vertex = draw_list.VtxBuffer.Size;
            switch_left           = std::numeric_limits<float>::max();
            label_left            = std::numeric_limits<float>::max();
            for (int index = first_vertex; index < last_vertex; ++index)
            {
                const ImDrawVert& vertex = draw_list.VtxBuffer[index];
                if (vertex.col == ui::common::switch_track)
                {
                    switch_left = std::min(switch_left, vertex.pos.x);
                }
                if (vertex.col == ui::common::text)
                {
                    label_left = std::min(label_left, vertex.pos.x);
                }
            }
            ImGui::End();
        };
        frame(draw_boolean);
        check(std::abs(switch_left - (boolean_start.x + boolean_width - ui::common::scaled(22))) < 0.6f, "Boolean switch is not right-aligned");
        check(label_left >= boolean_start.x && label_left - boolean_start.x < ui::common::scaled(3), "Boolean label is not left-aligned");
    }

    void regression_demo_dropdown()
    {
        const ui::context original_host = ui::get_context();
        ui::context       host          = original_host;
        host.set_icon_atlas(99);
        ui::set_context(host);
        const std::shared_ptr<ui::choose_setting> options = demo_setting<ui::choose_setting>("Player", "Choose", "ScrollableOptions");
        check(options->m_choices.size() >= 64, "Long dropdown example does not overflow a normal viewport");
        const std::string original        = options->m_value;
        float             y               = 100;
        ImVec2            trigger         = {};
        ImVec2            head_minimum    = {};
        ImVec2            head_maximum    = {};
        ImVec2            arrow_direction = {};
        const auto        draw            = [&]()
        {
            ui::widgets::begin_dropdown_frame();
            ImGui::SetNextWindowPos({400, y});
            ImGui::SetNextWindowSize({250, 65});
            ImGui::Begin("demo_long_dropdown", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            const ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            ui::widgets::dropdown("options", options->m_name, options->m_value, options->m_choices);
            head_minimum        = ImGui::GetItemRectMin();
            head_maximum        = ImGui::GetItemRectMax();
            trigger             = {(head_minimum.x + head_maximum.x) * 0.5f, (head_minimum.y + head_maximum.y) * 0.5f};
            const ImVec2 first  = draw_list.VtxBuffer[draw_list.VtxBuffer.Size - 4].pos;
            const ImVec2 second = draw_list.VtxBuffer[draw_list.VtxBuffer.Size - 3].pos;
            arrow_direction     = {second.x - first.x, second.y - first.y};
            ImGui::End();
            ui::widgets::render_dropdown_popup(true);
        };
        frame(draw);
        click(draw, trigger);
        for (int index = 0; index < 20; ++index)
        {
            frame(draw);
        }
        ImGuiContext& context = *ImGui::GetCurrentContext();
        check(!context.OpenPopupStack.empty() && context.OpenPopupStack.back().Window, "Long dropdown did not open");
        ImGuiWindow* popup = context.OpenPopupStack.back().Window;
        check(popup->Pos.y >= head_maximum.y - 1, "Top-of-screen dropdown did not open downward");
        check(arrow_direction.x > ui::common::scaled(13) && std::abs(arrow_direction.y) < 0.1f, "A downward dropdown arrow does not point downward");
        ImGuiIO&    io             = ImGui::GetIO();
        const float scrollbar_x    = popup->Pos.x + popup->Size.x - ui::common::scaled(4);
        const auto  thumb_position = [&]()
        {
            float       position = std::numeric_limits<float>::max();
            const float right    = popup->Pos.x + popup->Size.x;
            for (const ImDrawVert& vertex : ImGui::GetForegroundDrawList()->VtxBuffer)
            {
                if (vertex.col == ui::common::scrollbar && vertex.pos.x >= right - ui::common::scaled(4.1f) && vertex.pos.x <= right - ui::common::scaled(2.1f))
                {
                    position = std::min(position, vertex.pos.y);
                }
            }
            check(position != std::numeric_limits<float>::max(), "Dropdown scrollbar geometry is missing");
            return position;
        };
        const float original_thumb = thumb_position();
        io.AddMousePosEvent(scrollbar_x, popup->Pos.y + ui::common::scaled(9));
        frame(draw);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame(draw);
        io.AddMousePosEvent(scrollbar_x, popup->Pos.y + popup->Size.y - ui::common::scaled(9));
        frame(draw);
        check(thumb_position() < original_thumb + 1, "Dragging a dropdown scrollbar jumped immediately to its target");
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame(draw);
        check(thumb_position() > original_thumb + 1, "A dragged dropdown scrollbar did not animate");
        settle(draw, 0.2f);
        const float bottom_thumb = thumb_position();
        click(draw, {scrollbar_x, popup->Pos.y + ui::common::scaled(9)});
        check(thumb_position() > original_thumb + 1, "Clicking a dropdown scroll track bypassed smoothing");
        settle(draw, 0.2f);
        check(std::abs(thumb_position() - original_thumb) < 1, "Dropdown scroll track did not settle at the top");
        click(draw, {scrollbar_x, popup->Pos.y + popup->Size.y - ui::common::scaled(9)});
        settle(draw, 0.2f);
        check(std::abs(thumb_position() - bottom_thumb) < 1, "Dropdown scroll track did not settle at the bottom");
        click(draw, {popup->Pos.x + popup->Size.x * 0.5f, popup->Pos.y + popup->Size.y - ui::common::scaled(18)});
        frame(draw);
        check(options->m_value == options->m_choices.back(), "Dragging the demo dropdown scrollbar did not expose its final option");
        settle(draw);
        click(draw, trigger);
        for (int index = 0; index < 20; ++index)
        {
            frame(draw);
        }
        check(!context.OpenPopupStack.empty() && context.OpenPopupStack.back().Window, "Long dropdown did not reopen");
        popup = context.OpenPopupStack.back().Window;
        io.AddMousePosEvent(popup->Pos.x + popup->Size.x * 0.5f, popup->Pos.y + popup->Size.y * 0.5f);
        frame(draw);
        io.AddMouseWheelEvent(0, -3);
        frame(draw);
        check(std::abs(thumb_position() - original_thumb) < 1, "Wheel scrolling jumped instead of animating");
        frame(draw);
        check(thumb_position() > original_thumb + 1, "Wheel scrolling did not animate the dropdown");
        io.AddMouseWheelEvent(0, -3);
        frame(draw);
        settle(draw, 0.2f);
        check(thumb_position() > original_thumb + ui::common::scaled(50), "Consecutive wheel events did not accumulate their scroll targets");
        io.AddMouseWheelEvent(0, 100);
        frame(draw);
        check(thumb_position() > original_thumb + 1, "Reversing wheel input snapped the scroll position");
        settle(draw, 0.2f);
        click(draw, {popup->Pos.x + popup->Size.x * 0.5f, popup->Pos.y + ui::common::scaled(17)});
        frame(draw);
        check(options->m_value == options->m_choices.front(), "Wheel scrolling the demo dropdown did not restore its first option");
        y = 700;
        frame(draw);
        click(draw, trigger);
        for (int index = 0; index < 20; ++index)
        {
            frame(draw);
        }
        check(!context.OpenPopupStack.empty() && context.OpenPopupStack.back().Window, "Bottom-of-screen dropdown did not open");
        popup = context.OpenPopupStack.back().Window;
        check(popup->Pos.y + popup->Size.y <= head_minimum.y + 1, "Bottom-of-screen dropdown did not open upward");
        check(arrow_direction.x < -ui::common::scaled(13) && std::abs(arrow_direction.y) < 0.1f, "An upward dropdown arrow does not point upward");
        click(draw, trigger);
        settle(draw);

        const std::vector<std::string> original_choices = options->m_choices;
        options->m_choices.clear();
        frame(draw);
        const ImVec2 closed_arrow = arrow_direction;
        click(draw, trigger);
        settle(draw);
        check(arrow_direction.x > ui::common::scaled(13) && std::abs(arrow_direction.y) < 0.1f, "An empty dropdown arrow did not rotate downward");
        check(context.OpenPopupStack.empty(), "An empty dropdown opened a panel without options");
        click(draw, trigger);
        settle(draw);
        check(std::abs(arrow_direction.x - closed_arrow.x) < 0.1f && std::abs(arrow_direction.y - closed_arrow.y) < 0.1f, "An empty dropdown arrow did not rotate back when clicked again");
        options->m_choices = original_choices;
        frame(draw);
        click(draw, trigger);
        settle(draw);
        const int resume_frame = ImGui::GetFrameCount() + 601;
        while (ImGui::GetFrameCount() < resume_frame || (ImGui::GetFrameCount() + 1) % 120 != 0)
        {
            frame([]() {});
        }
        frame([&]()
        {
            ui::widgets::collect_dropdown_state();
            draw();
        });
        check(context.OpenPopupStack.empty(), "Collected dropdown retained popup ownership");
        click(draw, trigger);
        settle(draw);
        check(!context.OpenPopupStack.empty(), "Collected dropdown could not reopen");
        click(draw, trigger);
        settle(draw);
        options->m_value = original;
        ui::set_context(original_host);
    }

    void regression_dropdown_target_lifetime()
    {
        std::unique_ptr<std::string>   value         = std::make_unique<std::string>("First");
        const std::vector<std::string> choices       = {"First", "Second"};
        ImVec2                         trigger       = {};
        bool                           remove_target = false;
        const auto                     draw          = [&]()
        {
            ui::widgets::begin_dropdown_frame();
            ImGui::SetNextWindowPos({400, 100});
            ImGui::SetNextWindowSize({250, 65});
            ImGui::Begin("dropdown_lifetime", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            if (value)
            {
                ui::widgets::dropdown("options", "", *value, choices);
                const ImVec2 minimum = ImGui::GetItemRectMin();
                const ImVec2 maximum = ImGui::GetItemRectMax();
                trigger              = {(minimum.x + maximum.x) / 2, (minimum.y + maximum.y) / 2};
            }
            ImGui::End();
            if (remove_target)
            {
                value.reset();
            }
            ui::widgets::render_dropdown_popup(true);
        };
        frame(draw);
        click(draw, trigger);
        settle(draw);
        ImGuiContext& context = *ImGui::GetCurrentContext();
        check(!context.OpenPopupStack.empty() && context.OpenPopupStack.back().Window, "Lifetime test dropdown did not open");
        const ImGuiWindow& popup = *context.OpenPopupStack.back().Window;
        ImGuiIO&           io    = ImGui::GetIO();
        io.AddMousePosEvent(popup.Pos.x + popup.Size.x / 2, popup.Pos.y + ui::common::scaled(39));
        frame(draw);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame(draw);
        remove_target = true;
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame(draw);
        check(!value && context.OpenPopupStack.empty(), "Popup did not handle the click after its target was destroyed");
        remove_target = false;
        frame(draw);
        value = std::make_unique<std::string>("First");
        settle(draw);
        check(*value == "First", "Dropdown applied an expired selection to a replacement target");
    }

    void regression_empty_multi_choose()
    {
        const ui::context original_host = ui::get_context();
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = original_host;
            host.set_scale(scale);
            host.set_icon_atlas(99);
            ui::set_context(host);
            ui::common::apply_style();
            const std::shared_ptr<ui::multi_choose_setting> value              = std::make_shared<ui::multi_choose_setting>("MultiChoose");
            const ui::setting_list                          values             = {value};
            const std::string                               name               = "empty_multi_choose_" + std::to_string(scale);
            ImVec2                                          trigger            = {};
            ImVec2                                          heading            = {};
            ImVec2                                          arrow_direction    = {};
            float                                           height             = 0;
            float                                           full_height        = 0;
            float                                           closed_height      = 0;
            bool                                            has_body           = false;
            bool                                            check_empty_height = false;
            const auto                                      draw               = [&]()
            {
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({ui::common::scaled(320), ui::common::scaled(200)});
                ImGui::Begin(name.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                const ImGuiWindow* parent = ImGui::GetCurrentWindow();
                const ImVec2       start  = ImGui::GetCursorScreenPos();
                const float        width  = ImGui::GetContentRegionAvail().x;
                trigger                   = {start.x + width - ui::common::scaled(10), start.y + ui::common::scaled(7 + ui::common::setting_height * 0.5f)};
                heading                   = {start.x + ui::common::scaled(10), trigger.y};
                ui::settings::render_settings(values);
                height = ImGui::GetCursorScreenPos().y - start.y;
                ui::common::push_id(value->m_name);
                full_height = ui::common::cached_height(ImGui::GetID("row_height"), -1);
                ImGui::PopID();
                const ImDrawList& draw_list = *ImGui::GetWindowDrawList();
                check(draw_list.VtxBuffer.Size >= 4, "MultiChoose arrow geometry is missing");
                const ImVec2 first  = draw_list.VtxBuffer[draw_list.VtxBuffer.Size - 4].pos;
                const ImVec2 second = draw_list.VtxBuffer[draw_list.VtxBuffer.Size - 3].pos;
                arrow_direction     = {second.x - first.x, second.y - first.y};
                has_body            = false;
                for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
                {
                    has_body |= window->ParentWindow == parent && window->LastFrameActive == ImGui::GetFrameCount();
                }
                if (check_empty_height)
                {
                    check(!has_body, "An empty MultiChoose created an expandable content window");
                    check(std::abs(height - closed_height) < 0.1f, "An empty MultiChoose changed layout height");
                }
                ImGui::End();
            };
            settle(draw);
            closed_height             = height;
            check_empty_height        = true;
            const ImVec2 closed_arrow = arrow_direction;
            click(draw, trigger);
            settle(draw);
            check(value->m_is_expanded && arrow_direction.x > ui::common::scaled(13) && std::abs(arrow_direction.y) < 0.1f, "An empty MultiChoose arrow did not rotate on click");
            click(draw, trigger);
            settle(draw);
            check(!value->m_is_expanded && std::abs(arrow_direction.x - closed_arrow.x) < 0.1f && std::abs(arrow_direction.y - closed_arrow.y) < 0.1f, "An empty MultiChoose arrow did not rotate back");
            click(draw, heading, ImGuiMouseButton_Right);
            settle(draw);
            check(value->m_is_expanded, "An empty MultiChoose header lost its right-click arrow feedback");
            click(draw, trigger, ImGuiMouseButton_Right);
            settle(draw);
            check(!value->m_is_expanded, "An empty MultiChoose arrow lost its right-click feedback");

            check_empty_height = false;
            value->m_choices   = {"Alpha", "Beta"};
            frame(draw);
            click(draw, trigger);
            settle(draw);
            check(has_body && height > closed_height && value->m_value.empty(), "A MultiChoose with choices but no selection did not expand");
            value->m_choices.clear();
            check_empty_height = true;
            frame(draw);
            settle(draw);
            check(ui::settings::multi_choose_height(*value, ui::common::scaled(320)) == 0, "Empty MultiChoose chips retained padding height");

            check_empty_height = false;
            ui::settings::unmount_settings(values);
            frame(draw);
            check(std::abs(full_height - closed_height) < 0.1f, "An initially expanded empty MultiChoose reserved extra mount height");
            settle(draw);
            check_empty_height = true;
            frame(draw);

            check_empty_height = false;
            value->m_choices   = {"Alpha", "Beta"};
            settle(draw);
            check(has_body && height > closed_height, "MultiChoose did not recover after repopulating its choices");
        }
        ui::set_context(original_host);
        ui::common::apply_style();
    }

    void regression_mouse_key_capture()
    {
        ImGuiIO&         io   = ImGui::GetIO();
        ui::bind_setting bind = ui::bind_setting("Bind");
        ui::key_setting  key  = ui::key_setting("Key");
        bind.m_bound_key      = ImGuiKey_F6;
        key.m_bound_key       = ImGuiKey_F9;
        bind.m_is_mounted = key.m_is_mounted = true;
        bool       expanded                  = false;
        bool       visible                   = true;
        bool       shown                     = true;
        bool       forward_presses           = false;
        ImVec2     expand_position           = {};
        ImVec2     bind_body                 = {};
        ImVec2     key_body                  = {};
        ImVec2     bind_bottom               = {};
        ImVec2     action_position           = {};
        const auto draw                      = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({400, 300});
            ImGui::Begin("mouse_key_capture", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
            {
                ui::common::content_scope visibility   = ui::common::content_scope(visible);
                const ImVec2              expand_start = ImGui::GetCursorScreenPos();
                expand_position                        = {expand_start.x + ui::common::scaled(10), expand_start.y + ui::common::scaled(10)};
                ui::widgets::expand_arrow("expand", expanded);
                if (shown)
                {
                    ImGui::PushID("bind");
                    const ImVec2 start = ImGui::GetCursorScreenPos();
                    const float  width = ImGui::GetContentRegionAvail().x;
                    bind_body          = {start.x + ui::common::scaled(10), start.y + ui::common::scaled(9)};
                    bind_bottom        = {start.x + width * 0.5f, start.y + ui::common::scaled(ui::common::body_size * 2 + 6)};
                    action_position    = {start.x + width - ui::common::scaled(20), start.y + ui::common::scaled(9)};
                    ui::settings::render_bind(bind);
                    ImGui::PopID();
                    ImGui::PushID("key");
                    const ImVec2 key_start = ImGui::GetCursorScreenPos();
                    key_body               = {key_start.x + ui::common::scaled(10), key_start.y + ui::common::scaled(9)};
                    ui::settings::render_key(key);
                    ImGui::PopID();
                }
            }
            ImGui::End();
            ui::widgets::update_key_capture(true);
        };
        const auto press = [&](ImGuiKey value)
        {
            if (forward_presses)
            {
                ui::widgets::record_key_capture_press(value);
            }
            io.AddKeyEvent(value, true);
            frame(draw);
            io.AddKeyEvent(value, false);
            frame(draw);
        };
        io.AddMousePosEvent(-100, -100);
        settle(draw);
        click(draw, expand_position);
        check(expanded, "Mouse did not expand the arrow");
        click(draw, expand_position);
        check(!expanded, "Mouse did not collapse the arrow");

        for (const bool is_bind : {true, false})
        {
            for (const bool forward : {false, true})
            {
                forward_presses = forward;
                for (const ImGuiKey captured : {ImGuiKey_Tab, ImGuiKey_LeftArrow, ImGuiKey_Enter, ImGuiKey_Space, ImGuiKey_Escape})
                {
                    click(draw, is_bind ? bind_body : key_body);
                    check(ui::widgets::is_key_capturing(), "Mouse did not start key capture");
                    press(captured);
                    const ImGuiKey expected = captured == ImGuiKey_Escape ? ImGuiKey_None : captured;
                    check(!ui::widgets::is_key_capturing() && (is_bind ? bind.m_bound_key : key.m_bound_key) == expected, "Mouse-started capture did not record its next key or clear on Escape");
                    check(bind.m_action == ui::bind_action::toggle, "A captured key changed the bind action");
                }
            }
        }

        forward_presses  = false;
        bind.m_bound_key = ImGuiKey_F6;
        frame(draw);
        click(draw, bind_body);
        io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
        frame(draw);
        press(ImGuiKey_K);
        io.AddKeyEvent(ImGuiKey_LeftCtrl, false);
        frame(draw);
        check(bind.m_bound_key == ImGuiKey_K && bind.m_modifiers == std::vector{ui::bind_modifier::control}, "Mouse activation broke modifier capture");
        click(draw, bind_body);
        io.AddKeyEvent(ImGuiKey_RightShift, true);
        frame(draw);
        settle(draw, 1.1f);
        io.AddKeyEvent(ImGuiKey_RightShift, false);
        frame(draw);
        check(bind.m_bound_key == ImGuiKey_RightShift && bind.m_modifiers.empty(), "Single-modifier timeout no longer works");

        click(draw, bind_bottom);
        check(ui::widgets::is_key_capturing(), "Bind bottom mouse region no longer starts capture");
        click(draw, bind_bottom);
        check(!ui::widgets::is_key_capturing() && bind.m_bound_key == ImGuiKey_None, "Second mouse click no longer clears the bind");
        bind.m_bound_key = ImGuiKey_F6;
        frame(draw);
        click(draw, action_position);
        check(bind.m_action == ui::bind_action::hold && !ui::widgets::is_key_capturing(), "Mouse action selection started capture");

        for (int reason = 0; reason < 4; ++reason)
        {
            click(draw, key_body);
            check(ui::widgets::is_key_capturing(), "Lifecycle fixture did not start capture");
            if (reason == 0)
                visible = false;
            if (reason == 1)
                shown = false;
            if (reason == 2)
                io.AddFocusEvent(false);
            if (reason == 3)
                ui::widgets::cancel_key_capture();
            frame(draw);
            check(!ui::widgets::is_key_capturing(), "Hidden or unfocused capture retained keyboard ownership");
            visible = shown = true;
            if (reason == 2)
                io.AddFocusEvent(true);
            frame(draw);
        }
        ui::widgets::cancel_key_capture();
    }

    void regression_bind_notifications()
    {
        ImGuiIO&            io            = ImGui::GetIO();
        ui::module&         module        = ui::g_categories[1].m_modules[1];
        ui::bind_setting&   bind          = static_cast<ui::bind_setting&>(*module.m_settings.front());
        ui::hud::component* notifications = ui::get_component(ui::hud::component_type::notifications);
        check(notifications && notifications->m_is_enabled, "Notifications must start enabled");
        const std::string window_name   = ui::common::window_name("##hud_component_", notifications->m_id);
        const auto        render_frames = [](int count)
        {
            for (int index = 0; index < count; ++index)
            {
                frame(ui::render);
            }
        };
        const auto has_cards = [&]()
        {
            for (const ImDrawList* draw_list : ImGui::GetDrawData()->CmdLists)
            {
                if (window_name == draw_list->_OwnerName && !draw_list->VtxBuffer.empty())
                {
                    return true;
                }
            }
            return false;
        };
        const auto key_event = [&io](ImGuiKey key, bool is_down)
        {
            io.AddKeyEvent(key, is_down);
            frame(ui::render);
        };
        const auto select_tab = [&](std::size_t selected)
        {
            ui::menu::g_is_visible = true;
            render_frames(20);
            const ImGuiWindow* window = ImGui::FindWindowByName("##clickgui_tabs");
            check(window && window->Active, "Menu tab bar was not rendered");
            constexpr std::array<const char*, 3> titles = {"ClickGUI", "HUD Editor", "Configs"};
            ImFont*                              font   = ui::get_context().get_font(ui::font_weight::medium);
            float                                x      = window->Pos.x + ui::common::scaled(6);
            for (std::size_t index = 0; index <= selected; ++index)
            {
                const float width  = font->CalcTextSizeA(ui::common::scaled(14), std::numeric_limits<float>::max(), 0, titles[index]).x + ui::common::scaled(30);
                x                 += index == selected ? width * 0.5f : width + ui::common::scaled(5);
            }
            io.AddMousePosEvent(x, window->Pos.y + window->Size.y * 0.5f);
            frame(ui::render);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            frame(ui::render);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            frame(ui::render);
            io.AddMousePosEvent(-100, -100);
            render_frames(20);
        };

        ui::menu::g_is_visible = false;
        for (const ui::bind_action action : {ui::bind_action::toggle, ui::bind_action::hold, ui::bind_action::smart})
        {
            bind.m_action = action;
            ui::hud::init_notifications();
            frame(ui::render);
            key_event(ImGuiKey_F6, true);
            check(module.m_is_enabled, "Bind did not enable its module");
            render_frames(3);
            check(has_cards(), "Bind activation did not display a notification with the menu closed");

            ui::hud::init_notifications();
            frame(ui::render);
            key_event(ImGuiKey_F6, false);
            if (module.m_is_enabled)
            {
                key_event(ImGuiKey_F6, true);
                key_event(ImGuiKey_F6, false);
            }
            check(!module.m_is_enabled, "Bind did not disable its module");
            render_frames(3);
            check(has_cards(), "Bind deactivation did not display a notification with the menu closed");
        }

        ui::hud::init_notifications();
        frame(ui::render);
        key_event(ImGuiKey_F6, true);
        render_frames(static_cast<int>((io.KeyRepeatDelay + io.KeyRepeatRate) / io.DeltaTime) + 2);
        check(module.m_bind_input.m_is_repeated, "Smart bind did not recognize a long press");
        ui::hud::init_notifications();
        frame(ui::render);
        key_event(ImGuiKey_F6, false);
        check(!module.m_is_enabled, "Long Smart press did not disable its module on release");
        render_frames(3);
        check(has_cards(), "Long Smart release did not display a notification");

        bind.m_action = ui::bind_action::toggle;
        ui::set_component_enabled(*notifications, false);
        frame(ui::render);
        key_event(ImGuiKey_F6, true);
        key_event(ImGuiKey_F6, false);
        check(module.m_is_enabled, "Disabling Notifications interfered with Bind activation");
        render_frames(3);
        check(!has_cards(), "Disabled Notifications still rendered a Bind notification");
        ui::set_component_enabled(*notifications, true);
        render_frames(3);
        check(!has_cards(), "Re-enabling Notifications replayed a discarded Bind notification");
        ui::set_module_enabled(module, false);

        bind.m_action = ui::bind_action::hold;
        frame(ui::render);
        key_event(ImGuiKey_F6, true);
        select_tab(2);
        check(ui::menu::is_configs_active(), "Could not select the Configs page");
        ui::hud::init_notifications();
        frame(ui::render);
        io.AddKeyEvent(ImGuiKey_F6, false);
        key_event(ImGuiKey_Insert, true);
        check(!ui::menu::g_is_visible && !module.m_is_enabled, "Menu close did not finish the active Hold bind");
        key_event(ImGuiKey_Insert, false);
        render_frames(3);
        check(has_cards(), "Closing Configs and releasing Hold in one frame lost its notification");

        select_tab(2);
        ui::hud::init_notifications();
        frame(ui::render);
        ui::hud::notify_module("Test", "Filtered module", true);
        render_frames(3);
        check(!has_cards(), "Configs displayed a module notification");
        ui::hud::notify_config_saved("Notification regression");
        render_frames(3);
        check(has_cards(), "Configs stopped displaying configuration notifications");
        select_tab(0);
        check(ui::menu::is_click_gui_active() && !has_cards(), "ClickGUI replayed another page's notification");
        select_tab(1);
        check(!ui::menu::is_click_gui_active() && !ui::menu::is_configs_active(), "Could not select the HUD Editor page");
        const ImGuiWindow* add_button = ImGui::FindWindowByName("##hud_add_component");
        check(add_button && add_button->Active, "HUD Editor Add Component button was not rendered");
        const ImVec2 button_center = {add_button->Pos.x + add_button->Size.x * 0.5f, add_button->Pos.y + add_button->Size.y * 0.5f};
        click(ui::render, button_center);
        frame(ui::render);
        const ImGuiWindow* drawer = ImGui::FindWindowByName("##hud_component_drawer");
        check(drawer && drawer->Active, "HUD Editor component drawer did not begin opening");
        const float opening_height = drawer->Size.y;
        frame(ui::render);
        const float growing_height = drawer->Size.y;
        settle(ui::render);
        const float full_height = drawer->Size.y;
        check(growing_height > opening_height && growing_height < full_height, "HUD Editor component drawer did not expand over time");
        click(ui::render, button_center);
        frame(ui::render);
        check(drawer->Size.y < full_height && drawer->Size.y > 0, "HUD Editor component drawer did not shrink while closing");
        settle(ui::render);
        ui::hud::notify_module("Test", "Filtered editor module", true);
        render_frames(3);
        select_tab(0);
        check(!has_cards(), "Returning from HUD Editor replayed a module notification");

        check(module.m_settings.size() == 1 && ui::module_bind(module) == &bind, "Bind demo retained an unused Bind component");
        const ui::module&                      key_module  = demo_module("Misc", "Key");
        const std::shared_ptr<ui::key_setting> trigger_key = demo_setting<ui::key_setting>("Misc", "Key", "TriggerKey");
        check(key_module.m_settings.size() == 3 && ui::module_bind(key_module) != nullptr, "Key demo settings do not include exactly one default Bind alongside its two explicit settings");
        check(key_module.m_key_actions.size() == 1 && key_module.m_key_actions.front().m_setting == trigger_key, "Key demo action does not use its TriggerKey setting");
        bind.m_action = ui::bind_action::toggle;
        ui::hud::init_notifications();
    }

    void regression_menu_state(const std::filesystem::path& directory)
    {
        const ui::context original_host = ui::get_context();
        ui::context       host          = original_host;
        host.set_configs_directory(directory / ("menu_state_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
        const std::filesystem::path state_path      = host.get_configs_directory() / "menu_state.ui";
        const std::filesystem::path config_filename = "settings.json";
        ui::init(host, demo::make_categories());

        std::shared_ptr<ui::color_setting> color = demo_setting<ui::color_setting>("Render", "Color", "Opaque");
        check(!color->m_is_expanded, "Color expansion did not start at its default");
        color->m_is_expanded = true;
        frame(ui::render);
        ui::config::init(host.get_configs_directory());
        check(color->m_is_expanded, "In-memory color expansion was lost");
        ui::shutdown();
        check(std::filesystem::is_empty(host.get_configs_directory()), "Menu state was written to disk");

        const std::string legacy_state = R"({"Render":{"Color":{"Opaque":{"expanded":true}}}})";
        {
            std::ofstream output = std::ofstream(state_path, std::ios::binary | std::ios::trunc);
            output << legacy_state;
            output.close();
            check(static_cast<bool>(output), "Cannot create legacy menu state fixture");
        }

        ui::init(host, demo::make_categories());
        color = demo_setting<ui::color_setting>("Render", "Color", "Opaque");
        check(!color->m_is_expanded, "Legacy menu state restored color expansion after restart");
        check(ui::config::last_error().empty(), "Legacy menu state caused a configuration error");
        color->m_is_expanded = true;
        frame(ui::render);
        const std::string snapshot = ui::config::encode_snapshot();
        check(ui::config::save("settings"), "Cannot save normal JSON configuration");
        color->m_value       = 0;
        color->m_is_expanded = false;
        check(ui::config::load(config_filename), "Cannot load normal JSON configuration");
        check(ui::config::encode_snapshot() == snapshot, "JSON configuration did not restore setting values");
        check(!color->m_is_expanded, "JSON configuration restored UI expansion state");

        constexpr std::size_t                   size_limit = 16 * 1024 * 1024;
        const std::shared_ptr<ui::text_setting> text       = demo_setting<ui::text_setting>("Misc", "Text", "Empty");
        const std::size_t                       text_size  = size_limit - snapshot.size();
        text->m_value.assign(text_size, 'x');
        check(ui::config::save("settings"), "Cannot save configuration at the size limit");
        const std::filesystem::path saved_file = host.get_configs_directory() / config_filename;
        check(std::filesystem::file_size(saved_file) == size_limit, "Configuration boundary fixture has the wrong size");
        text->m_value.push_back('x');
        check(!ui::config::save("settings"), "Oversized configuration was saved");
        check(std::filesystem::file_size(saved_file) == size_limit, "Rejected save replaced the previous configuration");
        text->m_value.clear();
        check(ui::config::load(config_filename) && text->m_value.size() == text_size, "Cannot load configuration at the size limit");
        {
            std::ofstream output = std::ofstream(saved_file, std::ios::binary | std::ios::app);
            output.put('\n');
            output.close();
            check(static_cast<bool>(output), "Cannot extend the size boundary fixture");
        }
        check(!ui::config::load(config_filename) && text->m_value.size() == text_size, "Oversized load changed the model");
        ui::shutdown();

        std::ifstream      input    = std::ifstream(state_path, std::ios::binary);
        std::ostringstream contents = {};
        contents << input.rdbuf();
        check(contents.str() == legacy_state, "Legacy menu state was changed or removed");
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(host.get_configs_directory()))
        {
            check(entry.path() == state_path || entry.path().filename() == config_filename, "Menu state left an unexpected file on disk");
        }

        ui::init(original_host, demo::make_categories());
    }

    void regression_review_models()
    {
        std::vector<ui::category> original = std::move(ui::g_categories);
        ui::g_categories                   = {
            {"Review A", ui::icon_id::icon_misc, {{.m_name = "Same"}}},
            {"Review B", ui::icon_id::icon_misc, {{.m_name = "Same"}}}
        };
        ui::setting_list&                            settings = ui::g_categories.front().m_modules.front().m_settings;
        const std::shared_ptr<ui::togglable_setting> group    = std::make_shared<ui::togglable_setting>("Group");
        settings                                              = {group};
        rejects(ui::validate_catalog);
        group->m_settings = {std::make_shared<ui::text_setting>("Wrong")};
        rejects(ui::validate_catalog);
        group->m_settings = {std::make_shared<ui::boolean_setting>("Enabled")};
        ui::validate_catalog();
        const std::shared_ptr<ui::multi_choose_setting> multi = std::make_shared<ui::multi_choose_setting>("Multi");
        multi->m_choices                                      = {"Duplicate", "Duplicate"};
        settings                                              = {multi};
        rejects(ui::validate_catalog);

        multi->m_choices.clear();
        ui::validate_catalog();
        multi->m_allow_empty = false;
        rejects(ui::validate_catalog);
        multi->m_value = {"Unknown"};
        rejects(ui::validate_catalog);
        multi->m_choices = {"Alpha", "Beta"};
        multi->m_value.clear();
        rejects(ui::validate_catalog);
        for (const bool allow_empty : {false, true})
        {
            multi->m_allow_empty = allow_empty;
            multi->m_value       = {"Beta"};
            ui::validate_catalog();
            multi->m_value = {"Beta", "Alpha"};
            ui::validate_catalog();
            check(multi->m_value == std::vector<std::string>{"Beta", "Alpha"}, "MultiChoose validation changed the selection order");
            multi->m_value = {"Alpha", "Alpha"};
            rejects(ui::validate_catalog);
            multi->m_value = {"Unknown"};
            rejects(ui::validate_catalog);
            multi->m_value = {"Alpha", "Unknown"};
            rejects(ui::validate_catalog);
        }
        multi->m_value.clear();
        ui::validate_catalog();
        multi->m_choices.clear();
        multi->m_value = {"Unknown"};
        rejects(ui::validate_catalog);
        multi->m_value.clear();
        ui::validate_catalog();

        const std::shared_ptr<ui::bind_setting> bind = std::make_shared<ui::bind_setting>("Bind");
        settings                                     = {bind};
        bind->m_action                               = static_cast<ui::bind_action>(255);
        rejects(ui::validate_catalog);
        bind->m_action    = ui::bind_action::toggle;
        bind->m_modifiers = {ui::bind_modifier::shift, ui::bind_modifier::shift};
        rejects(ui::validate_catalog);
        settings.clear();
        const ui::hud::component_type type  = ui::g_hud_components.front().m_type;
        ui::g_hud_components.front().m_type = static_cast<ui::hud::component_type>(255);
        rejects(ui::validate_catalog);
        ui::g_hud_components.front().m_type = type;
        ui::validate_catalog();

        constexpr std::string_view first_collision  = "review_b1r13t";
        constexpr std::string_view second_collision = "review_170i17";
        static_assert(ui::common::string_id(first_collision) == ui::common::string_id(second_collision));
        const std::string first_name  = std::string(first_collision);
        const std::string second_name = std::string(second_collision);
        ui::g_categories[0].m_name    = first_name;
        ui::g_categories[1].m_name    = second_name;
        rejects(ui::validate_catalog);
        ui::g_categories[0].m_name = "Review A";
        ui::g_categories[1].m_name = "Review B";
        settings                   = {std::make_shared<ui::boolean_setting>(first_name), std::make_shared<ui::boolean_setting>(second_name)};
        rejects(ui::validate_catalog);
        multi->m_choices = {first_name, second_name};
        settings         = {multi};
        rejects(ui::validate_catalog);
        const std::shared_ptr<ui::choice_setting> choice = std::make_shared<ui::choice_setting>("Choice");
        choice->m_modes                                  = {
            { first_name, {}},
            {second_name, {}}
        };
        settings = {choice};
        rejects(ui::validate_catalog);
        settings.clear();
        ui::g_categories[0].m_modules.front().m_name = first_name;
        ui::g_categories[0].m_modules.push_back({.m_name = second_name});
        rejects(ui::validate_catalog);
        ui::g_categories[0].m_modules.pop_back();
        ui::g_categories[0].m_modules.front().m_name = "Same";
        const std::string first_id = ui::g_hud_components[0].m_id, second_id = ui::g_hud_components[1].m_id;
        ui::g_hud_components[0].m_id = first_name;
        ui::g_hud_components[1].m_id = second_name;
        rejects(ui::validate_catalog);
        ui::g_hud_components[0].m_id = first_id;
        ui::g_hud_components[1].m_id = second_id;
        check(ui::common::window_name("##category_", first_name) != ui::common::window_name("##category_", second_name), "Window names discarded the original identity");
        ui::validate_catalog();

        ui::hud::init_notifications();
        ui::hud::set_notification_visibility(true, false);
        float      height = 0;
        const auto draw   = [&]()
        {
            height = ui::hud::prepare_notifications(true).y;
        };
        ui::set_module_enabled(ui::g_categories[0].m_modules[0], true);
        settle(draw);
        const float first_height = height;
        ui::set_module_enabled(ui::g_categories[1].m_modules[0], true);
        settle(draw);
        check(height > first_height * 1.5f, "Same-name modules shared a notification identity");
        const float second_height = height;
        ui::set_module_enabled(ui::g_categories[0].m_modules[0], false);
        settle(draw);
        check(height == second_height, "A repeated notification created a duplicate card");
        ui::hud::init_notifications();
        ui::g_categories = std::move(original);
    }

    void regression_review_layout()
    {
        const std::shared_ptr<ui::float_setting> number      = std::make_shared<ui::float_setting>("Number");
        number->m_range                                      = {0, 1};
        const std::shared_ptr<ui::float_range_setting> range = std::make_shared<ui::float_range_setting>("Range");
        range->m_range                                       = {0, 1};
        range->m_value                                       = {0.9f, 0.1f};
        ui::category                   category              = {"Review layout", ui::icon_id::icon_misc, {}};
        ui::menu::category_panel_state panel                 = {};
        panel.m_position                                     = {20, 20};
        panel.m_is_expanded                                  = true;
        unsigned int order                                   = 0;
        const auto   draw                                    = [&]()
        {
            ui::menu::render_category_panel(category, panel, order, false, true);
        };
        for (const int count : {0, 1, 0, 1})
        {
            category.m_modules.clear();
            if (count != 0)
            {
                category.m_modules.push_back({
                    .m_name = "Dynamic", .m_is_expanded = true, .m_settings = {number, range}
                });
            }
            settle(draw);
            check((panel.m_content_height > 0) == (count != 0), "Empty category could not refresh its content height");
            if (count != 0)
            {
                for (const float value : {0.1234567f, 2.1234567f, -0.1234567f})
                {
                    number->m_value = value;
                    settle(draw);
                    check(number->m_is_mounted && number->m_value == value, "Passive numeric rendering changed an external value");
                    check(range->m_value.m_from == 0.9f && range->m_value.m_to == 0.1f, "Passive range rendering reordered its endpoints");
                }
                ui::settings::unmount_settings({number, range});
            }
        }

        const ui::context original_host = ui::get_context();
        ui::context       host          = original_host;
        for (const auto [scale, expected] : {
                 std::pair{      std::numeric_limits<float>::max(), 8.0f},
                 std::pair{                                  -1.0f, 0.5f},
                 std::pair{ std::numeric_limits<float>::infinity(), 1.0f},
                 std::pair{std::numeric_limits<float>::quiet_NaN(), 1.0f}
        })
        {
            host.set_scale(scale);
            ui::set_context(host);
            check(ui::get_context().get_scale() == expected, "Host scale was not sanitized");
        }
        host.set_scale(std::numeric_limits<float>::max());
        ui::set_context(host);
        frame([]()
        {
            ImDrawList& list  = *ImGui::GetForegroundDrawList();
            const int   first = list.VtxBuffer.Size;
            ui::common::draw_shadow(list, {100, 100}, {200, 200}, ui::common::text, 5, std::numeric_limits<float>::max());
            const int vertices = list.VtxBuffer.Size - first;
            ui::common::draw_shadow(list, {100, 100}, {200, 200}, ui::common::text, 5, 8);
            check(vertices > 0 && list.VtxBuffer.Size - first == vertices * 2, "Shadow geometry was not capped at 64 layers");
        });
        ui::set_context(original_host);
    }

    void regression_no_keyboard_navigation()
    {
        ImGuiIO&                 io            = ImGui::GetIO();
        bool                     enabled       = false;
        std::string              selected      = "0";
        std::string              text          = "abc";
        bool                     focus_text    = false;
        ImGuiID                  text_input_id = 0;
        double                   number        = 5;
        bool                     integer_input = false;
        double                   slider        = 5;
        ui::color_setting        color         = ui::color_setting("Color");
        ui::multi_choose_setting multi         = ui::multi_choose_setting("Multi");
        color.m_value                          = 0xFF804020;
        color.m_is_expanded                    = true;
        multi.m_choices                        = {"A", "B"};
        std::vector<std::string> choices       = {};
        for (int index = 0; index < 80; ++index)
        {
            choices.push_back(std::to_string(index));
        }
        std::array<ImVec2, 6> positions = {};
        const auto            draw      = [&]()
        {
            ui::widgets::begin_dropdown_frame();
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("no_keyboard_navigation", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
            const ImVec2 start = ImGui::GetCursorScreenPos();
            positions[0]       = {start.x + 10, start.y + 10};
            ui::widgets::toggle_switch("toggle", "Toggle", enabled);
            ui::widgets::dropdown("dropdown", "Select", selected, choices);
            positions[1] = {ImGui::GetItemRectMin().x + 10, ImGui::GetItemRectMin().y + 10};
            if (std::exchange(focus_text, false))
            {
                ImGui::SetKeyboardFocusHere();
            }
            ui::widgets::text_input("text", text, "", 200);
            text_input_id = ImGui::GetItemID();
            positions[2]  = {ImGui::GetItemRectMin().x + 10, ImGui::GetItemRectMin().y + 10};
            ui::widgets::number_input("number", number, 200, {.m_is_integer = integer_input, .m_is_inline = false, .m_is_submit_only = true});
            positions[3]              = {ImGui::GetItemRectMin().x + 10, ImGui::GetItemRectMin().y + 10};
            const ImVec2 slider_start = ImGui::GetCursorScreenPos();
            positions[4]              = {slider_start.x + 120, slider_start.y + ui::common::scaled(ui::common::body_size + 15)};
            ui::widgets::number_row("slider", slider, nullptr, 0, 10, "", true, false);
            ImGui::PushID("multi");
            ui::settings::render_multi_choose(multi);
            ImGui::PopID();
            const ImVec2 color_start = ImGui::GetCursorScreenPos();
            positions[5]             = {color_start.x + 40, color_start.y + ui::common::scaled(50)};
            ImGui::PushID("color");
            ui::settings::render_color(color);
            color.m_is_mounted = true;
            ImGui::PopID();
            ImGui::End();
            ui::widgets::render_dropdown_popup(true);
        };
        const auto press = [&](ImGuiKey key)
        {
            io.AddKeyEvent(key, true);
            frame(draw);
            io.AddKeyEvent(key, false);
            frame(draw);
        };
        io.AddMousePosEvent(-100, -100);
        settle(draw);
        check((io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) == 0, "UI enabled keyboard navigation");
        for (const ImGuiKey key : {ImGuiKey_Tab, ImGuiKey_Space, ImGuiKey_Enter, ImGuiKey_DownArrow, ImGuiKey_RightArrow})
        {
            press(key);
        }
        check(!enabled && !multi.m_is_expanded && multi.m_value.empty() && selected == "0", "Keyboard activated a mouse-only control");
        check(ImGui::GetActiveID() == 0 && ImGui::GetCurrentContext()->OpenPopupStack.empty(), "Keyboard focused an input or opened a dropdown");
        click(draw, positions[0]);
        check(enabled, "Mouse could not toggle the switch");
        press(ImGuiKey_Enter);
        press(ImGuiKey_Space);
        check(enabled, "Keyboard activated a previously clicked switch");

        click(draw, positions[1]);
        settle(draw);
        check(!ImGui::GetCurrentContext()->OpenPopupStack.empty(), "Mouse could not open a dropdown");
        for (const ImGuiKey key : {ImGuiKey_DownArrow, ImGuiKey_UpArrow, ImGuiKey_End, ImGuiKey_Home, ImGuiKey_PageDown, ImGuiKey_PageUp, ImGuiKey_Enter, ImGuiKey_Space, ImGuiKey_Tab, ImGuiKey_Escape})
        {
            press(key);
            check(selected == "0" && !ImGui::GetCurrentContext()->OpenPopupStack.empty(), "Keyboard changed or closed a dropdown");
        }
        click(draw, positions[1]);
        settle(draw);
        check(ImGui::GetCurrentContext()->OpenPopupStack.empty(), "Mouse could not close a dropdown");

        for (const int index : {4, 5})
        {
            click(draw, positions[index]);
            const double        current_slider = slider;
            const std::uint32_t current_color  = color.m_value;
            for (const ImGuiKey key : {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_PageDown, ImGuiKey_PageUp, ImGuiKey_Home, ImGuiKey_End})
            {
                press(key);
            }
            check(slider == current_slider && color.m_value == current_color, "Keyboard adjusted a slider or color picker");
        }

        click(draw, positions[2]);
        const ImGuiID text_id = ImGui::GetActiveID();
        check(text_id != 0, "Mouse could not focus text input");
        press(ImGuiKey_Tab);
        io.AddKeyEvent(ImGuiMod_Shift, true);
        press(ImGuiKey_Tab);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        frame(draw);
        check(ImGui::GetActiveID() == text_id, "Tab or Shift+Tab moved text input focus");
        press(ImGuiKey_End);
        io.AddInputCharactersUTF8("d");
        frame(draw);
        check(text == "abcd", "Text typing or cursor movement stopped working");

        click(draw, positions[3]);
        check(ImGui::GetActiveID() != 0, "Mouse could not focus numeric input");
        for (const ImGuiKey key : {ImGuiKey_UpArrow, ImGuiKey_DownArrow})
        {
            press(key);
            press(ImGuiKey_Enter);
            check(number == 5, "Arrow keys stepped a numeric input");
            click(draw, positions[3]);
        }
        const auto edit_number = [&](const char* input)
        {
            click(draw, positions[3]);
            io.AddKeyEvent(ImGuiMod_Ctrl, true);
            press(ImGuiKey_A);
            io.AddKeyEvent(ImGuiMod_Ctrl, false);
            frame(draw);
            io.AddInputCharactersUTF8(input);
            frame(draw);
        };
        edit_number("12");
        press(ImGuiKey_Escape);
        check(number == 5, "Escape submitted an unconfirmed numeric edit");
        edit_number("12");
        press(ImGuiKey_Enter);
        check(number == 12, "Numeric typing or Enter submission stopped working");
        integer_input = true;
        for (const char* input : {"1.9", "1e2"})
        {
            edit_number(input);
            press(ImGuiKey_Enter);
            check(number == 12, "Non-inline integer input accepted a fractional or scientific value");
        }
        edit_number("-7");
        press(ImGuiKey_Enter);
        check(number == -7, "Non-inline integer input rejected an integer");
        press(ImGuiKey_Escape);

        focus_text = true;
        frame(draw);
        frame(draw);
        check(ImGui::GetActiveID() == text_input_id, "Programmatic input focus stopped working");
        press(ImGuiKey_Escape);

        const bool was_visible = ui::menu::g_is_visible;
        ui::menu::g_is_visible = true;
        settle(ui::render);
        for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
        {
            if (window->Active && !window->IsFallbackWindow)
            {
                check((window->Flags & ImGuiWindowFlags_NoNav) == ImGuiWindowFlags_NoNav, "A UI window still allows native keyboard navigation");
            }
        }
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        io.AddKeyEvent(ImGuiKey_Tab, true);
        frame(ui::render);
        check(ImGui::GetCurrentContext()->NavWindowingTarget == nullptr, "Ctrl+Tab started UI window navigation");
        io.AddKeyEvent(ImGuiKey_Tab, false);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        frame(ui::render);
        ui::menu::g_is_visible = was_visible;
    }

    void regression_review_clip()
    {
        const ImGuiBackendFlags backend_flags  = ImGui::GetIO().BackendFlags;
        ImGui::GetIO().BackendFlags           |= ImGuiBackendFlags_RendererHasVtxOffset;
        for (const int count : {100, 17000})
        {
            frame([count]()
            {
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({300, 300});
                ImGui::Begin("review_clip", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ImDrawList&             list           = *ImGui::GetWindowDrawList();
                const ImVec2            start          = ImGui::GetCursorScreenPos();
                int                     original_count = 0;
                std::vector<ImDrawVert> original       = {};
                {
                    ui::common::panel_clip_scope clip = {
                        start, {start.x + 200, start.y + 200},
                         10
                    };
                    list.AddImage(2, {start.x, start.y + 190}, {start.x + 200, start.y + 200});
                    for (int index = 0; index < count; ++index)
                    {
                        list.AddRectFilled({start.x + 20, start.y + 20}, {start.x + 30, start.y + 30}, ui::common::text);
                    }
                    int callback_data = 123;
                    list.AddCallback([](const ImDrawList*, const ImDrawCmd*) {}, &callback_data, sizeof(callback_data));
                    original_count = list.VtxBuffer.Size;
                    original.assign(list.VtxBuffer.begin(), list.VtxBuffer.end());
                    ui::common::track_draw_list();
                }
                check(list.VtxBuffer.Size > original_count && list.VtxBuffer.Size < original_count + 100, "Rounded clipping rebuilt unaffected geometry");
                check(std::memcmp(list.VtxBuffer.Data, original.data(), original.size() * sizeof(ImDrawVert)) == 0, "Rounded clipping replaced shared source vertices");
                for (const ImDrawCmd& command : list.CmdBuffer)
                {
                    if (command.UserCallback)
                    {
                        check(command.UserCallbackDataOffset >= 0 && *reinterpret_cast<const int*>(list._CallbacksDataBuf.Data + command.UserCallbackDataOffset) == 123, "Rounded clipping changed callback storage");
                    }
                    for (unsigned int index = command.IdxOffset; index < command.IdxOffset + command.ElemCount; ++index)
                    {
                        check(command.VtxOffset + list.IdxBuffer[index] < static_cast<unsigned int>(list.VtxBuffer.Size), "Rounded clipping produced an invalid vertex offset");
                    }
                }
                ImGui::End();
            });
        }
        ImGui::GetIO().BackendFlags = backend_flags;
    }

    void regression_config_order()
    {
        using json = nlohmann::ordered_json;

        const auto keys = [](const json& value)
        {
            std::vector<std::string> result = {};
            for (json::const_iterator entry = value.begin(); entry != value.end(); ++entry)
            {
                result.push_back(entry.key());
            }
            return result;
        };
        const auto settings = []() -> ui::setting_list
        {
            return {std::make_shared<ui::boolean_setting>("Zulu"), std::make_shared<ui::boolean_setting>("Alpha")};
        };
        const std::shared_ptr<ui::configurable_setting> group  = std::make_shared<ui::configurable_setting>("Group");
        group->m_settings                                      = settings();
        const std::shared_ptr<ui::togglable_setting> togglable = std::make_shared<ui::togglable_setting>("Togglable");
        togglable->m_settings                                  = settings();
        const std::shared_ptr<ui::choice_setting> choice       = std::make_shared<ui::choice_setting>("Choice");
        choice->m_active                                       = "Zulu";
        choice->m_modes                                        = {
            { "Zulu", settings()},
            {"Alpha", settings()}
        };

        std::vector<ui::category> original = std::move(ui::g_categories);
        ui::g_categories                   = {
            { "Zulu", ui::icon_id::icon_misc, {{.m_name = "Zulu", .m_settings = {group, std::make_shared<ui::button_setting>("Button"), togglable, choice, std::make_shared<ui::bind_setting>("Bind")}}, {.m_name = "Alpha"}}},
            {"Alpha", ui::icon_id::icon_misc,                                                                                                                                                                              {}}
        };
        const std::string snapshot = ui::config::encode_snapshot();
        const json        document = json::parse(snapshot);
        check(keys(document) == std::vector<std::string>{"categories", "hud"}, "Configuration fields lost their insertion order");
        check(keys(document.at("categories")) == std::vector<std::string>{"Zulu", "Alpha"}, "Configuration categories do not follow menu order");
        const json& modules = document.at("categories").at("Zulu").at("modules");
        check(keys(modules) == std::vector<std::string>{"Zulu", "Alpha"}, "Configuration modules do not follow menu order");
        check(keys(modules.at("Zulu")) == std::vector<std::string>{"enabled", "settings"}, "Module fields lost their insertion order");
        const json& stored = modules.at("Zulu").at("settings");
        check(keys(stored) == std::vector<std::string>{"Group", "Togglable", "Choice", "Bind"}, "Configuration settings do not follow menu order or retained a button");
        check(keys(stored.at("Group")) == std::vector<std::string>{"type", "settings"}, "Group fields lost their insertion order");
        check(keys(stored.at("Group").at("settings")) == std::vector<std::string>{"Zulu", "Alpha"}, "Configurable children do not follow menu order");
        check(keys(stored.at("Togglable").at("settings")) == std::vector<std::string>{"Zulu", "Alpha"}, "Togglable children do not follow menu order");
        check(keys(stored.at("Choice")) == std::vector<std::string>{"type", "active", "modes"}, "Choice fields lost their insertion order");
        const json& modes = stored.at("Choice").at("modes");
        check(keys(modes) == std::vector<std::string>{"Zulu", "Alpha"}, "Choice modes do not follow menu order");
        for (const json& mode : modes)
        {
            check(keys(mode) == std::vector<std::string>{"Zulu", "Alpha"}, "Choice children do not follow menu order");
        }
        check(keys(stored.at("Bind")) == std::vector<std::string>{"type", "key", "action", "modifiers"}, "Binding fields lost their insertion order");

        std::vector<std::string> components = {};
        for (const ui::hud::component& component : ui::g_hud_components)
        {
            components.push_back(component.m_id);
            const json& entry = document.at("hud").at(component.m_id);
            check(keys(entry) == std::vector<std::string>{"enabled", "z_index", "alignment"}, "HUD fields lost their insertion order");
            check(keys(entry.at("alignment")) == std::vector<std::string>{"horizontal", "vertical", "x", "y"}, "HUD alignment fields lost their insertion order");
        }
        check(keys(document.at("hud")) == components, "Configuration HUD components do not follow catalog order");

        static_cast<ui::boolean_setting&>(*group->m_settings.front()).m_value = true;
        choice->m_active                                                      = "Alpha";
        const nlohmann::json legacy                                           = nlohmann::json::parse(snapshot);
        std::istringstream   input                                            = std::istringstream(legacy.dump());
        ui::config::decode_snapshot(input);
        check(ui::config::encode_snapshot() == snapshot, "Loading an alphabetically ordered configuration did not restore values and menu order");
        ui::g_categories = std::move(original);
    }

    void regression_config_format()
    {
        using json = nlohmann::ordered_json;

        const std::string snapshot = ui::config::encode_snapshot();
        const json        document = json::parse(snapshot);
        check(!document.contains("version"), "Configuration retained the removed version field");
        for (const json& version : {json(1), json(2), json("ignored"), json(nullptr)})
        {
            json legacy              = document;
            legacy["version"]        = version;
            std::istringstream input = std::istringstream(legacy.dump());
            ui::config::decode_snapshot(input);
            check(ui::config::encode_snapshot() == snapshot, "Loading still depends on the removed version field");
        }

        std::array<json, 4> malformed_documents = {json::array(), json(nullptr), document, document};
        malformed_documents[2]["categories"]    = json::array();
        malformed_documents[3]["hud"]           = json::array();
        for (const json& malformed : malformed_documents)
        {
            std::istringstream input = std::istringstream(malformed.dump());
            rejects([&]()
            {
                ui::config::decode_snapshot(input);
            });
            check(ui::config::encode_snapshot() == snapshot, "Invalid configuration structure partially changed the model");
        }
    }

    void regression_config_safety(const std::filesystem::path& directory)
    {
        const std::filesystem::path configs = directory / "config_safety";
        ui::config::init(configs);
        check(ui::config::save("review_b1r13t") && ui::config::save("review_170i17"), "Cannot save colliding-name fixtures");
        const std::vector<ui::config::config_entry> entries = ui::config::entries();
        check(entries.size() == 2 && entries[0].m_ui_id != entries[1].m_ui_id, "Configuration names shared a UI identity");
        check(ui::config::save("000"), "Cannot insert a configuration before existing entries");
        ui::config::refresh(true);
        for (const ui::config::config_entry& entry : entries)
        {
            const auto found = std::ranges::find(ui::config::entries(), entry.m_filename, &ui::config::config_entry::m_filename);
            check(found != ui::config::entries().end() && found->m_ui_id == entry.m_ui_id, "Refresh changed an existing configuration identity");
            check(ui::config::load(entry.m_filename), "A colliding-name configuration could not be loaded");
        }
        ui::menu::init_config_page();
        const auto draw = []()
        {
            ui::menu::render_config_page(true);
        };
        settle(draw);
        const ImGuiWindow* parent = ImGui::FindWindowByName("##configs");
        const ImGuiWindow* list   = nullptr;
        for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
        {
            if (window->ParentWindow == parent && window->Active)
            {
                list = window;
            }
        }
        check(list != nullptr, "Configuration identity test list is missing");
        for (std::size_t index = 0; index < entries.size(); ++index)
        {
            click(draw, {list->Pos.x + ui::common::scaled(20), list->DC.CursorStartPos.y + ui::common::scaled(37 * static_cast<float>(index + 1) + 17)});
            check(ui::config::selected_file() == entries[index].m_filename, "Colliding configuration buttons loaded the wrong file");
        }

        const std::filesystem::path invalid_name = configs / (std::wstring(1, static_cast<wchar_t>(0xD800)) + L".json");
        const HANDLE                invalid      = CreateFileW(invalid_name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(invalid != INVALID_HANDLE_VALUE, "Cannot create invalid UTF-16 filename fixture");
        CloseHandle(invalid);
        ui::config::refresh(true);
        check(!ui::config::last_error().empty(), "Invalid filename did not produce a directory error");
        check(DeleteFileW(invalid_name.c_str()), "Cannot remove invalid filename fixture");
        ui::config::refresh(true);

        const std::filesystem::path target   = configs / entries.front().m_filename;
        const std::string           snapshot = ui::config::encode_snapshot();
        const HANDLE                writer   = CreateFileW(target.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(writer != INVALID_HANDLE_VALUE, "Cannot open concurrent writer fixture");
        const bool loaded = ui::config::load(entries.front().m_filename);
        CloseHandle(writer);
        check(!loaded && ui::config::encode_snapshot() == snapshot, "Loading allowed a concurrent writer or changed the model");
        const HANDLE reader = CreateFileW(target.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(reader != INVALID_HANDLE_VALUE, "Cannot lock replacement fixture");
        const bool saved = ui::config::save(entries.front().m_name);
        CloseHandle(reader);
        check(!saved && ui::config::load(entries.front().m_filename), "Locked replacement succeeded or damaged the original configuration");
        check(ui::config::encode_snapshot() == snapshot, "Failed replacement changed the previous configuration");
        std::filesystem::create_directory(configs / "folder.json");
        check(!ui::config::load("folder.json") && !ui::config::load("000.json:stream.json"), "Loading accepted a directory or alternate data stream");
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(configs))
        {
            check(entry.path().extension() == ".json", "Failed save left a temporary file behind");
        }
        ui::config::init(ui::get_context().get_configs_directory());
        ui::menu::init_config_page();
    }

    void regression_callback_catalog()
    {
        std::vector<ui::category> original = std::move(ui::g_categories);
        ui::init_runtime();
        int                        calls    = 0;
        std::weak_ptr<ui::setting> lifetime = {};
        {
            const std::shared_ptr<ui::button_setting> button = std::make_shared<ui::button_setting>("Replace catalog");
            button->m_callback                               = [&]()
            {
                ui::g_categories.clear();
                ++calls;
            };
            lifetime         = button;
            ui::g_categories = {
                {"Callback catalog", ui::icon_id::icon_misc, {{.m_name = "Button", .m_is_enabled = true, .m_is_expanded = true, .m_settings = {button}}}}
            };
        }
        ui::menu::category_panel_state panel = {
            .m_position    = {20, 20},
            .m_is_expanded = true
        };
        unsigned int order = 0;
        const auto   draw  = [&]()
        {
            if (!ui::g_categories.empty())
            {
                ui::menu::render_category_panel(ui::g_categories.front(), panel, order, false, true);
            }
        };
        settle(draw);
        const ImGuiWindow* window = ImGui::FindWindowByID(panel.m_scroll_window_id);
        check(window != nullptr, "Callback button panel is missing");
        click(draw, {window->Pos.x + ui::common::scaled(30), window->DC.CursorStartPos.y + ui::common::scaled(ui::common::module_height + 19)});
        check(calls == 1 && ui::g_categories.empty() && lifetime.expired(), "Button callback did not safely destroy its catalog");

        const auto update = []()
        {
            ui::update_module_input(true, false, false);
        };
        {
            const std::shared_ptr<ui::key_setting> key = std::make_shared<ui::key_setting>("Key");
            key->m_bound_key                           = ImGuiKey_F8;
            ui::g_categories                           = {
                {"Callback catalog", ui::icon_id::icon_misc, {{.m_name = "Key", .m_is_enabled = true, .m_settings = {key}}}}
            };
            ui::module& module = ui::g_categories.front().m_modules.front();
            module.m_key_actions.push_back({key, [&]()
            {
                ui::g_categories.clear();
                ++calls;
            }});
            module.m_key_actions.push_back({key, [&]()
            {
                ++calls;
            }});
        }
        frame(update);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F8, true);
        frame(update);
        check(calls == 3 && ui::g_categories.empty(), "Key callbacks invalidated input traversal or their callable storage");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F8, false);
        frame(update);
        ui::g_categories = {
            {"Callback catalog", ui::icon_id::icon_misc, {{.m_name = "Bound"}, {.m_name = "Following"}}}
        };
        ui::init_runtime([&](std::string_view category, std::string_view module, bool)
        {
            ui::g_categories.clear();
            ui::init_runtime();
            check(category == "Callback catalog" && module == "Bound", "Module callback received dangling names");
            ++calls;
        });
        const std::shared_ptr<ui::bind_setting> bind          = std::make_shared<ui::bind_setting>("Bind");
        bind->m_bound_key                                     = ImGuiKey_F8;
        ui::g_categories.front().m_modules.front().m_settings = {bind};
        frame(update);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F8, true);
        frame(update);
        check(calls == 4 && ui::g_categories.empty(), "Module callback invalidated catalog traversal");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F8, false);
        frame(update);
        ui::g_categories = std::move(original);
        ui::init_runtime(ui::hud::notify_module);
    }

    void regression_capture_queued_input()
    {
        std::vector<ui::category> original = std::move(ui::g_categories);
        ui::init_runtime();
        ImGuiIO& io = ImGui::GetIO();
        for (const ImGuiKey key : {ImGuiKey_Insert, ImGuiKey_MouseX1})
        {
            int                                    calls    = 0;
            const std::shared_ptr<ui::key_setting> action   = std::make_shared<ui::key_setting>("Action");
            action->m_bound_key                             = key;
            const std::shared_ptr<ui::bind_setting> binding = std::make_shared<ui::bind_setting>("Bind");
            binding->m_bound_key                            = key;
            ui::g_categories                                = {
                {"Queued capture", ui::icon_id::icon_misc, {{.m_name = "Action", .m_is_enabled = true, .m_settings = {action}, .m_key_actions = {{action, [&calls]()
            { ++calls; }}}},
                                                            {.m_name = "Bound", .m_settings = {binding}}}}
            };
            ui::bind_setting captured     = ui::bind_setting("Capture");
            bool             menu_visible = true;
            ImVec2           button       = {};
            const auto       draw         = [&]()
            {
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({400, 120});
                ImGui::Begin("queued_capture", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
                const ImVec2 start = ImGui::GetCursorScreenPos();
                button             = {start.x + 10, start.y + 10};
                ui::settings::render_bind(captured);
                captured.m_is_mounted = true;
                ImGui::End();
                ui::widgets::update_key_capture(true);
                const bool blocked = ui::widgets::is_key_capture_blocking_input();
                if (!blocked && ui::is_input_pressed(key))
                {
                    menu_visible = !menu_visible;
                }
                ui::update_module_input(!blocked, blocked, menu_visible);
            };
            settle(draw);
            click(draw, button);
            frame(draw);
            check(ui::widgets::is_key_capturing(), "Queued capture fixture did not start capture");
            ui::submit_key_press(ImGuiKey_LeftCtrl);
            io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
            io.AddKeyEvent(ImGuiKey_LeftCtrl, false);
            ui::submit_key_press(key);
            if (key == ImGuiKey_Insert)
            {
                io.AddKeyEvent(key, true);
                io.AddKeyEvent(key, false);
            }
            else
            {
                io.AddMouseButtonEvent(key - ImGuiKey_MouseLeft, true);
                io.AddMouseButtonEvent(key - ImGuiKey_MouseLeft, false);
            }
            for (int index = 0; index < 12; ++index)
            {
                frame(draw);
                check(menu_visible && calls == 0 && !ui::g_categories.front().m_modules.back().m_is_enabled, "A queued capture press replayed as a menu, key action or module activation");
            }
            check(captured.m_bound_key == key && !ui::widgets::is_key_capturing(), "Queued capture lost its original key");
            if (key == ImGuiKey_Insert)
            {
                io.AddKeyEvent(key, true);
                frame(draw);
                io.AddKeyEvent(key, false);
            }
            else
            {
                io.AddMouseButtonEvent(key - ImGuiKey_MouseLeft, true);
                frame(draw);
                io.AddMouseButtonEvent(key - ImGuiKey_MouseLeft, false);
            }
            frame(draw);
            check(!menu_visible && calls == 1 && ui::g_categories.front().m_modules.back().m_is_enabled, "Capture suppression swallowed a later independent press");
            ui::widgets::clear_key_capture_state();
        }
        ui::g_categories = std::move(original);
        ui::init_runtime(ui::hud::notify_module);
    }

    void regression_layout_cache_lifetime()
    {
        const std::shared_ptr<ui::boolean_setting> live       = std::make_shared<ui::boolean_setting>("Live height");
        std::size_t                                warm_bytes = 0;
        ImGuiID                                    expired_id = 0;
        ImGuiID                                    live_id    = 0;
        ImGuiID                                    reveal_id  = 0;
        for (int index = 0; index < 1440; ++index)
        {
            const std::shared_ptr<ui::choose_setting> temporary = std::make_shared<ui::choose_setting>("Temporary height " + std::to_string(index));
            temporary->m_choices                                = {"First", "Second"};
            temporary->m_value                                  = "First";
            frame([&]()
            {
                ui::widgets::collect_widget_state();
                ui::settings::collect_cached_state();
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({400, 240});
                ImGui::Begin("layout_cache_lifetime", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ImGuiStorage& storage  = *ImGui::GetStateStorage();
                const ImGuiID sentinel = ImGui::GetID("host_owned");
                storage.SetInt(sentinel, 77);
                ui::settings::render_settings({live, temporary});
                ui::common::push_id(live->m_name);
                live_id = ImGui::GetID("row_height");
                ImGui::PopID();
                if (index == 0)
                {
                    ui::common::push_id(temporary->m_name);
                    expired_id = ImGui::GetID("row_height");
                    ImGui::PopID();
                }
                const ui::common::reveal_block block = ui::common::begin_reveal("measured_height", true, 200, 30);
                reveal_id                            = block.m_height_id;
                if (block.m_is_visible)
                {
                    ImGui::Dummy({200, 30});
                }
                ui::common::end_reveal(block);
                check(storage.Data.Size == 1 && storage.GetInt(sentinel) == 77, "UI height or dropdown caches accumulated in host window storage");
                ImGui::End();
            });
            if (index == 719)
            {
                warm_bytes = g_allocated;
            }
        }
        check(g_allocated <= warm_bytes + 65536, "Dynamic setting height memory kept growing after cache collection");
        check(ui::common::cached_height(expired_id, -1) == -1, "An unused setting height survived cache collection");
        check(ui::common::cached_height(live_id, -1) > 0 && ui::common::cached_height(reveal_id, -1) == 30, "Cache collection removed a live row or reveal height");
        ui::settings::clear_cached_state();
        check(ui::common::cached_height(live_id, -1) == -1 && ui::common::cached_height(reveal_id, -1) == -1, "UI reset retained layout heights");
    }

    void regression_color_alpha_preview()
    {
        ui::color_setting color = ui::color_setting("Alpha preview");
        color.m_is_expanded     = true;
        const auto draw         = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({320, 220});
            ImGui::Begin("color_alpha_preview", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            ImGuiWindow* parent = ImGui::GetCurrentWindow();
            ui::settings::render_color(color);
            color.m_is_mounted        = true;
            const ImGuiWindow* picker = nullptr;
            for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
            {
                if (window->ParentWindow == parent && window->LastFrameActive == ImGui::GetFrameCount())
                {
                    picker = window;
                }
            }
            check(picker != nullptr, "Alpha preview picker was not rendered");
            const float       height    = ui::common::scaled(ui::common::body_size * 8);
            const float       bar_width = ui::common::scaled(8);
            const float       gap       = ui::common::scaled(ui::common::body_size * 0.75f);
            const ImVec2      start     = {picker->Pos.x, picker->Pos.y + ui::common::scaled(8)};
            const float       width     = picker->Size.x - 2 * (bar_width + gap);
            const ImVec2      end       = {start.x + width, start.y + height};
            bool              found     = false;
            const ImDrawList& list      = *picker->DrawList;
            for (int index = 0; index + 7 < list.VtxBuffer.Size; ++index)
            {
                const ImDrawVert* vertices = list.VtxBuffer.Data + index;
                if (vertices[0].pos.x != start.x || vertices[0].pos.y != start.y || vertices[2].pos.x != end.x || vertices[2].pos.y != end.y || vertices[4].pos.x != start.x || vertices[4].pos.y != start.y || vertices[6].pos.x != end.x || vertices[6].pos.y != end.y)
                {
                    continue;
                }
                found = true;
                check(vertices[0].col == ui::common::text && vertices[1].col == IM_COL32(255, 0, 0, 255), "SV colors incorrectly depend on the selected alpha");
                check(vertices[4].col == 0 && vertices[5].col == 0 && vertices[6].col == IM_COL32(0, 0, 0, 255) && vertices[7].col == IM_COL32(0, 0, 0, 255), "SV black gradient applies the selected alpha more than once");
                break;
            }
            check(found, "SV preview gradient geometry is missing");
            ImGui::End();
        };
        for (const std::uint32_t alpha : {255u, 128u, 0u})
        {
            color.m_value = (alpha << 24) | 0xFF0000u;
            settle(draw);
            check(color.m_value == ((alpha << 24) | 0xFF0000u), "Rendering the SV preview changed the selected alpha");
        }
    }

    void regression_extension_callback_lifetime()
    {
        std::vector<ui::category>  original              = std::move(ui::g_categories);
        std::weak_ptr<ui::setting> lifetime              = {};
        std::weak_ptr<int>         callback_lifetime     = {};
        bool                       alive_during_callback = false;
        bool                       callable_stayed_alive = false;
        bool                       destroy_on_draw       = false;
        int                        draw_count            = 0;
        int                        captured_draw_count   = 0;
        std::function<void()>      saved_disable         = {};
        {
            const std::shared_ptr<ui::boolean_setting> enabled = std::make_shared<ui::boolean_setting>("Enabled");
            enabled->m_value                                   = true;
            const std::shared_ptr<ui::togglable_setting> group = std::make_shared<ui::togglable_setting>("Custom header");
            group->m_settings                                  = {enabled, std::make_shared<ui::boolean_setting>("Flag")};
            group->m_is_expanded                               = true;
            lifetime                                           = group;
            std::shared_ptr<int> token                         = std::make_shared<int>(0);
            callback_lifetime                                  = token;
            group->m_control                                   = [&, token = std::move(token), calls = 0](std::string_view, const std::function<void()>& disable, float width) mutable
            {
                ++draw_count;
                captured_draw_count = ++calls;
                ImGui::Dummy({width, ui::common::scaled(ui::common::setting_height)});
                if (destroy_on_draw)
                {
                    const std::shared_ptr<ui::togglable_setting> active = std::dynamic_pointer_cast<ui::togglable_setting>(lifetime.lock());
                    saved_disable                                       = disable;
                    active->m_settings.clear();
                    const std::weak_ptr<int> observer     = token;
                    bool&                    stayed_alive = callable_stayed_alive;
                    active->m_control                     = {};
                    stayed_alive                          = !observer.expired();
                    if (!stayed_alive)
                    {
                        return;
                    }
                    ui::g_categories.clear();
                    alive_during_callback = lifetime.use_count() > 1;
                    disable();
                }
            };
            ui::g_categories = {
                {  "Control callback", ui::icon_id::icon_misc, {{.m_name = "Custom", .m_is_expanded = true, .m_settings = {group}}}},
                {"Following category", ui::icon_id::icon_misc,                                                                   {}}
            };
        }
        ui::menu::init_click_gui();
        const bool was_visible = ui::menu::g_is_visible;
        ui::menu::g_is_visible = true;
        const auto draw_menu   = []()
        {
            ui::menu::render_click_gui(true);
        };
        settle(draw_menu);
        const std::string  name   = ui::common::window_name("##category_", "Control callback");
        const ImGuiWindow* window = ImGui::FindWindowByName(name.c_str());
        check(window != nullptr, "Control lifetime category is missing");
        click(draw_menu, {window->Pos.x + 10, window->Pos.y + 10}, ImGuiMouseButton_Right);
        settle(draw_menu);
        destroy_on_draw = true;
        frame(draw_menu);
        check(draw_count > 1 && captured_draw_count == draw_count, "Custom control lost its mutable callback state across frames");
        check(callable_stayed_alive && callback_lifetime.expired(), "Custom control callable was not released after its invocation completed");
        check(alive_during_callback && lifetime.expired() && ui::g_categories.empty() && saved_disable, "Custom control callback did not safely replace its catalog");
        saved_disable();
        saved_disable          = {};
        ui::g_categories       = std::move(original);
        ui::menu::g_is_visible = was_visible;
        ui::menu::init_click_gui();
    }

    void regression(const std::filesystem::path& directory)
    {
        regression_capture_queued_input();
        regression_layout_cache_lifetime();
        regression_color_alpha_preview();
        regression_extension_callback_lifetime();
        regression_menu_state(directory);
        regression_config_safety(directory);
        regression_config_order();
        regression_config_format();
        regression_callback_catalog();
        regression_category_scrollbar();
        regression_config_scrollbar(directory);
        regression_review_models();
        regression_review_layout();
        regression_no_keyboard_navigation();
        regression_review_clip();
        frame([]()
        {
            ImGui::Begin("identity");
            ui::common::push_id("Alpha###same");
            const ImGuiID first = ImGui::GetID("item");
            ImGui::PopID();
            ui::common::push_id("Beta###same");
            const ImGuiID second = ImGui::GetID("item");
            ImGui::PopID();
            ImGui::End();
            check(first != second, "Literal names collided");
        });
        check(ui::common::window_name("##category_", "Alpha###same") != ui::common::window_name("##category_", "Beta###same"), "Window names collided");

        regression_demo_catalog();
        regression_setting_names();
        regression_dynamic_catalog();
        regression_module_button();
        regression_button();
        regression_module_expand_controls();
        regression_togglable_header();
        regression_boolean_alignment();
        regression_animation_curves();
        regression_animation_retargeting();
        regression_animation_clock();
        regression_bind_action_timing();
        regression_category_timing();
        regression_category_toggle_symmetry();
        regression_slider_text_submission();
        regression_slider_smoothing();
        regression_color_smoothing();
        regression_demo_dropdown();
        regression_dropdown_target_lifetime();
        regression_render_animation_clock();
        regression_empty_multi_choose();
        regression_mouse_key_capture();

        ui::module&                          module   = ui::g_categories.front().m_modules.front();
        ui::setting_list                     original = module.m_settings;
        std::shared_ptr<ui::boolean_setting> shared   = std::make_shared<ui::boolean_setting>("Shared");
        std::shared_ptr<ui::choice_setting>  mode     = std::make_shared<ui::choice_setting>("Mode");
        mode->m_modes                                 = {
            {"A", {shared}},
            {"B", {shared}}
        };
        module.m_settings = {mode};
        rejects(ui::validate_catalog);
        module.m_settings            = std::move(original);
        ui::hud::component duplicate = ui::g_hud_components.front();
        duplicate.m_id               = "duplicate";
        ui::g_hud_components.push_back(duplicate);
        rejects(ui::validate_catalog);
        ui::g_hud_components.pop_back();
        ui::validate_catalog();
        ui::g_hud_components.back().m_is_singleton = false;
        check(!ui::add_component(ui::g_hud_components.back().m_id), "Add pretended to create a second instance");
        ui::g_hud_components.back().m_is_singleton = true;

        ui::color_setting& color   = static_cast<ui::color_setting&>(*ui::g_categories[3].m_modules[0].m_settings[0]);
        color.m_is_expanded        = true;
        const std::string snapshot = ui::config::encode_snapshot();
        color.m_is_expanded        = false;
        color.m_value              = 0;
        std::istringstream input   = std::istringstream(snapshot);
        ui::config::decode_snapshot(input);
        check(!color.m_is_expanded, "Setting snapshot restored UI expansion state");
        check(ui::config::encode_snapshot() == snapshot, "Setting snapshot round trip changed values");
        nlohmann::json malformed                     = nlohmann::json::parse(snapshot);
        malformed["hud"]["notifications"]["z_index"] = -1;
        std::istringstream bad_input                 = std::istringstream(malformed.dump());
        rejects([&]()
        {
            ui::config::decode_snapshot(bad_input);
        });
        check(ui::config::encode_snapshot() == snapshot, "Rejected snapshot partially changed the model");

        regression_bind_notifications();

        for (ui::hud::component& component : ui::g_hud_components)
        {
            ui::set_component_enabled(component, true);
        }
        for (const float scale : {1.0f, 1.25f, 2.0f})
        {
            ui::context host = ui::get_context();
            host.set_scale(scale);
            ui::set_context(host);
            ui::common::apply_style();
            for (int iteration = 0; iteration < 20; ++iteration)
            {
                frame([]()
                {
                    int index = 0;
                    for (ui::category& category : ui::g_categories)
                    {
                        for (ui::module& entry : category.m_modules)
                        {
                            ImGui::SetNextWindowPos({10, 10});
                            ImGui::SetNextWindowSize({360, 760});
                            const std::string name = "##smoke_" + std::to_string(index++);
                            ImGui::Begin(name.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
                            for (const std::shared_ptr<ui::setting>& setting : entry.m_settings)
                            {
                                setting->m_is_expanded = true;
                            }
                            ui::settings::render_settings(entry.m_settings);
                            ImGui::End();
                        }
                    }
                    ui::hud::render(true);
                    ui::hud::render_editor(true);
                });
            }
        }
        ui::context host = ui::get_context();
        host.set_scale(1);
        ui::set_context(host);
        ui::common::apply_style();

        double     value       = 5;
        double     maximum     = 10;
        bool       mounting    = true;
        ImVec2     click       = {};
        const auto draw_number = [&]()
        {
            ImGui::SetNextWindowPos({20, 20});
            ImGui::SetNextWindowSize({320, 140});
            ImGui::Begin("numeric", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            const ImVec2 start = ImGui::GetCursorScreenPos();
            click              = {start.x + ImGui::GetContentRegionAvail().x - 12, start.y + 27};
            ui::widgets::number_row("Value", value, nullptr, 0, maximum, "", true, mounting);
            ImGui::End();
        };
        frame(draw_number);
        mounting = false;
        maximum  = 100;
        frame(draw_number);
        ImGui::GetIO().AddMousePosEvent(click.x, click.y);
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame(draw_number);
        check(value > 50, "Mounted slider retained its old range");
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame(draw_number);

        int                   calls                 = 0;
        ui::module&           key_module            = ui::g_categories[1].m_modules[2];
        std::function<void()> callback              = std::move(key_module.m_key_actions.front().m_callback);
        key_module.m_key_actions.front().m_callback = [&]()
        {
            ++calls;
            throw 42;
        };
        ui::init_runtime([](std::string_view, std::string_view, bool)
        {
            throw std::runtime_error("expected presentation failure");
        });
        ui::set_module_enabled(key_module, true);
        ui::menu::g_is_visible = false;
        frame(ui::render);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F9, true);
        frame(ui::render);
        frame(ui::render);
        check(calls == 1 && key_module.m_is_enabled, "Throwing key action escaped or repeated");
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F9, false);
        frame(ui::render);
        key_module.m_key_actions.front().m_callback = std::move(callback);
        ui::init_runtime();

        constexpr ImGuiID clip     = 0xABC1;
        constexpr ImGuiID channel  = 0xABC2;
        constexpr ImGuiID sentinel = 0xABC3;
        iam_clip::begin(clip).key_float(channel, 0, 0).key_float(channel, 0.2f, 1).end();
        iam_play(clip, sentinel).pause();
        iam_tween_float(sentinel, channel, 0.9f, 0, iam_ease_preset(iam_ease_linear), iam_policy_cut, 0, 0);
        const ui::context animation_host = ui::get_context();
        const bool        lazy_init      = iam_is_lazy_init_enabled();
        ui::shutdown();
        check(iam_get_instance(sentinel).valid(), "UI shutdown destroyed a host-owned paused clip");
        ui::init(animation_host, demo::make_categories());
        check(iam_is_lazy_init_enabled() == lazy_init, "UI mounting changed the host's ImAnim lazy-init policy");
        check(iam_tween_float(sentinel, channel, 0.9f, 0, iam_ease_preset(iam_ease_linear), iam_policy_cut, 0, 0) == 0.9f, "UI remount cleared the host's tween pool");
        ui::common::reset_animation(sentinel, "live", 0.75f);
        ui::common::reset_color_animation(sentinel, "live", IM_COL32(51, 102, 153, 204));
        double      long_started = 0;
        std::size_t warm_bytes   = 0;
        for (int index = 0; index < 3600; ++index)
        {
            frame([&]()
            {
                check(ui::common::animate(sentinel, "live", 0.75f) == 0.75f, "GC removed a live tween");
                check(ui::common::animate_color(sentinel, "live", IM_COL32(51, 102, 153, 204), IM_COL32(0, 0, 0, 0)) == IM_COL32(51, 102, 153, 204), "GC removed a live color tween");
                if (index == 0)
                {
                    long_started = ui::common::animation_time();
                }
                const float expected = ease_out_quad(static_cast<float>((ui::common::animation_time() - long_started) / 100));
                check(std::abs(ui::common::animate(sentinel, "long", 1, 100) - expected) < 0.001f, "GC restarted a long-running animation");
                check(iam_get_instance(sentinel).valid(), "GC removed a referenced paused clip");
                for (int item = 0; item < 8; ++item)
                {
                    const ImGuiID temporary = static_cast<ImGuiID>(100000 + index * 8 + item);
                    ui::common::animate(temporary, "temporary", 1);
                    ui::common::animate_color(temporary, "temporary", IM_COL32(255, 255, 255, 255), IM_COL32(0, 0, 0, 0));
                }
                ImGui::SetNextWindowPos({20, 20});
                ImGui::SetNextWindowSize({400, 100});
                ImGui::Begin("temporary_bind", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
                ImGui::PushID(index);
                ui::bind_setting bind = ui::bind_setting("");
                bind.m_bound_key      = ImGuiKey_F6;
                ui::settings::render_bind(bind);
                ImGui::PopID();
                ImGui::End();
                ui::settings::collect_cached_state();
            });
            if (index == 1199)
            {
                warm_bytes = g_allocated;
            }
        }
        std::printf("GC allocated bytes: %zu -> %zu\n", warm_bytes, g_allocated);
        check(g_allocated <= warm_bytes + 65536, "Animation memory kept growing with historical IDs");
        std::puts("UI regressions passed");
    }
#endif
}

void* operator new(std::size_t size)
{
    return allocate(std::max(size, std::size_t(1)), nullptr);
}

void* operator new[](std::size_t size)
{
    return ::operator new(size);
}

void operator delete(void* pointer) noexcept
{
    release(pointer, nullptr);
}

void operator delete[](void* pointer) noexcept
{
    ::operator delete(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept
{
    ::operator delete(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept
{
    ::operator delete(pointer);
}

int main(int argc, char** argv)
{
    ImGui::SetAllocatorFunctions(allocate, release);
    ImGui::CreateContext();
    ImGuiIO& io                                       = ImGui::GetIO();
    io.DisplaySize                                    = {1280, 800};
    io.DeltaTime                                      = 1.0f / 60;
    io.IniFilename                                    = nullptr;
    io.LogFilename                                    = nullptr;
    io.BackendFlags                                  |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::GetPlatformIO().Renderer_TextureMaxWidth   = 4096;
    ImGui::GetPlatformIO().Renderer_TextureMaxHeight  = 4096;
    ImFont*     regular                               = io.Fonts->AddFontDefault();
    ui::context context                               = {};
    context.set_font(ui::font_weight::regular, regular);
    const bool bench = argc > 1 && std::string_view(argv[1]) == "--bench";
    if (!bench && argc > 1)
    {
        context.set_configs_directory(argv[1]);
    }
    int result = 0;
    try
    {
        io.ConfigFlags                  |= ImGuiConfigFlags_NavEnableKeyboard;
        const char host_ini[]            = "host.ini";
        const char host_log[]            = "host.log";
        io.IniFilename                   = host_ini;
        io.LogFilename                   = host_log;
        ImGuiStyle& style                = ImGui::GetStyle();
        style.WindowPadding              = {17.0f, 19.0f};
        const float host_scrollbar_size  = style.ScrollbarSize;
        ui::init(context, demo::make_categories());
        const ui::context& host = ui::get_context();
        check(host.get_font(ui::font_weight::light) == regular && host.get_font(ui::font_weight::regular) == regular && host.get_font(ui::font_weight::medium) == regular && host.get_font(ui::font_weight::bold) == regular,
              "UI did not reuse the regular font for missing weights");
        ImFont      medium = {};
        ImFont      light  = {};
        ui::context fonts  = context;
        fonts.set_font(ui::font_weight::light, &light);
        fonts.set_font(ui::font_weight::medium, &medium);
        check(fonts.get_font(ui::font_weight::regular) == regular && fonts.get_font(ui::font_weight::bold) == &medium, "UI did not prefer medium for missing bold");
        fonts.set_font(ui::font_weight::regular, nullptr);
        check(fonts.get_font(ui::font_weight::regular) == &medium, "UI did not prefer medium for missing regular");
        fonts.set_font(ui::font_weight::medium, nullptr);
        check(fonts.get_font(ui::font_weight::regular) == &light, "UI did not fall back to light for missing regular and medium");
        fonts.set_font(ui::font_weight::light, nullptr);
        check(fonts.get_font(ui::font_weight::regular) == nullptr, "UI returned a font without any registrations");
        check(io.IniFilename == host_ini && io.LogFilename == host_log && (io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0, "UI initialization changed host ImGui options");
        check(style.WindowPadding.x == 17.0f && style.WindowPadding.y == 19.0f, "UI initialization changed the host style");
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        ui::set_scale(1.5f);
        check(ui::get_context().get_scale() == 1.5f, "UI did not apply the new scale");
        frame(ui::render);
        check(style.WindowPadding.x == 17.0f && style.WindowPadding.y == 19.0f && style.ScrollbarSize == host_scrollbar_size, "UI rendering left its style in the host context");
        check((io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0, "UI rendering changed host keyboard navigation");
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
        ui::set_scale(context.get_scale());
        // White-box tests also draw individual controls outside ui::render().
        ui::common::apply_style();
        if (bench)
        {
            benchmark();
        }
#ifndef UI_BASELINE
        else
        {
            check(!context.get_configs_directory().empty(), "Pass a scratch directory for persistence tests");
            regression(context.get_configs_directory());
        }
#endif
        ui::shutdown();
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        result = 1;
    }
    iam_pool_clear();
    iam_clip_shutdown();
    ImGui::DestroyContext();
    return result;
}
