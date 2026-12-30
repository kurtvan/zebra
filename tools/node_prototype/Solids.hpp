#pragma once

// Solid blocks at right angles: one flat shade on their sides, and an ink outline that keeps its
// width however close they are. Nodes, knobs, grooves and pins are all this one shape.

#include "Program.hpp"

#include <vector>

namespace gv::prototype {

/// The step being drawn: shapes are drawn three times, once each way.
enum class Stage
{
    Shadow,  //!< Flattened onto the floor behind them.
    Outline, //!< A little bigger, in ink, back faces only.
    Tone
};

/// What every shape needs to know about the view.
struct Sheet {
    Mat4 eye{}, lens{};
    float width{1.0f}, height{1.0f}; //!< The window, in pixels.
    float line{1.5f};                //!< The ink outline's width, in pixels.
    GLuint picture{0};               //!< The scene's picture, seen through an open group.
    bool isPixelled{false}; //!< Shades and shadows are a chequer of pixels, outlined by BigPixels.
    Mat4 floor{};           //!< The frame of the level whose shadows are being drawn.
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

    /// Hands the blocks over, to be drawn stage by stage.
    void Load(const std::vector<Solid>& solids);
    void Draw(Stage stage, const Sheet& sheet) const;

private:
    void SetSheet(const Sheet& sheet, Stage stage) const;

    Program m_program;
    GLuint m_shape{0}, m_corners{0}, m_copies{0};
    GLsizei m_copyCount{0};
};

} // namespace gv::prototype
