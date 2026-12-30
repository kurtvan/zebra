// The rounded block's shape and its cartoon shading. See Solids.hpp.

#include "Solids.hpp"

#include "Graph.hpp"

#include <cstdint>
#include <string>

namespace gv::prototype {

namespace {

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
layout(location = 10) in vec4 aNoted;  // bare, its number in the frame, the side in view

out vec3 vLocal;
out vec3 vLocalNormal;
out vec3 vNormal;
flat out vec4 vHalf;
flat out vec4 vCut;
flat out vec3 vTone;
flat out vec2 vNoted;
flat out vec3 vToward;
flat out vec2 vChequerAt;

// A sharp block's outline is a bigger block round it, so its corners stay sharp too.
vec3 sharpOutline(vec2 corner)
{
    vec4 middle = uLens * uEye * aBody * vec4(0.0, 0.0, 0.0, 1.0);
    float pixels = length(aBody[0].xyz) * uLens[1][1] / middle.w * uWindow.y * 0.5;
    float line = min(uLine, min(aHalf.x, aHalf.y) * pixels * 0.25);
    vec3 out_ = vec3(corner, aRim.z);
    return out_ * (aHalf.xyz + line / pixels);
}

// The way the side in view faces, in the block's own units.
vec3 towardViewer()
{
    const vec3 kWays[4] = vec3[](vec3(0, 0, 1), vec3(-1, 0, 0), vec3(0, 0, -1), vec3(1, 0, 0));
    return kWays[int(aNoted.z)];
}

// In big pixels a side is a whole number of them wide, and one too thin to see is left out: it would
// only put a step in the corners. `place` is a point at the back, and `front` the one before it.
vec4 withWholeSide(vec4 place, vec4 front)
{
    vec2 toPixels = uWindow * 0.5;
    vec2 at = front.xy / front.w * toPixels;
    vec2 side = place.xy / place.w * toPixels - at;
    vec2 wide = floor(abs(side) - 0.5);
    side = sign(side) * mix(vec2(0.0), wide, greaterThan(wide, vec2(2.5)));
    return vec4((at + side) / toPixels * place.w, place.zw);
}

// The corner in the block's own units, for the step being drawn.
vec3 placeOnBlock(vec3 toward)
{
    // A sharp block has nothing in the middle of its front: that's one more of its corners.
    float edge = aCut.x;
    vec2 corner = uSquare && aCorner == vec2(0.0) ? vec2(1.0) : aCorner;
    vec3 local;
    local.xy = corner * (aHalf.xy - aHalf.w) + aAround * (aHalf.w - edge + edge * aRim.x);
    local.z = aRim.z * (aHalf.z - edge) + edge * aRim.y;
    if (corner == vec2(0.0))
        local.xy = vec2(0.0);

    if (uSquare && uStage == 0)
        local *= 1.0 - abs(toward); // a flat card's shadow: a block's would have slanted corners
    return uSquare && uStage == 1 ? sharpOutline(corner) : local;
}

vec4 placeOnScreen(vec3 local, vec3 normal, vec3 toward)
{
    bool isLeftOut = uStage == 0 ? aTone.a < 0.5 : (uStage == 1 && aNoted.x > 0.5);
    if (isLeftOut)
        return vec4(2.0, 2.0, 2.0, 1.0);

    float size = min(aHalf.x, min(aHalf.y, aHalf.z)) * length(aBody[0].xyz);
    vec4 place = gvPlace((aBody * vec4(local, 1.0)).xyz, normal, size);
    float behind = -dot(local, toward);
    if (uStage != 2 || !uPixelled || behind <= 0.0)
        return place;

    vec4 front = uLens * uEye * aBody * vec4(local + 2.0 * behind * toward, 1.0);
    return withWholeSide(place, front);
}

void main()
{
    vHalf = aHalf;
    vCut = aCut;
    vTone = aTone.rgb;
    vNoted = aNoted.xy;
    vToward = towardViewer();
    vLocal = placeOnBlock(vToward);
    vLocalNormal = vec3(aAround * aRim.x, aRim.y);
    vNormal = normalize(mat3(aBody) * vLocalNormal);
    gl_Position = placeOnScreen(vLocal, vNormal, vToward);

    // The chequer moves with what it's on.
    vec4 anchor = uLens * uEye * (uStage == 0 ? uFloor : aBody) * vec4(0.0, 0.0, 0.0, 1.0);
    vChequerAt = floor(anchor.xy / anchor.w * uWindow * 0.5 + 0.5);
}
)";

const char* const kFragment = R"(
in vec3 vLocal;
in vec3 vLocalNormal;
in vec3 vNormal;
flat in vec4 vHalf;
flat in vec4 vCut;
flat in vec3 vTone;
flat in vec2 vNoted;
flat in vec3 vToward;
flat in vec2 vChequerAt;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // a number and a depth, for BigPixels

uniform sampler2D uPicture;
uniform vec2 uWindow;
uniform float uGroupRim;

float roundedBox(vec2 p, vec2 half_, float corner)
{
    vec2 q = abs(p) - half_ + corner;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - corner;
}

float brightnessOf(vec3 tone)
{
    return dot(tone, vec3(0.333));
}

uvec2 surfaceOf(uint part)
{
    bool isBare = vNoted.x > 0.5;
    uint dark = brightnessOf(vTone) < 0.2 ? 8u : 0u;
    uint number = isBare ? 0u : (uint(vNoted.y) << 4) | dark | part;
    return uvec2(number, floatBitsToUint(gl_FragCoord.z));
}

// Which part of a block: 0 its front, 5 a group's inside its rim, 6 a little screen (Screens.cpp),
// 7 the walls of its hollow, and 1 to 4 the right, left, top and bottom sides.
uint sideFacing(vec3 normal)
{
    if (abs(normal.x) > abs(normal.y))
        return normal.x > 0.0 ? 1u : 2u;
    return normal.y > 0.0 ? 3u : 4u;
}

vec3 shadeOf(vec3 normal)
{
    if (vNoted.x > 0.5)
        return vTone;
    if (!uSquare)
        return gvCel(vTone, normal);

    bool isInView = dot(vLocalNormal, vToward) > 0.5;
    return gvOneShade(vTone, !isInView, gl_FragCoord.xy - vChequerAt);
}

void drawOutline()
{
    if (vCut.y > 0.0 && vLocalNormal.z < -0.5)
        discard; // it would lie on the block's own back, seen through an open front
    fragColor = vec4(uInk, 1.0);
}

// Looking in through an open front: the scene's own picture is the back wall.
void drawHollowWall()
{
    bool isBackWall = vLocalNormal.z < -0.99;
    vec3 picture = texture(uPicture, gl_FragCoord.xy / uWindow).rgb;
    vec3 wall = mix(uPaper, uInk, 0.22);
    float seen = isBackWall ? 1.0 : smoothstep(0.55, 0.95, vCut.y);

    // Small papers go over the picture itself, so they leave it clear.
    fragColor = uPixelled ? vec4(wall, 1.0) * (1.0 - seen) : vec4(mix(wall, picture, seen), 1.0);
    surface = surfaceOf(7u);
}

// The front is flat, so text sits on it, but it's lit as if it were puffed up.
vec3 puffedNormal()
{
    if (vLocalNormal.z <= 0.0)
        return vNormal;

    vec2 out_ = vLocal.xy / vHalf.xy;
    return normalize(vNormal + vec3(out_ * out_ * out_ * vCut.z * vLocalNormal.z, 0.0));
}

// A line round a group's hole, and a thin one inside its edge: there's more in here.
vec3 withGroupLines(vec3 colour, bool isByHole, float rimPixels)
{
    if (isByHole)
        colour = uInk;

    float halfLine = max(uLine * 0.4, 0.6);
    float ink = 1.0 - smoothstep(halfLine - 0.5, halfLine + 0.5, rimPixels);
    return mix(colour, brightnessOf(vTone) < 0.5 ? mix(uInk, uPaper, 0.8) : uInk, ink);
}

void drawFace()
{
    // Widths are measured before any branch: OpenGL can't measure them inside one.
    float open = vCut.y;
    vec2 hole = vHalf.xy - uGroupRim;
    float toHole = roundedBox(vLocal.xy, hole * open, min(vHalf.w, min(hole.x, hole.y) * open));
    float holeLine = fwidth(toHole) * uLine;
    float toRim = roundedBox(vLocal.xy, hole, max(vHalf.w - uGroupRim, 0.0));
    float rimPixels = abs(toRim) / max(fwidth(toRim), 1e-5);

    bool isGroupFront = vLocalNormal.z > 0.99 && vCut.w > 0.5 && vToward.z > 0.5;
    if (isGroupFront && open > 0.0 && toHole < 0.0)
        discard;

    bool isSide = abs(vLocalNormal.z) <= 0.99;
    bool isInsideRim = isGroupFront && toRim < 0.0;
    surface = surfaceOf(isSide ? sideFacing(vLocalNormal) : (isInsideRim ? 5u : 0u));

    // BigPixels inks a group's lines itself, from the surfaces.
    vec3 colour = shadeOf(puffedNormal());
    if (isGroupFront && !uPixelled)
        colour = withGroupLines(colour, open > 0.0 && toHole < holeLine, rimPixels);
    fragColor = vec4(colour, 1.0);
}

void main()
{
    surface = uvec2(0u);
    if (uStage == 0)
        fragColor = gvShadow(gl_FragCoord.xy - vChequerAt);
    else if (uStage == 1)
        drawOutline();
    else if (!gl_FrontFacing)
        drawHollowWall();
    else
        drawFace();
}
)";

