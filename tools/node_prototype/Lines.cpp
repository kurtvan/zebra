// Lines measured in pixels. See Lines.hpp.

#include "Lines.hpp"

namespace gv::prototype {

namespace {

constexpr int kLineFloats = sizeof(Line) / sizeof(float);

const char* const kVertex = R"(
layout(location = 0) in vec4 aFrom; // and width
layout(location = 1) in vec4 aTo;
layout(location = 2) in vec4 aColour;
uniform mat4 uView;
uniform vec2 uWindow;
uniform bool uPixelled;
flat out vec3 vColour;

void main()
{
    vec4 from = uView * vec4(aFrom.xyz, 1.0);
    vec4 to = uView * vec4(aTo.xyz, 1.0);
    vColour = aColour.rgb;
    if (from.w <= 0.0 || to.w <= 0.0)
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    vec2 toPixels = uWindow * 0.5;
    vec2 way = (to.xy / to.w - from.xy / from.w) * toPixels;
    vec2 along = length(way) > 0.001 ? normalize(way) : vec2(1.0, 0.0);
    vec2 across = vec2(-along.y, along.x);
    if (uPixelled)
        across = abs(along.x) >= abs(along.y) ? vec2(0.0, 1.0) : vec2(1.0, 0.0);

    // Half its width longer at each end, so two that meet make a full corner.
    bool isEnd = (gl_VertexID & 1) == 1;
    float side = (gl_VertexID & 2) == 2 ? 1.0 : -1.0;
    vec2 by = (along * (isEnd ? 1.0 : -1.0) + across * side) * aFrom.w * 0.5;
    vec4 place = isEnd ? to : from;
    place.xy += by / toPixels * place.w;
    gl_Position = place;
}
)";

const char* const kFragment = R"(
flat in vec3 vColour;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // none to outline, see BigPixels.cpp

void main()
{
    fragColor = vec4(vColour, 1.0);
    surface = uvec2(0u, floatBitsToUint(gl_FragCoord.z));
}
)";

} // namespace

Lines::Lines()
    : m_program(kVertex, kFragment)
{
    static_assert(sizeof(Line) == 12 * sizeof(float));
    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_copies);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    for (GLuint i = 0; i < 3; ++i)
        ReadFloats(i, 4, kLineFloats, static_cast<int>(i) * 4, true);
}

void Lines::Draw(const std::vector<Line>& lines,
                 const Mat4& view,
                 float width,
                 float height,
                 bool isPixelled)
{
    if (lines.empty())
        return;

    m_program.Use();
    m_program.Set("uView", view);
    m_program.Set("uWindow", width, height);
    m_program.Set("uPixelled", isPixelled ? 1 : 0);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lines.size() * sizeof(Line)),
                 lines.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(lines.size()));
}

} // namespace gv::prototype
