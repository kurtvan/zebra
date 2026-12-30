// The rounded block's shape and its cartoon shading. See Solids.hpp.

#include "Solids.hpp"

#include "Graph.hpp"

#include <cstdint>
#include <string>

namespace gv::prototype {

namespace {

constexpr int kCornerSteps = 9;
constexpr int kRimSteps = 6;
constexpr float kQuarter = 1.57079633f;
constexpr int kShapeFloats = 7;
constexpr int kSolidFloats = sizeof(Solid) / sizeof(float);

const char* const kVertex = R"(
layout(location = 0) in vec2 aCorner;  // which corner of the block, -1 or 1 each way (0: the middle)
layout(location = 1) in vec2 aAround;  // the direction round that corner
layout(location = 2) in vec3 aRim;     // how far out over the rim, how far up it, front (1) or back (-1)
layout(location = 3) in mat4 aBody;
layout(location = 7) in vec4 aHalf;    // half size, corner
layout(location = 8) in vec4 aCut;     // edge, open, swell, is a group
layout(location = 9) in vec4 aTone;    // tone, casts a shadow

out vec3 vLocal;
out vec3 vLocalNormal;
out vec3 vNormal;
flat out vec4 vHalf;
flat out vec4 vCut;
flat out vec3 vTone;

void main()
{
    float edge = aCut.x;
    vec3 local;
    local.xy = aCorner * (aHalf.xy - aHalf.w) + aAround * (aHalf.w - edge + edge * aRim.x);
    local.z = aRim.z * (aHalf.z - edge) + edge * aRim.y;
    if (aCorner == vec2(0.0))
        local.xy = vec2(0.0);

    vec3 localNormal = vec3(aAround * aRim.x, aRim.y);
    vec3 world = (aBody * vec4(local, 1.0)).xyz;
    vec3 normal = normalize(mat3(aBody) * localNormal);

    vLocal = local;
    vLocalNormal = localNormal;
    vNormal = normal;
    vHalf = aHalf;
    vCut = aCut;
    vTone = aTone.rgb;

    float size = min(aHalf.x, min(aHalf.y, aHalf.z)) * length(aBody[0].xyz);
    gl_Position = gvPlace(world, normal, size);
    if (uStage == 0 && aTone.a < 0.5)
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
)";

const char* const kFragment = R"(
in vec3 vLocal;
in vec3 vLocalNormal;
in vec3 vNormal;
flat in vec4 vHalf;
flat in vec4 vCut;
flat in vec3 vTone;
out vec4 fragColor;

uniform sampler2D uPicture;
uniform vec2 uWindow;
uniform float uGroupRim;

float roundedBox(vec2 p, vec2 half_, float corner)
{
    vec2 q = abs(p) - half_ + corner;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - corner;
}

void main()
{
    bool isFrontFace = vLocalNormal.z > 0.99;
    bool isBackFace = vLocalNormal.z < -0.99;
    if (uStage == 0)
    {
        fragColor = vec4(uInk, 0.17);
        return;
    }
    if (uStage == 1)
    {
        if (vCut.y > 0.0 && vLocalNormal.z < -0.5)
            discard; // it would lie on the block's own back, seen through an open front
        fragColor = vec4(uInk, 1.0);
        return;
    }

    // Looking in through an open front: the scene's own picture is the back wall.
    if (!gl_FrontFacing)
    {
        vec3 picture = texture(uPicture, gl_FragCoord.xy / uWindow).rgb;
        vec3 wall = mix(mix(uPaper, uInk, 0.22), picture, smoothstep(0.55, 0.95, vCut.y));
        fragColor = vec4(isBackFace ? picture : wall, 1.0);
        return;
    }

    // Widths are measured before any branch: OpenGL can't measure them inside one.
    float open = vCut.y;
    vec2 hole = vHalf.xy - uGroupRim;
    float corner = min(vHalf.w, min(hole.x, hole.y) * open);
    float toHole = roundedBox(vLocal.xy, hole * open, corner);
    float holeLine = fwidth(toHole) * uLine;
    float toRim = roundedBox(vLocal.xy, hole, max(vHalf.w - uGroupRim, 2.0));
    float rimPixels = abs(toRim) / max(fwidth(toRim), 1e-5);
    bool isGroupFront = isFrontFace && vCut.w > 0.5;
    if (isGroupFront && open > 0.0 && toHole < 0.0)
        discard;

    // The front is flat, so text sits on it, but it's lit as if it were puffed up.
    vec3 normal = vNormal;
    if (vLocalNormal.z > 0.0)
    {
        vec2 out_ = vLocal.xy / vHalf.xy;
        normal = normalize(normal + vec3(out_ * out_ * out_ * vCut.z * vLocalNormal.z, 0.0));
    }

    vec3 colour = gvCel(vTone, normal);
    if (isGroupFront && open > 0.0 && toHole < holeLine)
        colour = uInk;

    // A thin second line inside a group's edge: there's more in here.
    if (isGroupFront)
    {
        float halfLine = max(uLine * 0.4, 0.6);
        float ink = 1.0 - smoothstep(halfLine - 0.5, halfLine + 0.5, rimPixels);
        colour = mix(colour, dot(vTone, vec3(0.333)) < 0.5 ? mix(uInk, uPaper, 0.8) : uInk, ink);
    }
    fragColor = vec4(colour, 1.0);
}
)";

/// One turn round the block at one height of its rim.
void AddRing(std::vector<float>& shape, float rimAngle, float side)
{
    constexpr float kCorners[4][2] = {{1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
    for (int corner = 0; corner < 4; ++corner)
    {
        for (int step = 0; step <= kCornerSteps; ++step)
        {
            const float turned = static_cast<float>(step) / static_cast<float>(kCornerSteps);
            const float angle = (static_cast<float>(corner) + turned) * kQuarter;
            shape.insert(shape.end(),
                         {kCorners[corner][0], kCorners[corner][1], std::cos(angle),
                          std::sin(angle), std::cos(rimAngle), std::sin(rimAngle), side});
        }
    }
}

} // namespace

auto SheetVertexGlsl() -> const char*
{
    return R"(
uniform int uStage;     // 0 shadow, 1 outline, 2 tone
uniform mat4 uEye;
uniform mat4 uLens;
uniform mat4 uFloor;
uniform mat4 uFloorUndone;
uniform vec2 uWindow;
uniform float uLine;

const float kFloorBehind = -71.5;

vec4 gvPlace(vec3 world, vec3 normal, float size)
{
    if (uStage == 0)
    {
        vec3 onFloor = (uFloorUndone * vec4(world, 1.0)).xyz;
        onFloor.xy += (onFloor.z - kFloorBehind) * vec2(0.30, -0.42);
        onFloor.z = kFloorBehind;
        return uLens * uEye * uFloor * vec4(onFloor, 1.0);
    }

    vec4 place = uLens * uEye * vec4(world, 1.0);
    if (uStage == 1)
    {
        // Thinner on things too small to carry a full line.
        float across = size * uLens[1][1] / place.w * uWindow.y * 0.5;
        float line = min(uLine, across * 0.25);
        vec2 out_ = (uLens * uEye * vec4(normal, 0.0)).xy * uWindow;
        out_ /= max(length(out_), 0.3 * uWindow.y); // next to nothing where it faces the viewer
        place.xy += out_ * line * 2.0 / uWindow * place.w;
    }
    return place;
}
)";
}

auto CelGlsl() -> const char*
{
    return R"(
uniform int uStage;
uniform vec3 uInk;
uniform vec3 uPaper;
uniform float uLine;

float gvBand(float light, float at)
{
    float soft = max(fwidth(light), 1e-4);
    return smoothstep(at - soft, at + soft, light);
}

// Three flat tones and a spot of shine.
vec3 gvCel(vec3 tone, vec3 normal)
{
    float light = dot(normalize(normal), normalize(vec3(-0.42, 0.62, 0.66)));
    float darkness = 1.0 - dot(tone, vec3(0.333));
    vec3 lit = tone;
    vec3 half_ = mix(tone * vec3(0.84, 0.86, 0.88), tone * 0.75, step(0.5, darkness));
    vec3 dark = mix(tone * vec3(0.60, 0.63, 0.66), tone * 0.45, step(0.5, darkness));
    vec3 colour = mix(half_, lit, gvBand(light, 0.42));
    colour = mix(dark, colour, gvBand(light, 0.02));
    return mix(colour, mix(tone, vec3(1.0), 0.72), gvBand(light, 0.955) * step(0.08, darkness));
}
)";
}