auto ShareOf(int step, int steps) -> float
{
    return static_cast<float>(step) / static_cast<float>(steps);
}

/// One turn round the block at one height of its rim.
void AddRing(std::vector<float>& shape, int cornerSteps, float rimAngle, float side)
{
    constexpr float kCorners[4][2] = {{1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
    for (int corner = 0; corner < 4; ++corner)
    {
        for (int step = 0; step <= cornerSteps; ++step)
        {
            const float turned = ShareOf(step, cornerSteps);
            const float angle = (static_cast<float>(corner) + turned) * kQuarter;
            shape.insert(shape.end(),
                         {kCorners[corner][0], kCorners[corner][1], std::cos(angle),
                          std::sin(angle), std::cos(rimAngle), std::sin(rimAngle), side});
        }
    }
}

/// The triangles between rings of `around` corners each, and those that close the front and the
/// back.
auto OrderOf(int around, int rings) -> std::vector<std::uint32_t>
{
    std::vector<std::uint32_t> order;
    const auto at = [&](int ring, int i) {
        return static_cast<std::uint32_t>(ring * around + i % around);
    };
    for (int ring = 0; ring + 1 < rings; ++ring)
        for (int i = 0; i < around; ++i)
        {
            order.insert(order.end(), {at(ring, i), at(ring + 1, i), at(ring, i + 1)});
            order.insert(order.end(), {at(ring, i + 1), at(ring + 1, i), at(ring + 1, i + 1)});
        }

    const auto front = static_cast<std::uint32_t>(rings * around);
    for (int i = 0; i < around; ++i)
    {
        order.insert(order.end(), {front, at(0, i), at(0, i + 1)});
        order.insert(order.end(), {front + 1, at(rings - 1, i + 1), at(rings - 1, i)});
    }
    return order;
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
uniform bool uSquare;
uniform bool uPixelled;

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
    if (uStage == 1 && !uSquare)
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
uniform bool uSquare;
uniform bool uPixelled;

bool gvIsDarkSquare(vec2 at)
{
    return mod(floor(at.x) + floor(at.y), 2.0) < 0.5;
}

vec4 gvShadow(vec2 at)
{
    if (uPixelled && !gvIsDarkSquare(at))
        discard;
    return vec4(uInk, uPixelled ? 0.45 : 0.17);
}

float gvBand(float light, float at)
{
    float soft = max(fwidth(light), 1e-4);
    return smoothstep(at - soft, at + soft, light);
}

// The side in view as it is, and the others one shade darker: flat, or in big pixels a chequer.
vec3 gvOneShade(vec3 tone, bool isSide, vec2 at)
{
    if (!isSide)
        return tone;

    bool isDark = dot(tone, vec3(0.333)) < 0.2;
    if (uPixelled)
        return gvIsDarkSquare(at) ? (isDark ? mix(tone, vec3(1.0), 0.5) : tone * 0.5) : tone;
    return isDark ? mix(tone, vec3(1.0), 0.28) : tone * 0.76;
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
    program.Set("uSquare", sheet.isSquare ? 1 : 0);
    program.Set("uPixelled", sheet.isPixelled ? 1 : 0);
    program.Set("uPicture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sheet.picture);
}

Solids::Solids()
    : m_program(std::string(SheetVertexGlsl()) + kVertex, std::string(CelGlsl()) + kFragment)
{
    static_assert(sizeof(Solid) == 32 * sizeof(float));
    glGenBuffers(1, &m_copies);
    m_round = MakeShape(9, 6);
    m_square = MakeShape(1, 1);
}

/// Rings from the front, over the rim, down the side, and round to the back.
auto Solids::MakeShape(int cornerSteps, int rimSteps) const -> Shape
{
    std::vector<float> corners;
    for (int step = 0; step <= rimSteps; ++step)
        AddRing(corners, cornerSteps, kQuarter * (1.0f - ShareOf(step, rimSteps)), 1.0f);
    for (int step = 0; step <= rimSteps; ++step)
        AddRing(corners, cornerSteps, -kQuarter * ShareOf(step, rimSteps), -1.0f);
    corners.insert(corners.end(), {0, 0, 0, 0, 0, 1, 1});   // the front's middle
    corners.insert(corners.end(), {0, 0, 0, 0, 0, -1, -1}); // and the back's
    const std::vector<std::uint32_t> order = OrderOf(4 * (cornerSteps + 1), 2 * (rimSteps + 1));

    Shape shape{.orderCount = static_cast<GLsizei>(order.size())};
    glGenVertexArrays(1, &shape.inputs);
    glGenBuffers(1, &shape.corners);
    glGenBuffers(1, &shape.order);
    glBindVertexArray(shape.inputs);

    glBindBuffer(GL_ARRAY_BUFFER, shape.corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(corners.size() * sizeof(float)),
                 corners.data(), GL_STATIC_DRAW);
    ReadFloats(0, 2, kShapeFloats, 0, false);
    ReadFloats(1, 2, kShapeFloats, 2, false);
    ReadFloats(2, 3, kShapeFloats, 4, false);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, shape.order);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(order.size() * sizeof(std::uint32_t)), order.data(),
                 GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    for (GLuint i = 0; i < 8; ++i)
        ReadFloats(3 + i, 4, kSolidFloats, static_cast<int>(i) * 4, true);
    return shape;
}

void Solids::Load(const std::vector<Solid>& solids)
{
    m_copyCount = static_cast<GLsizei>(solids.size());
    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(solids.size() * sizeof(Solid)),
                 solids.data(), GL_STREAM_DRAW);
}

void Solids::Draw(Stage stage, const Sheet& sheet) const
{
    if (m_copyCount == 0)
        return;

    SetSheet(m_program, sheet, stage);
    m_program.Set("uGroupRim", kGroupRim);
    const Shape& shape = sheet.isSquare ? m_square : m_round;
    glBindVertexArray(shape.inputs);
    if (stage == Stage::Outline)
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
    }
    glDrawElementsInstanced(GL_TRIANGLES, shape.orderCount, GL_UNSIGNED_INT, nullptr, m_copyCount);
    glDisable(GL_CULL_FACE);
}

} // namespace gv::prototype
