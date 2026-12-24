// Draws an input its node chooses between (see ChoiceRow.hpp). What's on is told by shape as well as
// colour: a filled marker for a ring, and a bar behind the label.

#include "app/nodes/ChoiceRow.hpp"

#include "app/Theme.hpp"

namespace gv::app {

namespace {

constexpr float kMarkerSpace = 20.f; //!< Before the label.
constexpr float kMarkerRadius = 5.f;

/// Held: a pause sign. Showing: a filled triangle, like a play button. Neither: a ring.
void DrawMarker(ImDrawList* draw, ImVec2 centre, const InputSpec& spec)
{
    const Theme& theme = CurrentTheme();
    const float r = kMarkerRadius;

    if (spec.held)
    {
        const ImU32 held = ImGui::GetColorU32(theme.warning);
        draw->AddRectFilled({centre.x - r, centre.y - r}, {centre.x - 1.5f, centre.y + r}, held);
        draw->AddRectFilled({centre.x + 1.5f, centre.y - r}, {centre.x + r, centre.y + r}, held);
        return;
    }

    const bool showing = spec.share > 0.0;

    if (!showing)
    {
        draw->AddCircle(centre, r - 1.f, ImGui::GetColorU32(theme.dimText), 0, 1.5f);
        return;
    }

    draw->AddTriangleFilled({centre.x - r + 1.f, centre.y - r}, {centre.x - r + 1.f, centre.y + r},
                            {centre.x + r + 1.f, centre.y}, ImGui::GetColorU32(theme.ok));
}

/// The bar behind the label, as long as the input's share of the picture, in an outline of the whole
/// row; just the outline under the pointer when it isn't showing.
void DrawShare(ImDrawList* draw, ImVec2 min, ImVec2 max, const InputSpec& spec, bool hovered)
{
    const Theme& theme = CurrentTheme();
    const float rounding = theme.pinRounding;
    const bool showing = spec.share > 0.0;

    if (showing)
    {
        constexpr float kBarOpacity = 0.35f; // the label reads on it
        ImVec4 bar = theme.ok;
        bar.w *= kBarOpacity;
        const float barEnd = min.x + (max.x - min.x) * static_cast<float>(spec.share);
        draw->AddRectFilled(min, {barEnd, max.y}, ImGui::GetColorU32(bar), rounding);
        draw->AddRect(min, max, ImGui::GetColorU32(theme.ok), rounding, ImDrawFlags_None, 1.5f);
        return;
    }

    if (hovered)
        draw->AddRect(min, max, ImGui::GetColorU32(theme.dimText), rounding);
}

/// What a click on the item just drawn was. The second click of a double-click says so, so it isn't
/// taken for another click.
auto ClickOnLastItem(bool pressed) -> RowClick
{
    if (!pressed)
        return RowClick::None;

    const bool again = ImGui::GetIO().MouseClickedLastCount[ImGuiMouseButton_Left] >= 2;
    return again ? RowClick::Double : RowClick::Single;
}

} // namespace

auto DrawChoiceRow(const InputSpec& spec, float width, float height, bool accepts) -> RowClick
{
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max{min.x + width, min.y + height};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    bool pressed = false;

    ImGui::PushID(spec.input);

    if (spec.clickable)
        pressed = ImGui::InvisibleButton("##row", {width, height});
    else
        ImGui::Dummy({width, height}); // the canvas moves the node by it

    ImGui::PopID();

    const bool hovered = spec.clickable && ImGui::IsItemHovered();
    const ImVec4 colour = accepts ? CurrentTheme().text : CurrentTheme().dimText;
    const float textTop = min.y + (height - ImGui::GetTextLineHeight()) * 0.5f;

    DrawShare(draw, min, max, spec, hovered);
    DrawMarker(draw, {min.x + kMarkerSpace * 0.5f, (min.y + max.y) * 0.5f}, spec);
    draw->PushClipRect(min, max, true);
    draw->AddText({min.x + kMarkerSpace, textTop}, ImGui::GetColorU32(colour), spec.label.c_str());
    draw->PopClipRect();

    return ClickOnLastItem(pressed);
}

} // namespace gv::app
