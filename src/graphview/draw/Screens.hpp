#pragma once

// The pictures on nodes' faces: what each makes, small and live. The style never touches them:
// they're never made of big pixels, only their frames are. The drawings on other nodes are in
// DisplayPainter.hpp.

#include "graphview/Face.hpp"
#include "graphview/Graph.hpp"
#include "graphview/ScreenPictures.hpp"
#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Paper.hpp"
#include "graphview/draw/Program.hpp"

#include <vector>

namespace gv::graphview {

struct ScreenLook {
    Rect face{};        //!< On the node, from its centre.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float strength{1.0f};
    Vec3 under{};       //!< The colour of the face it fades into.
    float number{0.0f}; //!< Its node's block (Solid::number).
    ScreenPicture picture{};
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
    /// exactly. One whose texture is gone stays empty.
    void FillPlaces(const std::vector<ScreenLook>& looks,
                    const ScreenColours& colours,
                    const Mat4& view,
                    const Paper& small,
                    int times) const;

private:
    void Begin(const ScreenColours& colours, const Mat4& view) const;
    void ShowPicture(const ScreenPicture& picture) const;
    void DrawOne(const Program& program, const ScreenLook& look) const;

    Program m_inPlaces, m_place;
    OwnedVertexArray m_empty;
    OwnedSampler m_smooth;
};

} // namespace gv::graphview
