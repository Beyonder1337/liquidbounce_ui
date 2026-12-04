#include "demo.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui/imgui.h>

#include "ui/catalog.h"

namespace demo
{
    std::vector<ui::category> make_categories()
    {
        const std::shared_ptr<std::uint64_t>   button_count = std::make_shared<std::uint64_t>(0);
        const std::shared_ptr<std::uint64_t>   key_count    = std::make_shared<std::uint64_t>(0);
        const std::shared_ptr<ui::key_setting> trigger_key  = ui::make_key("TriggerKey", ImGuiKey_F9);
        std::vector<std::string>               long_options = {};
        for (int index = 1; index <= 64; ++index)
        {
            long_options.push_back("Option " + std::to_string(index));
        }

        // clang-format off
        return {
            ui::make_category("Aimbot", ui::icon_id::icon_aimbot, {
                ui::make_module("Label", {
                    ui::make_label("Static label"),
                    ui::make_label("FrameCount", []() { return "Frame: " + std::to_string(ImGui::GetFrameCount()); }),
                }),
                ui::make_module("Button", {
                    ui::make_button("Trigger", [button_count]() { ++*button_count; }),
                    ui::make_label("TriggerCount", [button_count]() { return "Triggered: " + std::to_string(*button_count); }),
                }),
                ui::make_module("Boolean", {
                    ui::make_boolean("InitiallyOff"),
                    ui::make_boolean("InitiallyOn", true),
                    ui::make_boolean("IndependentFlag"),
                    ui::make_boolean("Long Boolean label for clipping", true),
                }),
                ui::make_module("Slider Float", {
                    ui::make_float("UnitInterval", 0.35f, 0, 1),
                    ui::make_float("Signed", -0.25f, -1, 1),
                    ui::make_float("SmallStep", 0.0004f, 0, 0.001f),
                    ui::make_float("InitiallyOutOfRange", 2, 0, 1),
                    ui::make_float("Distance", 2.5f, 0, 1000, "m"),
                    ui::make_float("FixedDomain", 0.5f, 0.5f, 0.5f),
                }),
                ui::make_module("Slider Int", {
                    ui::make_int("Positive", 12, 0, 100, "units"),
                    ui::make_int("Signed", -8, -20, 20),
                    ui::make_int("InitiallyOutOfRange", 150, 0, 100),
                    ui::make_int("FixedDomain", 4, 4, 4),
                }),
                ui::make_module("Range Float", {
                    ui::make_float_range("Interval", {0.25f, 0.75f}, 0, 1),
                    ui::make_float_range("EqualEndpoints", {0.5f, 0.5f}, 0, 1),
                    ui::make_float_range("Signed", {-1, 1}, -2, 2),
                    ui::make_float_range("InitiallyOutOfRange", {-2, 3}, -1, 1),
                    ui::make_float_range("Seconds", {0.25f, 0.75f}, 0, 1, "s"),
                    ui::make_float_range("FixedDomain", {0.5f, 0.5f}, 0.5f, 0.5f),
                }),
                ui::make_module("Range Int", {
                    ui::make_int_range("Interval", {2, 8}, 0, 10),
                    ui::make_int_range("EqualEndpoints", {4, 4}, 0, 10),
                    ui::make_int_range("Signed", {-5, 3}, -10, 10),
                    ui::make_int_range("InitiallyOutOfRange", {-20, 30}, -10, 10),
                    ui::make_int_range("Ticks", {2, 8}, 0, 20, "ticks"),
                    ui::make_int_range("FixedDomain", {4, 4}, 4, 4),
                }),
            }),
            ui::make_category("Misc", ui::icon_id::icon_misc, {
                ui::make_module("Text", {
                    ui::make_text("Empty"),
                    ui::make_text("Unicode", "测试 Unicode — Привет"),
                    ui::make_text("LongText", "A long editable value to check selection, scrolling and clipping."),
                }),
                ui::make_module("Bind", {ui::make_bind("Bind", ImGuiKey_F6)}, {.m_show_expand_control = true}),
                ui::make_module("Key", {
                    trigger_key,
                    ui::make_label("TriggerCount", [key_count]() { return "Triggered: " + std::to_string(*key_count); }),
                }, {
                    .m_key_actions = {{trigger_key, [key_count]() { ++*key_count; }}},
                }),
            }),
            ui::make_category("Player", ui::icon_id::icon_player, {
                ui::make_module("Choose", {
                    ui::make_choose("Options", {"Alpha", "Beta", "Gamma"}),
                    ui::make_choose("LongOptions", {"A long option to check clipping", "Another long option", "Short"}),
                    ui::make_choose("ScrollableOptions", std::move(long_options)),
                    ui::make_choose("NoOptions", {}),
                }),
                ui::make_module("MultiChoose", {
                    ui::make_multi_choose("Required", {"Alpha", "Beta", "GammaWithALongLabelForWrapping"}, {"Alpha"}, false),
                    ui::make_multi_choose("CanBeEmpty", {"One", "Two", "Three"}, {}, true),
                    ui::make_multi_choose("NoChoices", {}, {}, true),
                }),
                ui::make_module("Choice", {
                    ui::make_choice("Mode", {
                        {"Basic", {ui::make_boolean("ModeFlag", true), ui::make_float("ModeValue", 0.5f, 0, 1)}},
                        {"Nested", {ui::make_group("NestedGroup", {
                            ui::make_choose("Option", {"Alpha", "Beta"}),
                            ui::make_text("Text", "Nested value"),
                        })}},
                        {"Empty", {}},
                    }),
                    ui::make_choice("NoModes", {}),
                }),
            }),
            ui::make_category("Render", ui::icon_id::icon_render, {
                ui::make_module("Color", {
                    ui::make_color("Opaque", 0xFF4677FFu),
                    ui::make_color("Translucent", 0x804677FFu),
                    ui::make_color("Transparent", 0x004677FFu),
                }),
                ui::make_module("Configurable", {
                    ui::make_group("NestedGroup", {
                        ui::make_boolean("Flag", true),
                        ui::make_float("Value", 0.5f, 0, 1),
                        ui::make_group("Nested", {ui::make_text("Text", "Nested text")}),
                    }),
                    ui::make_group("CollapsedGroup", {ui::make_boolean("Flag")}),
                    ui::make_group("AlwaysExpanded", {
                        ui::make_boolean("Flag", true),
                        ui::make_float("Value", 0.5f, 0, 1),
                    }, {.m_hide_expand_control = true}),
                    ui::make_group("EmptyGroup", {}),
                }),
                ui::make_module("Togglable", {
                    ui::make_togglable("EnabledGroup", ui::make_boolean("Enabled", true), {
                        ui::make_boolean("Flag"),
                        ui::make_float("Value", 0.5f, 0, 1),
                    }),
                    ui::make_togglable("DisabledGroup", ui::make_boolean("Enabled"), {
                        ui::make_choose("Option", {"Alpha", "Beta"}),
                    }),
                    ui::make_togglable("SwitchOnly", ui::make_boolean("Enabled")),
                }),
            }),
            ui::make_category("World", ui::icon_id::icon_world, {
                ui::make_module("VECTOR2_F", {
                    ui::make_vector2_f("Zero", {}),
                    ui::make_vector2_f("Precision", {0.00001f, -0.125f}),
                }),
                ui::make_module("VECTOR3_F", {
                    ui::make_vector3_f("Origin", {}),
                    ui::make_vector3_f("Signed", {120, 64, -32}),
                    ui::make_vector3_f("Precision", {1.23456789f, 1e-12f, -0.125f}),
                }),
            }),
        };
        // clang-format on
    }
}
