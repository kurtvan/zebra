#pragma once

// Puts displays (Displays.hpp) on nodes' faces as dots, each of them one big pixel.

#include "graphview/Dots.hpp"
#include "graphview/Figures.hpp"
#include "graphview/Sketch.hpp"
#include "graphview/draw/Owned.hpp"
#include "graphview/draw/Program.hpp"

#include <cstdint>
#include <vector>

namespace gv::graphview {

struct DisplayLook {
    ScreenShown shown{};
    DotsPlace place{};  //!< Where it is on its node.
    float height{0.0f}; //!< Above the node's middle.
    Mat4 body{};
    float number{0.0f}; //!< Its node's block (Solid::number).
};

class DisplayPainter
{
public:
    DisplayPainter();

    /// As Program's.
    auto Problem() const -> const std::string&
    {
        return m_program.Problem();
    }

    /// On a Small paper that's noting surfaces, so each gets an outline like any surface. `isDark`:
    /// white on black instead of black on white.
    void
    Draw(const Graph& graph, const std::vector<DisplayLook>& looks, const Mat4& view, bool isDark);

private:
    void SendDots(const Graph& graph, const std::vector<DisplayLook>& looks);

    Program m_program;
    OwnedVertexArray m_empty;
    OwnedBuffer m_buffer;
    OwnedTexture m_texture; //!< Reads the buffer.

    // Filled again for every level, and kept so that takes no new memory.
    std::vector<Mark> m_marks{};
    Dots m_dots{};
    std::vector<std::uint8_t> m_bytes{}; //!< Every display's dots, one after the other.
    std::vector<int> m_starts{};         //!< Where each one's begin.
};

} // namespace gv::graphview
