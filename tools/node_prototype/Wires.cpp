// Tubes along curves. See Wires.hpp.

#include "Wires.hpp"

#include <cstdint>
#include <string>

namespace gv::prototype {

namespace {

constexpr int kAlong = 40;
constexpr int kRound = 10;
constexpr int kTubeFloats = sizeof(Tube) / sizeof(float);

const char* const kVertex = R"(
layout(location = 0) in vec2 aWhere;   // how far along, and the angle round
layout(location = 1) in vec4 aStart;   // and thickness
layout(location = 2) in vec4 aLeaves;  // and pulse
layout(location = 3) in vec4 aArrives; // and how far it's run
layout(location = 4) in vec4 aEnd;
layout(location = 5) in vec4 aColour;
out vec3 vNormal;
flat out vec3 vTone;

void main()
{
    float t = aWhere.x;
    float u = 1.0 - t;
    vec3 middle = u * u * u * aStart.xyz + 3.0 * u * u * t * aLeaves.xyz
        + 3.0 * u * t * t * aArrives.xyz + t * t * t * aEnd.xyz;
    vec3 along = 3.0 * u * u * (aLeaves.xyz - aStart.xyz) + 6.0 * u * t * (aArrives.xyz - aLeaves.xyz)
        + 3.0 * t * t * (aEnd.xyz - aArrives.xyz);
    along = normalize(along + vec3(1e-5, 0.0, 0.0));

    vec3 side = normalize(cross(along, vec3(0.0, 0.02, 1.0)));
    vec3 up = cross(side, along);
    vec3 normal = side * cos(aWhere.y) + up * sin(aWhere.y);

    float fromPulse = (t - aArrives.w) * 9.0;
    float thickness = aStart.w * (1.0 + 0.9 * aLeaves.w * exp(-fromPulse * fromPulse));

    vNormal = normal;
    vTone = aColour.rgb;
    gl_Position = gvPlace(middle + normal * thickness, normal, thickness);
}
)";

const char* const kFragment = R"(
in vec3 vNormal;
flat in vec3 vTone;
out vec4 fragColor;

void main()
{
    if (uStage == 0)
        fragColor = gvShadow(gl_FragCoord.xy);
    else if (uStage == 1)
        fragColor = vec4(uInk, 1.0);
    else
        fragColor = vec4(gvCel(vTone, vNormal), 1.0);
}
)";

} // namespace

Wires::Wires()
    : m_program(std::string(SheetVertexGlsl()) + kVertex, std::string(CelGlsl()) + kFragment)
{
    std::vector<float> shape;
    std::vector<std::uint32_t> order;
    for (int along = 0; along <= kAlong; ++along)
        for (int round = 0; round <= kRound; ++round)
        {
            shape.push_back(static_cast<float>(along) / kAlong);
            shape.push_back(static_cast<float>(round) / kRound * 6.2831853f);
        }
    for (int along = 0; along < kAlong; ++along)
        for (int round = 0; round < kRound; ++round)
        {
            const auto here = static_cast<std::uint32_t>(along * (kRound + 1) + round);
            const std::uint32_t next = here + kRound + 1;
            order.insert(order.end(), {here, next, here + 1, here + 1, next, next + 1});
        }
    m_orderCount = static_cast<GLsizei>(order.size());

    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_corners);
    glGenBuffers(1, &m_order);
    glGenBuffers(1, &m_copies);
    glBindVertexArray(m_shape);

    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(shape.size() * sizeof(float)),
                 shape.data(), GL_STATIC_DRAW);
    ReadFloats(0, 2, 2, 0, false);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_order);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(order.size() * sizeof(std::uint32_t)), order.data(),
                 GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    for (GLuint i = 0; i < 5; ++i)
        ReadFloats(1 + i, 4, kTubeFloats, static_cast<int>(i) * 4, true);
}

void Wires::Draw(const std::vector<Tube>& tubes, Stage stage, const Sheet& sheet)
{
    if (tubes.empty())
        return;

    SetSheet(m_program, sheet, stage);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(tubes.size() * sizeof(Tube)),
                 tubes.data(), GL_STREAM_DRAW);

    if (stage == Stage::Outline)
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
    }
    glDrawElementsInstanced(GL_TRIANGLES, m_orderCount, GL_UNSIGNED_INT, nullptr,
                            static_cast<GLsizei>(tubes.size()));
    glDisable(GL_CULL_FACE);
}

} // namespace gv::prototype
