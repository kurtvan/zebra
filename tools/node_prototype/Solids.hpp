#pragma once

// Soft rounded blocks drawn like a cartoon: flat tones with hard edges between them, and an ink outline
// that keeps its width however close they are. Nodes, knobs, grooves and pins are all this one shape.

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
    Mat4 floor{};                    //!< The frame of the level whose shadows are being drawn.
};

/// One block. Plain floats, as the shader reads them.
struct Solid {
    Mat4 body{};
    Vec3 half{10.0f, 10.0f, 10.0f};
    float corner{10.0f}; //!< How round it is seen from the front.
    float edge{10.0f};   //!< How round its rim is. At most `corner`.
    float open{0.0f};    //!< How much of its front is cut away: a group being opened.
    float swell{0.0f};   //!< How puffed up its flat front looks.
    float isGroup{0.0f};
    Vec3 tone{1.0f, 1.0f, 1.0f};
    float castsShadow{1.0f};
};

class Solids
{
public:
    Solids();

    void Draw(const std::vector<Solid>& solids, Stage stage, const Sheet& sheet);

private:
    void MakeShape();

    Program m_program;
    GLuint m_shape{0}, m_corners{0}, m_order{0}, m_copies{0};
    GLsizei m_orderCount{0};
};

/// Sets the uniforms every shape's shader shares (Sheet), for this stage.
void SetSheet(const Program& program, const Sheet& sheet, Stage stage);
/// The GLSL for them: `gvPlace(world, normal)` gives the screen position, `gvCel(tone, normal)` the shade.
auto SheetVertexGlsl() -> const char*;
auto CelGlsl() -> const char*;

} // namespace gv::prototype
