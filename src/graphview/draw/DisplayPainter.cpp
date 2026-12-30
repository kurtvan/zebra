// The shader for displays. See DisplayPainter.hpp.

#include "graphview/draw/DisplayPainter.hpp"

#include <cstdint>

namespace gv::graphview {

namespace {

const char* const kVertex = R"(
uniform mat4 uView, uBody;
uniform vec4 uFace; // left, bottom, right, top
uniform float uUp;
out vec2 vAt;
void main()
{
    vAt = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = uView * uBody * vec4(mix(uFace.xy, uFace.zw, vAt), uUp, 1.0);
}
)";

const char* const kFragment = R"(
in vec2 vAt;
uniform samplerBuffer uDots; // every display's, row by row
uniform int uStart;          // where this one's begin
uniform vec2 uSize;
uniform vec3 uInk, uPaper;
uniform int uNumber;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // see Solids.cpp
void main()
{
    ivec2 size = ivec2(uSize);
    ivec2 at = clamp(ivec2(vAt * uSize), ivec2(0), size - 1);
    bool isBlack = texelFetch(uDots, uStart + at.y * size.x + at.x).r > 0.5;
    fragColor = vec4(isBlack ? uInk : uPaper, 1.0);
    surface = uvec2((uint(uNumber) << 4) | 6u, floatBitsToUint(gl_FragCoord.z));
}
)";

} // namespace

DisplayPainter::DisplayPainter()
    : m_program(kVertex, kFragment)
{
    glGenVertexArrays(1, &m_empty);
    glGenBuffers(1, &m_buffer);
    glBindBuffer(GL_TEXTURE_BUFFER, m_buffer);
    glGenTextures(1, &m_dots);
    glBindTexture(GL_TEXTURE_BUFFER, m_dots);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_R8, m_buffer);
}

/// Every display's dots go to the graphics card in one buffer. A texture for each would hold up the
/// drawing at every one.
void DisplayPainter::Draw(const std::vector<DisplayLook>& looks,
                          const Mat4& view,
                          bool isDark) const
{
    if (looks.empty())
        return;

    std::vector<std::uint8_t> bytes;
    std::vector<int> starts;
    for (const DisplayLook& look : looks)
    {
        Dots dots{look.place};
        for (const Mark& mark : look.marks)
            dots.Paint(mark);

        starts.push_back(static_cast<int>(bytes.size()));
        bytes.insert(bytes.end(), dots.Bytes().begin(), dots.Bytes().end());
    }
    glBindBuffer(GL_TEXTURE_BUFFER, m_buffer);
    glBufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bytes.size()), bytes.data(),
                 GL_STREAM_DRAW);

    m_program.Use();
    m_program.Set("uView", view);
    m_program.Set("uDots", 0);
    m_program.Set("uInk", isDark ? kPaper : kInk);
    m_program.Set("uPaper", isDark ? kInk : kPaper);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_BUFFER, m_dots);
    glBindVertexArray(m_empty);
    for (std::size_t i = 0; i < looks.size(); ++i)
    {
        const DotsPlace& place = looks[i].place;
        const Rect& face = place.face;
        m_program.Set("uBody", looks[i].body);
        m_program.SetFace("uFace", face.left, face.bottom, face.right, face.top);
        m_program.Set("uUp", looks[i].height);
        m_program.Set("uStart", starts[i]);
        m_program.Set("uSize", static_cast<float>(place.wide), static_cast<float>(place.tall));
        m_program.Set("uNumber", static_cast<int>(looks[i].number));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

} // namespace gv::graphview
