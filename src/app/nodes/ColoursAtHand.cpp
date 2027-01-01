// Draws the colours to pick again. See ColoursAtHand.hpp.

#include "app/nodes/ColoursAtHand.hpp"

#include <algorithm>
#include <string>

namespace gv::app {

namespace {

constexpr int kInARow = 12;

/// Whether they look the same: colours are told apart as their hex codes are.
auto IsAlike(const model::Rgb& a, const model::Rgb& b) -> bool
{
    return ToHex(a) == ToHex(b);
}

/// A swatch `side` wide and tall. True: it was clicked.
auto DrawSmallSwatch(const model::Rgb& colour, float side, NodeContext& context) -> bool
{
    const bool isClicked = ImGui::InvisibleButton("##again", {side, side});
    const bool isPointedAt = ImGui::IsItemHovered();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    const ImVec4 shown(colour.red, colour.green, colour.blue, 1.f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(shown));
    draw->AddRect(min, max, ImGui::GetColorU32(isPointedAt ? ImGuiCol_Text : ImGuiCol_Border));

    context.Explain({.name = ToHex(colour), .what = "Click it to use this colour."});
    return isClicked;
}

auto DrawSwatches(const char* name,
                  const std::vector<model::Rgb>& colours,
                  float width,
                  NodeContext& context) -> std::optional<model::Rgb>
{
    constexpr float kBetween = 4.f;
    if (colours.empty())
        return std::nullopt;

    const float side = (width - kBetween * (kInARow - 1)) / kInARow;
    std::optional<model::Rgb> clicked;

    ImGui::TextDisabled("%s", name);
    ImGui::PushID(name);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {kBetween, kBetween});
    for (int i = 0; i < static_cast<int>(colours.size()); ++i)
    {
        const model::Rgb& colour = colours[static_cast<size_t>(i)];
        if (i % kInARow != 0)
            ImGui::SameLine();

        ImGui::PushID(i);
        if (DrawSmallSwatch(colour, side, context))
            clicked = colour;
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return clicked;
}

} // namespace

void RememberColour(std::vector<model::Rgb>& lately, const model::Rgb& colour)
{
    const bool isThere =
        std::ranges::any_of(lately, [&](const model::Rgb& one) { return IsAlike(one, colour); });
    if (isThere)
        return;

    lately.insert(lately.begin(), colour);
    if (lately.size() > kInARow)
        lately.pop_back();
}

auto DrawColoursAtHand(const ColoursAtHand& colours, float width, NodeContext& context)
    -> std::optional<model::Rgb>
{
    const auto lately = DrawSwatches("Used lately", colours.lately, width, context);
    const auto inScene = DrawSwatches("In this scene", colours.inScene, width, context);
    return lately ? lately : inScene;
}

} // namespace gv::app
