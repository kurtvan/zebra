#pragma once

// What Space is for: it plays and pauses the timeline from anywhere in the app, and held over the
// 3D graph, it moves the view with a drag. TimelinePane reads it once a frame.

namespace gv::app {

class SpaceKey
{
public:
    /// The key and the mouse in this frame.
    struct Now {
        bool isPressed{false}; //!< It went down.
        bool isDown{false};
        bool isLetGo{false};  //!< By the hand: not when another app takes the keys.
        bool isTyping{false}; //!< A text field takes the keys.
        bool isMouseDown{false};
        bool isOverGraph{false}; //!< The pointer is, over the 3D one.
    };

    /// Whether to play or pause now. Over the 3D graph that waits until Space is let go, and a
    /// drag meanwhile was for the view.
    auto PlaysNow(const Now& now) -> bool;

    /// The same, from Dear ImGui. Call it once a frame: it keeps Space from pressing the control
    /// that was used last.
    auto Read(bool isOverGraph) -> bool;

private:
    bool m_isWaiting{false}; //!< To be let go, over the graph.
};

} // namespace gv::app
