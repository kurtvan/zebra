#pragma once

// Text that stays sharp at any size and angle: each letter is stored as the distance to its edge,
// not as pixels. Or in a pixel font, whose every dot stays a clean square. Also flat boxes and
// lines, for the few things drawn over the graph.

#include "Program.hpp"

#include <array>
#include <string_view>
#include <vector>

struct stbtt_fontinfo;

namespace gv::prototype {

struct TextStyle {
    float size{14.0f};
    Vec3 colour{kInk};
    float strength{1.0f}; //!< 0 unseen, 1 solid.
    float weight{0.0f};   //!< Above 0: bolder.
};

class Lettering
{
public:
    explicit Lettering(const char* fontFile);

    /// Writes in the pixel font from here on, or in the smooth one.
    void UsePixelFont(bool uses);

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
    struct Letter {
        float left{0.0f}, top{0.0f}, width{0.0f},
            height{0.0f}; //!< Round the pen, in shares of the size.
        float u0{0.0f}, v0{0.0f}, u1{0.0f}, v1{0.0f};
    };

    /// Where the next letter goes in the atlas.
    struct Pen {
        int x{1}, y{1}, rowHeight{0};
    };

    auto LayOutLetters(const char* fontFile) -> std::vector<unsigned char>;
    void PlaceLetter(const stbtt_fontinfo& font,
                     float scale,
                     char letter,
                     std::vector<unsigned char>& atlas,
                     Pen& pen);
    void LoadPixelFont();
    void AddCorner(Vec3 at, float u, float v, const TextStyle& style);

    Program m_program;
    using Letters = std::array<Letter, 128>; //!< ASCII; 1 is the trail's arrow.

    GLuint m_shape{0}, m_corners{0};
    GLuint m_smoothAtlas{0}, m_pixelAtlas{0};
    Letters m_smooth{}, m_pixel{};
    bool m_usesPixels{false};
    std::vector<float> m_waiting{};
};

/// Writes as the trail's arrow, >.
inline constexpr char kArrow = '\x01';

} // namespace gv::prototype
