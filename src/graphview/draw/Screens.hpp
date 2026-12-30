#pragma once

// The previews on nodes' faces: what a node makes, small and live. They're never made of
// big pixels: only their frames are. The drawings on other nodes are in DisplayPainter.hpp.

#include "graphview/Face.hpp"
#include "graphview/Graph.hpp"
#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Paper.hpp"
#include "graphview/draw/Program.hpp"

#include <vector>

namespace gv::graphview {

struct ScreenLook {
    Screen shows{Screen::Picture};
    Rect face{};        //!< On the node, from its centre.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float strength{1.0f};
    Vec3 under{};       //!< The colour of the face it fades into.
    float number{0.0f}; //!< Its node's block (Solid::number).
};

/// What the previews of noise (Screen::Noise, Screen::Contours) are of.
struct NoiseShown {
    float scale{1.0f}, octaves{5.0f}, height{1.0f};
};

/// What all of a frame's screens need.
struct ScreensNow {
    NoiseShown noise{};
    double seconds{0.0};
    Mat4 view{};
    /// The scene's. With smaller copies of it (mipmaps), it's smooth on a little screen.
    GLuint picture{0};
};

class Screens
{
public:
    Screens();

    /// As Program's.
    auto Problem() const -> std::string
    {
        return FirstProblem({m_inPlaces.Problem(), m_place.Problem()});
    }

    /// Clears a place for each on a Small paper, which gets an outline like any
    /// surface...
    void ClearPlaces(const std::vector<ScreenLook>& looks, const Mat4& view) const;
    /// ...and, once that's enlarged, fills the places at full size. So the picture meets its frame
    /// exactly.
    void FillPlaces(const std::vector<ScreenLook>& looks,
                    const ScreensNow& now,
                    const Paper& small,
                    int times) const;

private:
    void Begin(const ScreensNow& now) const;
    void DrawOne(const Program& program, const ScreenLook& look) const;

    Program m_inPlaces, m_place;
    OwnedVertexArray m_empty;
    OwnedSampler m_shrinks; //!< Reads the picture from its smaller copies, if it has any.
};

} // namespace gv::graphview
