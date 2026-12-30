#pragma once

// Solid blocks at right angles. Their sides and shadows are a chequer of big pixels, and
// BigPixels.hpp outlines them. Nodes, knobs, grooves and pins are all this one shape.

#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Program.hpp"

#include <vector>

namespace gv::graphview {

/// The step being drawn: blocks are drawn once each way.
enum class Stage
{
    Shadow, //!< Flattened onto the floor behind them.
    Tone
};

/// What every shape needs to know about the view.
struct Sheet {
    Mat4 eye{}, lens{};
    float width{1.0f}, height{1.0f}; //!< The paper, in big pixels.
    Mat4 floor{};                    //!< The frame of the level whose shadows are being drawn.
};

/// One block. Plain floats, as the shader reads them.
struct Solid {
    Mat4 body{};
    Vec3 half{10.0f, 10.0f, 10.0f};
    float open{0.0f}; //!< How much of its front is cut away: a group being opened.
    Vec3 tone{1.0f, 1.0f, 1.0f};
    float castsShadow{1.0f};
    float isBare{0.0f};  //!< Flat colour: no shade and no outline.
    float number{0.0f};  //!< Its own in the frame, for BigPixels.
    float isPlain{0.0f}; //!< Outlined, but with no shade on its sides.
    float isGroup{0.0f};
};

class Solids
{
public:
    Solids();

    /// As Program's.
    auto Problem() const -> const std::string&
    {
        return m_program.Problem();
    }

    /// Hands the blocks over, to be drawn stage by stage.
    void Load(const std::vector<Solid>& solids);
    void Draw(Stage stage, const Sheet& sheet) const;

private:
    void SetSheet(const Sheet& sheet, Stage stage) const;

    Program m_program;
    OwnedVertexArray m_shape;
    OwnedBuffer m_corners, m_copies;
    GLsizei m_copyCount{0};
};

} // namespace gv::graphview
