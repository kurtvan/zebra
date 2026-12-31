#pragma once

// Text in a pixel font, whose every dot stays a clean square at any size and angle. Also flat boxes
// and lines, for the few things drawn over the graph.

#include "graphview/draw/Owned.hpp"
#include "graphview/draw/PixelFont.hpp"
#include "graphview/draw/Program.hpp"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace gv::graphview {

struct TextStyle {
    float size{14.0f};
    Vec3 colour{kInk};
    float strength{1.0f}; //!< 0 unseen, 1 solid.
    std::optional<Vec3> edge{}; //!< Behind the letters and two dots wider: to read on any picture.
    /// Across, only what's between these is written.
    float from{-1e9f}, to{1e9f};
};

class Lettering
{
public:
    Lettering();

    /// As Program's.
    auto Problem() const -> const std::string&
    {
        return m_program.Problem();
    }

    /// Writes from `at` (the start of the line letters stand on), across and up the plane `on` lays
    /// out.
    void Write(std::string_view text, Vec3 at, const Mat4& on, const TextStyle& style);
    /// A filled box, in the same plane.
    void Fill(float left,
              float bottom,
              float right,
              float top,
              const Mat4& on,
              Vec3 colour,
              float strength);

    /// Draws everything written since the last time, seen through `view`.
    void Draw(const Mat4& view);

private:
    void LoadFont();
    void AddLetters(std::string_view text,
                    Vec3 at,
                    const Mat4& on,
                    const std::array<Letter, 128>& letters,
                    const TextStyle& style);
    void AddCorner(Vec3 at, float u, float v, const TextStyle& style);

    Program m_program;
    OwnedVertexArray m_shape;
    OwnedBuffer m_corners;
    OwnedTexture m_atlas;
    std::array<Letter, 128> m_letters{}, m_edges{}; //!< PixelFont's.
    std::vector<float> m_waiting{};
};

} // namespace gv::graphview
