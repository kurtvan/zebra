#pragma once

// What scrolling, pinching, clicking and the keys do to the 3D graph in the Graph pane. Pure:
// Graph3DPane.cpp reads them from Dear ImGui. What changes the show, the hands only ask for.

#include "graphview/Hands.hpp"

namespace gv::app {

/// A key the 3D graph listens to, by what it does.
enum class Graph3DKey
{
    None,
    SelectAll,   //!< Cmd+A.
    Duplicate,   //!< Cmd+D: this and the next two as in the 2D graph.
    Group,       //!< Cmd+G.
    Ungroup,     //!< Shift+Cmd+G.
    GoOut,       //!< Esc: one step back (Hands::GoUp).
    ShowAll,     //!< The Fit button.
    ShowPicks,   //!< F: what's selected in the middle, or all. This and the next as in 2D.
    CloseUp,     //!< Shift+F: what's selected fills the pane.
    TurnAll,     //!< R.
    TurnAllBack, //!< Shift+R.
    HideSliders, //!< H: on every block, or shows them again.
    Delete       //!< Backspace or Delete, with any of Cmd and the rest, as in the 2D graph.
};

/// What the hand did this frame.
struct Graph3DInput {
    graphview::Pointer pointer{}; //!< In points, from the pane's bottom left.
    bool isOver{false};           //!< It's on the graph, with nothing in front.
    bool isOnBar{false};          //!< It's on the bar beside what's selected.
    bool hasFocus{false};         //!< The pane does.
    bool isTyping{false};         //!< The keys go into a text field.
    bool isMenuOpen{false};       //!< Or a dialog: everything is that one's.

    int leftClicks{0};          //!< The left button went down on the graph: 2 for a double-click.
    bool isRightPressed{false}; //!< The right one did.
    bool isHeld{false};         //!< The button that went down there still is.
    graphview::PressKeys with{}; //!< What the keys that are down make of a left press.

    float scrolledAcross{0.0f}, scrolledUp{0.0f}; //!< In Dear ImGui's steps.
    bool isZoomKeyDown{false};                    //!< Cmd or Ctrl: scrolling zooms.
    float pinch{1.0f};                            //!< Since the last frame. 1: none.
    Graph3DKey key{Graph3DKey::None};
};

/// Whether a key pressed now is meant for the graph: not for a field, a menu or another pane.
auto AreKeysOurs(const Graph3DInput& input) -> bool;

/// Has `hands` do what `input` says. Call it once a frame, before Hands::Step.
void LookRound(graphview::Hands& hands, const Graph3DInput& input);

} // namespace gv::app
