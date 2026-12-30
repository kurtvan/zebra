// The shaders for displays. See DisplayPainter.hpp.

#include "DisplayPainter.hpp"

namespace gv::prototype {

namespace {

// One mark: a rectangle round it, in the display's own units from its bottom left.
const char* const kMarkVertex = R"(
layout(location = 0) in vec4 aEnds;    // a, b
layout(location = 1) in vec4 aRest;    // c, thickness, ink
layout(location = 2) in vec2 aKind;    // half width of the greys, kind
uniform mat4 uView, uBody;
uniform vec4 uFace;
uniform float uUp, uLine;
out vec2 vAt;
flat out vec4 vEnds, vRest;
flat out vec2 vKind;

void main()
{
    vEnds = aEnds;
    vRest = aRest;
    vKind = aKind;
    vec2 a = aEnds.xy, b = aEnds.zw;
    vec2 low = min(a, b);
    vec2 high = max(a, b);
    if (aKind.y == 0.0)
    {
        low -= aRest.z * 0.5;
        high += aRest.z * 0.5;
    }
    if (aKind.y == 1.0)
    {
        low = a - b;
        high = a + b;
    }
    if (aKind.y == 3.0)
    {
        low = min(low, aRest.xy);
        high = max(high, aRest.xy);
    }

    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vAt = mix(low - uLine, high + uLine, corner);
    vAt = clamp(vAt, vec2(0.0), uFace.zw - uFace.xy);
    gl_Position = uView * uBody * vec4(uFace.xy + vAt, uUp, 1.0);
}
)";

const char* const kMarkFragment = R"(
in vec2 vAt;
flat in vec4 vEnds, vRest;
flat in vec2 vKind;
out vec4 fragColor;
uniform vec4 uFace;
uniform float uStrength, uCorner, uLine;
uniform bool uIsFrame;
uniform vec3 uInk, uPaper;

float cover(float distance_)
{
    return clamp(0.5 - distance_ / fwidth(distance_), 0.0, 1.0);
}
float toBox(vec2 low, vec2 high, float corner)
{
    vec2 q = abs(vAt - (low + high) * 0.5) - (high - low) * 0.5 + corner;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - corner;
}
float toLine(vec2 a, vec2 b)
{
    vec2 along = b - a;
    float share = clamp(dot(vAt - a, along) / max(dot(along, along), 1e-8), 0.0, 1.0);
    return length(vAt - a - along * share) - vRest.z * 0.5;
}
float toEdge(vec2 a, vec2 b)
{
    vec2 along = normalize(b - a + 1e-6);
    return dot(vAt - a, vec2(along.y, -along.x));
}
float toTriangle(vec2 a, vec2 b, vec2 c)
{
    float way = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) >= 0.0 ? 1.0 : -1.0;
    return max(max(toEdge(a, b) * way, toEdge(b, c) * way), toEdge(c, a) * way);
}

void main()
{
    vec2 a = vEnds.xy, b = vEnds.zw;
    float away = vKind.y == 0.0   ? toLine(a, b)
                 : vKind.y == 1.0 ? length(vAt - a) - b.x
                 : vKind.y == 2.0 ? toBox(a, b, 0.0)
                                  : toTriangle(a, b, vRest.xy);
    float ink = vRest.w;
    if (vKind.x > 0.0) // flat greys, side by side
        ink = clamp(floor((0.5 - 0.5 * (vAt.x - a.x) / (b.x * vKind.x)) * 5.0 + 0.5) / 5.0, 0.0,
                    1.0);

    float edge = toBox(vec2(0.0), uFace.zw - uFace.xy, uCorner);
    float shows = cover(edge) * (uIsFrame ? 1.0 - cover(edge + uLine) : cover(away));
    fragColor = vec4(mix(uPaper, uInk, ink), uStrength * shows);
}
)";

const char* const kDotsVertex = R"(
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

