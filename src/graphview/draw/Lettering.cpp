// Draws letters and flat boxes. See Lettering.hpp.

#include "graphview/draw/Lettering.hpp"

#include "graphview/Trail.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

constexpr int kCornerFloats = 9;

const char* const kVertex = R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec2 aWhere; // in the atlas. x below 0: a plain fill
layout(location = 2) in vec4 aColour;
uniform mat4 uView;
out vec2 vWhere;
out vec4 vColour;
void main()
{
    vWhere = aWhere;
    vColour = aColour;
    gl_Position = uView * vec4(aAt, 1.0);
}
)";

const char* const kFragment = R"(
in vec2 vWhere;
in vec4 vColour;
out vec4 fragColor;
uniform sampler2D uAtlas;
void main()
{
    float cover = 1.0;
    if (vWhere.x >= 0.0)
    {
        // Each dot of the font a clean square: blend only across the one screen pixel between
        // two dots.
        vec2 size = vec2(textureSize(uAtlas, 0));
        vec2 dots = vWhere * size;
        vec2 seam = floor(dots + 0.5);
        dots = seam + clamp((dots - seam) / max(fwidth(dots), 1e-4), -0.5, 0.5);
        cover = texture(uAtlas, dots / size).r;
    }
    fragColor = vec4(vColour.rgb, vColour.a * cover);
}
)";

} // namespace

Lettering::Lettering()
    : m_program("text", kVertex, kFragment)
{
    LoadFont();

    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    ReadFloats(0, 3, kCornerFloats, 0, false);
    ReadFloats(1, 2, kCornerFloats, 3, false);
    ReadFloats(2, 4, kCornerFloats, 5, false);
}

void Lettering::LoadFont()
{
    const PixelFont font = BorrowPixelFont();
    m_letters = font.letters;
    m_edges = font.edges;

    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, font.width, font.height, 0, GL_RED, GL_UNSIGNED_BYTE,
                 font.atlas.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

void Lettering::AddCorner(Vec3 at, float u, float v, const TextStyle& style)
{
    m_waiting.insert(m_waiting.end(), {at.x, at.y, at.z, u, v, style.colour.x, style.colour.y,
                                       style.colour.z, style.strength});
}

void Lettering::Write(std::string_view text, Vec3 at, const Mat4& on, const TextStyle& style)
{
    if (style.strength <= 0.01f)
        return;

    if (style.edge) // all of it first: one letter's reaches over the next letter
    {
        TextStyle behind = style;
        behind.colour = *style.edge;
        AddLetters(text, at, on, m_edges, behind);
    }
    AddLetters(text, at, on, m_letters, style);
}

/// `at` is as Write's.
void Lettering::AddLetters(std::string_view text,
                           Vec3 at,
                           const Mat4& on,
                           const std::array<Letter, 128>& letters,
                           const TextStyle& style)
{
    float pen = at.x;
    for (const char character : text)
    {
        const Letter& whole = letters[static_cast<std::size_t>(character) & 127U];
        const float start = pen + whole.left * style.size;
        const float wide = whole.width * style.size;
        const float left = std::max(start, style.from);
        const float right = std::min(start + wide, style.to);
        const float top = at.y + whole.top * style.size;
        const float bottom = top - whole.height * style.size;
        pen += kLetterWidth * style.size;
        if (right <= left)
            continue;

        Letter letter = whole;
        letter.u0 = Mix(whole.u0, whole.u1, (left - start) / wide);
        letter.u1 = Mix(whole.u0, whole.u1, (right - start) / wide);
        const Vec3 topLeft = PointAt(on, {left, top, at.z});
        const Vec3 topRight = PointAt(on, {right, top, at.z});
        const Vec3 bottomLeft = PointAt(on, {left, bottom, at.z});
        const Vec3 bottomRight = PointAt(on, {right, bottom, at.z});
        AddCorner(topLeft, letter.u0, letter.v0, style);
        AddCorner(bottomLeft, letter.u0, letter.v1, style);
        AddCorner(topRight, letter.u1, letter.v0, style);
        AddCorner(topRight, letter.u1, letter.v0, style);
        AddCorner(bottomLeft, letter.u0, letter.v1, style);
        AddCorner(bottomRight, letter.u1, letter.v1, style);
    }
}

void Lettering::Fill(float left,
                     float bottom,
                     float right,
                     float top,
                     const Mat4& on,
                     Vec3 colour,
                     float strength)
{
    const TextStyle style{.colour = colour, .strength = strength};
    const Vec3 corners[4] = {{left, top, 0},
                             {left, bottom, 0},
                             {right, top, 0},
                             {right, bottom, 0}};
    for (const int corner : {0, 1, 2, 2, 1, 3})
        AddCorner(PointAt(on, corners[corner]), -1.0f, -1.0f, style);
}

void Lettering::Draw(const Mat4& view)
{
    if (m_waiting.empty())
        return;

    m_program.Use();
    m_program.Set("uView", view);
    m_program.Set("uAtlas", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_waiting.size() * sizeof(float)),
                 m_waiting.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_waiting.size() / kCornerFloats));
    m_waiting.clear();
}

} // namespace gv::graphview
