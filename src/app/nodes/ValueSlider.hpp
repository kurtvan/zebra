// The one slider every setting uses: drag it, or click it and type the number. ImGui only; the
// words and numbers in its text box are in SliderText.hpp.
#pragma once

#include <imgui.h>

namespace gv::app {

/// What the mouse is doing with a slider this frame.
enum class SliderPress
{
    None,    //!< Nothing that concerns it.
    Waiting, //!< Down, but not moved far enough to drag: the value stays.
    Drag,    //!< Down and moved: the slider follows the pointer.
    Click    //!< Let go of this slider without dragging: type a number.
};

/// `movedFar`: the pointer has been past ImGui's drag threshold (on screen, so the canvas's zoom
/// doesn't change it) since the press. `heldSlider`: this slider had the press.
auto ReadSliderPress(bool mouseDown, bool movedFar, bool heldSlider) -> SliderPress;

struct ValueSliderSpec {
    const char* id; //!< The ImGui label.
    double min;
    double max;
    const char* format;              //!< What the slider shows.
    const char* unitFormat{nullptr}; //!< The words a typed number may carry; null: `format`'s.
    ImGuiSliderFlags flags{ImGuiSliderFlags_None};
    bool integer{false}; //!< Whole numbers only.
};

/// Draws the slider, or its text box while a number is typed. True when `value` changed: by
/// dragging, or once a typed number is confirmed (Enter, Tab or a click elsewhere).
auto DrawValueSlider(const ValueSliderSpec& spec, double& value) -> bool;

/// DrawValueSlider for a float setting.
auto DrawValueSlider(const char* id, float& value, float min, float max, const char* format)
    -> bool;

/// DrawValueSlider for a whole-number setting.
auto DrawValueSlider(const char* id, int& value, int min, int max) -> bool;

} // namespace gv::app
