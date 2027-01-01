// Typing into the 3D graph's sliders. See Graph3DTyping.hpp.

#include "app/Graph3DTyping.hpp"

#include "app/Graph3DEdits.hpp"

#include <algorithm>

namespace gv::app {

auto Graph3DTyping::Draw(graphview::Hands& hands, NodeContext& app, ImVec2 origin, float height)
    -> bool
{
    const std::optional<graphview::NumberBox> typing = hands.Typing();
    if (!typing)
    {
        hands.StopTyping(); // out of view: it doesn't come back later
        m_open.reset();
        return false;
    }

    constexpr float kLeastLetters = 8.f;
    const graphview::Rect& groove = typing->box;
    const float middle = origin.x + (groove.left + groove.right) * 0.5f;
    const float wide = std::max(groove.right - groove.left, kLeastLetters * ImGui::GetFontSize());
    const float up = (groove.bottom + groove.top) * 0.5f;
    const float top = origin.y + height - up - ImGui::GetFrameHeight() * 0.5f;
    const bool opens = m_open != typing->slider;
    m_open = typing->slider;

    NumberTyped typed;
    const auto type = [&](const ValueSliderSpec& spec, double& value) {
        typed = DrawNumberBox(spec, opens, value);
        return typed.isChanged;
    };

    ImGui::SetCursorScreenPos(ImVec2(middle - wide * 0.5f, top));
    ImGui::SetNextItemWidth(wide);
    const bool isChanged = EditSlider(typing->slider, app, type);

    if (isChanged)
        app.EndEdit();
    if (!typed.isOpen)
    {
        hands.StopTyping();
        m_open.reset();
    }
    return isChanged;
}

} // namespace gv::app