void SetSheet(const Program& program, const Sheet& sheet, Stage stage)
{
    program.Use();
    program.Set("uStage", static_cast<int>(stage));
    program.Set("uEye", sheet.eye);
    program.Set("uLens", sheet.lens);
    program.Set("uFloor", sheet.floor);
    program.Set("uFloorUndone", Undone(sheet.floor));
    program.Set("uWindow", sheet.width, sheet.height);
    program.Set("uLine", sheet.line);
    program.Set("uInk", kInk);
    program.Set("uPaper", kPaper);
    program.Set("uPicture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sheet.picture);
}

Solids::Solids()
    : m_program(std::string(SheetVertexGlsl()) + kVertex, std::string(CelGlsl()) + kFragment)
{
    static_assert(sizeof(Solid) == 28 * sizeof(float));
    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_corners);
    glGenBuffers(1, &m_order);
    glGenBuffers(1, &m_copies);
    glBindVertexArray(m_shape);
    MakeShape();

    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    for (GLuint i = 0; i < 7; ++i)
        ReadFloats(3 + i, 4, kSolidFloats, static_cast<int>(i) * 4, true);
}

/// Rings from the middle of the front, over the rim, down the side, and round to the middle of the back.
void Solids::MakeShape()
{
    std::vector<float> shape;
    constexpr int kAround = 4 * (kCornerSteps + 1);
    for (int step = 0; step <= kRimSteps; ++step)
        AddRing(shape, kQuarter * (1.0f - static_cast<float>(step) / kRimSteps), 1.0f);
    for (int step = 0; step <= kRimSteps; ++step)
        AddRing(shape, -kQuarter * static_cast<float>(step) / kRimSteps, -1.0f);

    std::vector<std::uint32_t> order;
    constexpr int kRings = 2 * (kRimSteps + 1);
    for (int ring = 0; ring + 1 < kRings; ++ring)
    {
        for (int i = 0; i < kAround; ++i)
        {
            const auto here = static_cast<std::uint32_t>(ring * kAround + i);
            const auto next = static_cast<std::uint32_t>(ring * kAround + (i + 1) % kAround);
            order.insert(order.end(), {here, here + kAround, next});
            order.insert(order.end(), {next, here + kAround, next + kAround});
        }
    }

    const auto front = static_cast<std::uint32_t>(shape.size() / kShapeFloats);
    shape.insert(shape.end(), {0, 0, 0, 0, 0, 1, 1});
    shape.insert(shape.end(), {0, 0, 0, 0, 0, -1, -1});
    for (std::uint32_t i = 0; i < kAround; ++i)
    {
        const std::uint32_t next = (i + 1) % kAround;
        constexpr std::uint32_t kLast = (kRings - 1) * kAround;
        order.insert(order.end(), {front, i, next});
        order.insert(order.end(), {front + 1, kLast + next, kLast + i});
    }

    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(shape.size() * sizeof(float)),
                 shape.data(), GL_STATIC_DRAW);
    ReadFloats(0, 2, kShapeFloats, 0, false);
    ReadFloats(1, 2, kShapeFloats, 2, false);
    ReadFloats(2, 3, kShapeFloats, 4, false);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_order);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(order.size() * sizeof(std::uint32_t)), order.data(),
                 GL_STATIC_DRAW);
    m_orderCount = static_cast<GLsizei>(order.size());
}

void Solids::Draw(const std::vector<Solid>& solids, Stage stage, const Sheet& sheet)
{
    if (solids.empty())
        return;

    SetSheet(m_program, sheet, stage);
    m_program.Set("uGroupRim", kGroupRim);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(solids.size() * sizeof(Solid)),
                 solids.data(), GL_STREAM_DRAW);

    if (stage == Stage::Outline)
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
    }
    glDrawElementsInstanced(GL_TRIANGLES, m_orderCount, GL_UNSIGNED_INT, nullptr,
                            static_cast<GLsizei>(solids.size()));
    glDisable(GL_CULL_FACE);
}

} // namespace gv::prototype
