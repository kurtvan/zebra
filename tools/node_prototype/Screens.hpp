#pragma once

// The previews on nodes' faces: what a node makes, small and live. They're the same in every style:
// only the frame round them differs. The drawings on other nodes are in DisplayPainter.hpp.

#include "Face.hpp"
#include "Graph.hpp"
#include "Paper.hpp"
#include "Program.hpp"

#include <vector>

namespace gv::prototype {

struct ScreenLook {
    Screen shows{Screen::Picture};
    Rect face{};        //!< On the node, from its centre.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float strength{1.0f};
    float corner{10.0f}; //!< 0: square.
    Vec3 under{};        //!< The colour of the face it fades into.
    float number{0.0f};  //!< Its node's block (Solid::number).
};

/// What all of a frame's screens need.
struct ScreensNow {
    const Graph& graph;
    double seconds{0.0};
    Mat4 view{};
    GLuint picture{0};
    float shape{1.0f}; //!< The picture's, width over height.
};

class Screens
{
public:
    Screens();

    /// Draws them on the shapes, blended at their edges, each with a hairline round it.
    void Draw(const std::vector<ScreenLook>& looks, const ScreensNow& now) const;

    /// For big pixels: clears a place for each on a Small paper, which gets an outline like any
    /// surface...
    void ClearPlaces(const std::vector<ScreenLook>& looks, const Mat4& view) const;
    /// ...and, once that's enlarged, fills the places at full size. So the picture meets its frame
    /// exactly.
    void FillPlaces(const std::vector<ScreenLook>& looks,
                    const ScreensNow& now,
                    const Paper& small,
                    int times) const;

private:
    static void ShrinkPicture(const std::vector<ScreenLook>& looks, GLuint picture);
    void Begin(const Program& program, const ScreensNow& now) const;
    void DrawOne(const Program& program, const ScreenLook& look) const;

    Program m_onShapes, m_inPlaces, m_place;
    GLuint m_empty{0};
    GLuint m_shrinks{0}; //!< Reads the picture from its smaller copies.
};

} // namespace gv::prototype
