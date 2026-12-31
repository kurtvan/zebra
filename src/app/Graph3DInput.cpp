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

/// These work wherever the pointer is over the graph. The others need the focus: the pane that has
/// it has its own use for them.
auto OnlyMovesView(Graph3DKey key) -> bool
{
    return key == Graph3DKey::ShowAll || key == Graph3DKey::ShowPicks ||
           key == Graph3DKey::CloseUp || key == Graph3DKey::TurnAll ||
           key == Graph3DKey::TurnAllBack;
}

void PressKey(graphview::Hands& hands, Graph3DKey key)
{
    switch (key)
    {
        case Graph3DKey::None:
        case Graph3DKey::HideSliders: // the pane's: nothing in the hand changes
            return;
        case Graph3DKey::GoOut:
            return hands.GoUp();
        case Graph3DKey::ShowAll:
            return hands.ShowAll();
        case Graph3DKey::ShowPicks:
            return hands.ShowPicks(false);
        case Graph3DKey::CloseUp:
            return hands.ShowPicks(true);
        case Graph3DKey::TurnAll:
            return hands.TurnAll(1);
        case Graph3DKey::TurnAllBack:
            return hands.TurnAll(-1);
        case Graph3DKey::Delete:
            return hands.AskForPicked(graphview::PickedAct::Delete);
        case Graph3DKey::Duplicate:
            return hands.AskForPicked(graphview::PickedAct::Duplicate);
        case Graph3DKey::Group:
            return hands.AskForPicked(graphview::PickedAct::Group);
        case Graph3DKey::Ungroup:
            return hands.AskForPicked(graphview::PickedAct::Ungroup);
        case Graph3DKey::SelectAll:
            return hands.PickAllHere();
    }
}

} // namespace

auto AreKeysOurs(const Graph3DInput& input) -> bool
{
    const bool isAtGraph = input.isOver || input.isOnBar || input.hasFocus;
    return isAtGraph && !input.isTyping && !input.isMenuOpen;
}

void LookRound(graphview::Hands& hands, const Graph3DInput& input)
{
    if (input.isMenuOpen)
        return hands.PutBack();

    PressAndDrag(hands, input);

    if (input.isOnBar)
        hands.Move(input.pointer);
    if (input.isOver || input.isOnBar) // else the view would stop when the bar gets under it
        ScrollAndPinch(hands, input);

    const bool isAnotherPanes = !input.hasFocus && !OnlyMovesView(input.key);
    if (AreKeysOurs(input) && !isAnotherPanes)
        PressKey(hands, input.key);
}

} // namespace gv::app
