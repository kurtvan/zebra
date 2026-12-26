// The one slider every setting uses (see ValueSlider.hpp): ImGui's own while it's dragged, and a
// text box with a strict number in it while it's typed into.

#include "app/nodes/ValueSlider.hpp"

#include "app/Help.hpp"
#include "app/nodes/SliderText.hpp"

#include <imgui_internal.h>

#include <cmath>
#include <cstdio>

namespace gv::app {

namespace {

/// The text box in the slider's place. True when a different number was confirmed.
auto DrawTypingBox(const ValueSliderSpec& spec, ImGuiID id, double& value) -> bool
{
    // Laid out as ImGui::SliderScalar lays the slider out, so nothing around it moves.
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 label = ImGui::CalcTextSize(spec.id, nullptr, true);
    const ImVec2 at = window->DC.CursorPos;
    const ImRect frame(
        at, ImVec2(at.x + ImGui::CalcItemWidth(), at.y + label.y + style.FramePadding.y * 2.f));
    const float labelWidth = label.x > 0.f ? style.ItemInnerSpacing.x + label.x : 0.f;
    const ImRect total(frame.Min, ImVec2(frame.Max.x + labelWidth, frame.Max.y));

    ImGui::ItemSize(total, style.FramePadding.y);

    if (!ImGui::ItemAdd(total, id, &frame))
        return false;

    char text[64];
    std::snprintf(text, sizeof(text), "%s", WriteTypedNumber(value, spec.integer).c_str());

    // The setting changes when the number is confirmed, not at every key.
    ImGuiItemFlags& itemFlags = ImGui::GetCurrentContext()->LastItemData.ItemFlags;
    itemFlags |= ImGuiItemFlags_NoMarkEdited;
    itemFlags &= ~ImGuiItemFlags_LiveEditOnInputText;

    if (!ImGui::TempInputText(frame, id, spec.id, text, sizeof(text),
                              ImGuiInputTextFlags_LocalizeDecimalPoint))
        return false;

    const char* unitFormat = spec.unitFormat != nullptr ? spec.unitFormat : spec.format;
    const std::optional<double> typed = ReadTypedNumber(text, unitFormat);

    if (!typed)
        return false;

    const double fitted = FitToSlider(*typed, spec.min, spec.max, spec.integer);
    const bool unchanged = static_cast<float>(fitted) == static_cast<float>(value);

    if (unchanged)
        return false;

    value = fitted;
    itemFlags &= ~ImGuiItemFlags_NoMarkEdited;
    ImGui::MarkItemEdited(id);

    return true;
}

/// ImGui's slider, holding its value until the press turns into a drag.
auto DrawSlidingBar(const ValueSliderSpec& spec, SliderPress press, double& value) -> bool
{
    // Its own text box (Cmd+click) reads loosely and doesn't hold to the range.
    ImGuiSliderFlags flags = spec.flags | ImGuiSliderFlags_NoInput;

    if (press == SliderPress::Waiting)
        flags |= ImGuiSliderFlags_ReadOnly;

    double dragged = value;
    const bool changed = ImGui::SliderScalar(spec.id, ImGuiDataType_Double, &dragged, &spec.min,
                                             &spec.max, spec.format, flags);

    if (!changed)
        return false;

    value = spec.integer ? std::round(dragged) : dragged;

    return true;
}

/// Whether the keyboard's focus is on `id` and Enter asked to type into it.
auto KeyboardAsksToType(ImGuiID id) -> bool
{
    const ImGuiContext& g = *ImGui::GetCurrentContext();

    return g.NavActivateId == id && (g.NavActivateFlags & ImGuiActivateFlags_PreferInput) != 0;
}

} // namespace

auto ReadSliderPress(bool mouseDown, bool movedFar, bool heldSlider) -> SliderPress
{
    if (mouseDown)
        return movedFar ? SliderPress::Drag : SliderPress::Waiting;

    return heldSlider && !movedFar ? SliderPress::Click : SliderPress::None;
}

auto DrawValueSlider(const ValueSliderSpec& spec, double& value) -> bool
{
    if (ImGui::GetCurrentWindow()->SkipItems)
        return false;

    const ImGuiContext& g = *ImGui::GetCurrentContext();
    const ImGuiID id = ImGui::GetID(spec.id);
    const bool heldSlider = g.ActiveId == id && g.ActiveIdSource == ImGuiInputSource_Mouse;
    const SliderPress press =
        ReadSliderPress(ImGui::IsMouseDown(ImGuiMouseButton_Left),
                        ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left), heldSlider);

    const bool typing =
        ImGui::TempInputIsActive(id) || press == SliderPress::Click || KeyboardAsksToType(id);
    const bool changed =
        typing ? DrawTypingBox(spec, id, value) : DrawSlidingBar(spec, press, value);
    NoteTypableSlider();

    return changed;
}

auto DrawValueSlider(const char* id, float& value, float min, float max, const char* format) -> bool
{
    double wide = value;
    const bool changed =
        DrawValueSlider({.id = id, .min = min, .max = max, .format = format}, wide);

    if (changed)
        value = static_cast<float>(wide);

    return changed;
}

} // namespace gv::app
