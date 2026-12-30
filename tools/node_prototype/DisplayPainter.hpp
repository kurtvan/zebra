#pragma once

// Puts displays (Displays.hpp) on nodes' faces: as dots, which are big pixels, or as smooth shapes.
// They're part of the node, so unlike previews they follow the style.

#include "Dots.hpp"
#include "Program.hpp"
#include "Sketch.hpp"

#include <vector>

namespace gv::prototype {

struct DisplayLook {
    std::vector<Mark> marks{};
    DotsPlace place{};  //!< Where it is on its node. Smooth: only its `face` and `canvas`.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float strength{1.0f}; //!< Smooth: 0 for gone. Dots are either there or not.
    float corner{0.0f};   //!< Smooth: 0 for square.
    float number{0.0f};   //!< Its node's block (Solid::number).
};

class DisplayPainter
{
public:
    DisplayPainter();

    /// `isDark`: white on black instead of black on white.
    void DrawSmooth(const std::vector<DisplayLook>& looks, const Mat4& view, bool isDark);
    /// On a Small paper that's noting surfaces, so each gets an outline like any surface.
    void DrawDots(const std::vector<DisplayLook>& looks, const Mat4& view, bool isDark) const;

private:
    /// A mark as the shader reads it.
    struct Copy {
        Spot a{}, b{}, c{};
        float thick{0.0f}, ink{0.0f}, greyHalf{0.0f}, kind{0.0f};
    };

    static void SetPlace(const Program& program, const DisplayLook& look);

    Program m_smooth, m_dots;
    GLuint m_shape{0}, m_copies{0}, m_empty{0}, m_dotsTexture{0};
};

} // namespace gv::prototype
