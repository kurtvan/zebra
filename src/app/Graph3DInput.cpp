// Moving about in the 3D graph. See Graph3DInput.hpp.

#include "app/Graph3DInput.hpp"

#include <cmath>

namespace gv::app {

namespace {

/// Drags on the graph go on wherever the pointer goes.
void PressAndDrag(graphview::Hands& hands, const Graph3DInput& input)
{
    if (input.isOver || input.isHeld)
        hands.Move(input.pointer);

    if (input.leftClicks > 0)
        hands.PressLeft(input.pointer, input.leftClicks, input.with);
    else if (input.isRightPressed)
        hands.PressRight(input.pointer);

    if (!input.isHeld)
        hands.LetGo();
}

void ScrollAndPinch(graphview::Hands& hands, const Graph3DInput& input)
{
    constexpr float kPointsPerStep = 10.0f; // a trackpad's points are tenths of a step
    constexpr float kZoomPerStep = 0.12f;
    const bool isScrolled = input.scrolledAcross != 0.0f || input.scrolledUp != 0.0f;

    if (isScrolled && input.isZoomKeyDown)
        hands.Zoom(std::exp(input.scrolledUp * kZoomPerStep));
    else if (isScrolled)
        hands.Scroll(input.scrolledAcross * kPointsPerStep, -input.scrolledUp * kPointsPerStep);

    if (input.pinch != 1.0f)
        hands.Zoom(input.pinch);
}

void PressKey(graphview::Hands& hands, Graph3DKey key)
{
    switch (key)
    {
        case Graph3DKey::None:
            return;
        case Graph3DKey::GoOut:
            return hands.GoUp();
        case Graph3DKey::ShowAll:
            return hands.ShowAll();
        case Graph3DKey::TurnAll:
            return hands.TurnAll(1);
        case Graph3DKey::TurnAllBack:
            return hands.TurnAll(-1);
        case Graph3DKey::Delete:
            return hands.DeletePicked();
    }
}

} // namespace

auto AreKeysOurs(const Graph3DInput& input) -> bool
{
    return (input.isOver || input.hasFocus) && !input.isTyping && !input.isMenuOpen;
}

void LookRound(graphview::Hands& hands, const Graph3DInput& input)
{
    if (input.isMenuOpen)
        return hands.PutBack();

    PressAndDrag(hands, input);

    if (input.isOver)
        ScrollAndPinch(hands, input);

    // Over the graph isn't enough for these: the pane with the focus has its own use for them.
    const bool needsFocus = input.key == Graph3DKey::Delete || input.key == Graph3DKey::GoOut;
    const bool isAnotherPanes = needsFocus && !input.hasFocus;
    if (AreKeysOurs(input) && !isAnotherPanes)
        PressKey(hands, input.key);
}

} // namespace gv::app