const char* const kDotsFragment = R"(
in vec2 vAt;
uniform sampler2D uDots;
uniform vec3 uInk, uPaper;
uniform int uNumber;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // see Solids.cpp
void main()
{
    ivec2 size = textureSize(uDots, 0);
    ivec2 at = clamp(ivec2(vAt * vec2(size)), ivec2(0), size - 1);
    fragColor = vec4(texelFetch(uDots, at, 0).r > 0.5 ? uInk : uPaper, 1.0);
    surface = uvec2((uint(uNumber) << 4) | 6u, floatBitsToUint(gl_FragCoord.z));
}
)";

constexpr int kMarkFloats = 10;

} // namespace

DisplayPainter::DisplayPainter()
    : m_smooth(kMarkVertex, kMarkFragment)
    , m_dots(kDotsVertex, kDotsFragment)
{
    static_assert(sizeof(Copy) == kMarkFloats * sizeof(float));
    glGenVertexArrays(1, &m_empty);
    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_copies);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    ReadFloats(0, 4, kMarkFloats, 0, true);
    ReadFloats(1, 4, kMarkFloats, 4, true);
    ReadFloats(2, 2, kMarkFloats, 8, true);

    glGenTextures(1, &m_dotsTexture);
    glBindTexture(GL_TEXTURE_2D, m_dotsTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void DisplayPainter::SetPlace(const Program& program, const DisplayLook& look)
{
    const Rect& face = look.place.face;
    program.Set("uBody", look.body);
    program.SetFace("uFace", face.left, face.bottom, face.right, face.top);
    program.Set("uUp", look.height);
}

/// A sheet of paper, the marks on it, and a line round its edge.
void DisplayPainter::DrawSmooth(const std::vector<DisplayLook>& looks,
                                const Mat4& view,
                                bool isDark)
{
    if (looks.empty())
        return;

    m_smooth.Use();
    m_smooth.Set("uView", view);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (const DisplayLook& look : looks)
    {
        const Canvas& canvas = look.place.canvas;
        const Copy sheet{.b = {canvas.wide, canvas.tall},
                         .kind = static_cast<float>(Mark::Kind::Box)};
        std::vector<Copy> copies{sheet};
        for (const Mark& mark : look.marks)
            copies.push_back({mark.a, mark.b, mark.c, mark.thick, mark.ink, mark.greyHalf,
                              static_cast<float>(mark.kind)});
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(copies.size() * sizeof(Copy)),
                     copies.data(), GL_STREAM_DRAW);

        SetPlace(m_smooth, look);
        m_smooth.Set("uStrength", look.strength);
        m_smooth.Set("uCorner", look.corner);
        m_smooth.Set("uLine", canvas.line);
        m_smooth.Set("uInk", isDark ? kPaper : kInk);
        m_smooth.Set("uPaper", isDark ? kInk : kPaper);
        m_smooth.Set("uIsFrame", 0);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(copies.size()));

        m_smooth.Set("uPaper", kInk); // the line is ink either way
        m_smooth.Set("uIsFrame", 1);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void DisplayPainter::DrawDots(const std::vector<DisplayLook>& looks,
                              const Mat4& view,
                              bool isDark) const
{
    if (looks.empty())
        return;

    m_dots.Use();
    m_dots.Set("uView", view);
    m_dots.Set("uDots", 0);
    m_dots.Set("uInk", isDark ? kPaper : kInk);
    m_dots.Set("uPaper", isDark ? kInk : kPaper);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_dotsTexture);
    glBindVertexArray(m_empty);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (const DisplayLook& look : looks)
    {
        Dots dots{look.place};
        for (const Mark& mark : look.marks)
            dots.Paint(mark);

        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, dots.Wide(), dots.Tall(), 0, GL_RED, GL_UNSIGNED_BYTE,
                     dots.Bytes().data());
        SetPlace(m_dots, look);
        m_dots.Set("uNumber", static_cast<int>(look.number));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

} // namespace gv::prototype
