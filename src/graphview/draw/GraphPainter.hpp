#pragma once

// The way in for whoever shows the 3D graph: draws a graph into a picture of any size, for a window
// or a pane to show. It puts a frame together from the other files here.

#include "graphview/Backdrop.hpp"
#include "graphview/Places.hpp"
#include "graphview/ScreenPictures.hpp"
#include "graphview/WireInHand.hpp"
#include "graphview/draw/Signs.hpp"

#include <OpenGL/gl3.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

inline const ScreenPictures kNoPictures{};

/// What to draw, and how.
struct GraphFrame {
    const Graph& graph;
    const View& view; //!< Its shape doesn't matter: the picture's is used.

    /// The picture's, in the screen's pixels. If one of them is 0, there's nothing to draw.
    int width{0}, height{0};
    float sharpness{2.0f}; //!< The screen's pixels in a point: 2 on Retina, else 1.
    int bigPixel{4};       //!< The screen's pixels in a big one, each way.

    std::vector<Picked> picked{};
    std::optional<WireInHand> wireHeld{};
    std::vector<LitWire> lit{};
    std::optional<Signs> signs{}; //!< The trail and the turn button, over it. None: neither.
    std::optional<FlatBox> box{}; //!< The one that's dragged to pick what's in it.
    bool hasDarkDisplays{false}; //!< White on black, instead of black on white.
    double seconds{0.0};

    /// What screens show. One whose picture isn't in here stays empty.
    const ScreenPictures& pictures{kNoPictures};
    Backdrop behind{};
};

/// Make it, use it and let it go on the thread of one OpenGL context (4.1 core), with that current.
/// It leaves the context's state as it was, and frees all it made.
class GraphPainter
{
public:
    GraphPainter();
    ~GraphPainter();
    GraphPainter(const GraphPainter&) = delete;
    auto operator=(const GraphPainter&) -> GraphPainter& = delete;

    /// Why nothing can be drawn: a sentence, and then what the shader compiler says. Empty: all's
    /// well. It never changes.
    auto Problem() const -> const std::string&
    {
        return m_problem;
    }

    /// Draws a frame. Returns its picture, solid all over and with the bottom row first: a texture
    /// that's the painter's own, and is drawn over next time. 0: there's a problem, or the frame
    /// has no size.
    auto Draw(const GraphFrame& frame) -> GLuint;

private:
    struct Tools;

    auto ViewOf(const GraphFrame& frame) -> View;

    std::unique_ptr<Tools> m_tools;
    std::string m_problem{};
    SteadyView m_steady{};
};

} // namespace gv::graphview
