// The block's shape and its shading. See Solids.hpp.

#include "Solids.hpp"

#include "Face.hpp"

#include <array>
#include <vector>

namespace gv::prototype {

namespace {

constexpr int kCornerFloats = 6;
constexpr int kSolidFloats = sizeof(Solid) / sizeof(float);
constexpr GLsizei kCornerCount = 36;

const char* const kVertex = R"(
layout(location = 0) in vec3 aCorner; // -1 or 1 each way
layout(location = 1) in vec3 aNormal;
layout(location = 2) in mat4 aBody;
layout(location = 6) in vec4 aHalf;   // half size, how open
layout(location = 7) in vec4 aTone;   // tone, casts a shadow
layout(location = 8) in vec4 aNoted;  // bare, its number in the frame, plain, is a group

uniform int uStage; // 0 shadow, 1 outline, 2 tone
uniform mat4 uEye, uLens, uFloor, uFloorUndone;
uniform vec2 uWindow;
uniform float uLine;
uniform bool uPixelled;

out vec3 vLocal;
out vec3 vLocalNormal;
flat out vec4 vHalf;
flat out vec3 vTone;
flat out vec4 vNoted;
flat out vec2 vChequerAt;

const float kFloorBehind = -71.5;

// The outline is a bigger block round it, so its corners stay sharp too.
vec3 outlineCorner()
{
    vec4 middle = uLens * uEye * aBody * vec4(0.0, 0.0, 0.0, 1.0);
    float pixels = length(aBody[0].xyz) * uLens[1][1] / middle.w * uWindow.y * 0.5;
    float line = min(uLine, min(aHalf.x, aHalf.y) * pixels * 0.25);
    return aCorner * (aHalf.xyz + line / pixels);
}

// 1 if the block's front is towards the viewer, and -1 if its back is.
float nearerEnd()
{
    mat4 toEye = uEye * aBody;
    return toEye[2].z >= 0.0 ? 1.0 : -1.0;
}

// In big pixels a side is a whole number of them wide, and one too thin to see is left out: it
// would only put a step in the corners. `place` is a point at the far end, and `front` the one
// before it.
vec4 withWholeSide(vec4 place, vec4 front)
{
    vec2 toPixels = uWindow * 0.5;
    vec2 at = front.xy / front.w * toPixels;
    vec2 side = place.xy / place.w * toPixels - at;
    vec2 wide = floor(abs(side) - 0.5);
    side = sign(side) * mix(vec2(0.0), wide, greaterThan(wide, vec2(2.5)));
    return vec4((at + side) / toPixels * place.w, place.zw);
}

// A flat card's, on the floor behind: a block's would have slanted corners.
vec4 shadowOnScreen(vec3 local)
{
    vec3 world = (aBody * vec4(local, 1.0)).xyz;
    world.z = aBody[3].z;
    vec3 onFloor = (uFloorUndone * vec4(world, 1.0)).xyz;
    onFloor.xy += (onFloor.z - kFloorBehind) * vec2(0.30, -0.42);
    onFloor.z = kFloorBehind;
    return uLens * uEye * uFloor * vec4(onFloor, 1.0);
}

vec4 placeOnScreen(vec3 local)
{
    bool isLeftOut = uStage == 0 ? aTone.a < 0.5 : (uStage == 1 && aNoted.x > 0.5);
    if (isLeftOut)
        return vec4(2.0, 2.0, 2.0, 1.0);
    if (uStage == 0)
        return shadowOnScreen(local);

    vec4 place = uLens * uEye * aBody * vec4(local, 1.0);
    bool isFarEnd = local.z * nearerEnd() < 0.0;
    if (uStage != 2 || !uPixelled || !isFarEnd)
        return place;

    vec4 front = uLens * uEye * aBody * vec4(local.xy, -local.z, 1.0);
    return withWholeSide(place, front);
}

void main()
{
    vHalf = aHalf;
    vTone = aTone.rgb;
    vNoted = aNoted;
    vLocal = uStage == 1 ? outlineCorner() : aCorner * aHalf.xyz;
    vLocalNormal = aNormal;
    gl_Position = placeOnScreen(vLocal);

    // The chequer moves with what it's on.
    vec4 anchor = uLens * uEye * (uStage == 0 ? uFloor : aBody) * vec4(0.0, 0.0, 0.0, 1.0);
    vChequerAt = floor(anchor.xy / anchor.w * uWindow * 0.5 + 0.5);
}
)";

const char* const kFragment = R"(
in vec3 vLocal;
in vec3 vLocalNormal;
flat in vec4 vHalf; // and how open it is
flat in vec3 vTone;
flat in vec4 vNoted; // see aNoted
flat in vec2 vChequerAt;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // a number and a depth, for BigPixels

uniform sampler2D uPicture;
uniform vec2 uWindow;
uniform int uStage;
uniform float uGroupRim, uLine;
uniform vec3 uInk, uPaper;
uniform bool uPixelled;

bool isDarkSquare(vec2 at)
{
    return mod(floor(at.x) + floor(at.y), 2.0) < 0.5;
}

float toBox(vec2 p, vec2 half_)
{
    vec2 q = abs(p) - half_;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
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

// The front and back as they are, and the sides one shade darker: flat, or in big pixels a chequer.
vec3 shaded(vec3 tone)
{
    bool isSide = abs(vLocalNormal.z) < 0.5;
    if (!isSide || vNoted.x > 0.5 || vNoted.z > 0.5)
        return tone;

    bool isDark = brightnessOf(tone) < 0.2;
    if (!uPixelled)
        return isDark ? mix(tone, vec3(1.0), 0.28) : tone * 0.76;
    if (!isDarkSquare(gl_FragCoord.xy - vChequerAt))
        return tone;
    return isDark ? mix(tone, vec3(1.0), 0.5) : tone * 0.5;
}

void drawShadow()
{
    if (uPixelled && !isDarkSquare(gl_FragCoord.xy - vChequerAt))
        discard;
    fragColor = vec4(uInk, uPixelled ? 0.45 : 0.17);
}

void drawOutline()
{
    if (vHalf.w > 0.0 && vLocalNormal.z < -0.5)
        discard; // it would lie on the block's own back, seen through an open front
    fragColor = vec4(uInk, 1.0);
}

// Looking in through an open front: the scene's own picture is the back wall.
void drawHollowWall()
{
    bool isBackWall = vLocalNormal.z < -0.99;
    vec3 picture = texture(uPicture, gl_FragCoord.xy / uWindow).rgb;
    vec3 wall = mix(uPaper, uInk, 0.22);
    float seen = isBackWall ? 1.0 : smoothstep(0.55, 0.95, vHalf.w);

    // Small papers go over the picture itself, so they leave it clear.
    fragColor = uPixelled ? vec4(wall, 1.0) * (1.0 - seen) : vec4(mix(wall, picture, seen), 1.0);
    surface = surfaceOf(7u);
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
    float open = vHalf.w;
    vec2 hole = vHalf.xy - uGroupRim;
    float toHole = toBox(vLocal.xy, hole * open);
    float holeLine = fwidth(toHole) * uLine;
    float toRim = toBox(vLocal.xy, hole);
    float rimPixels = abs(toRim) / max(fwidth(toRim), 1e-5);

    bool isGroupFront = vLocalNormal.z > 0.99 && vNoted.w > 0.5;
    if (isGroupFront && open > 0.0 && toHole < 0.0)
        discard;

    bool isSide = abs(vLocalNormal.z) <= 0.99;
    bool isInsideRim = isGroupFront && toRim < 0.0;
    surface = surfaceOf(isSide ? sideFacing(vLocalNormal) : (isInsideRim ? 5u : 0u));

    // BigPixels inks a group's lines itself, from the surfaces.
    vec3 colour = shaded(vTone);
    if (isGroupFront && !uPixelled)
        colour = withGroupLines(colour, open > 0.0 && toHole < holeLine, rimPixels);
    fragColor = vec4(colour, 1.0);
}

void main()
{
    surface = uvec2(0u);
    if (uStage == 0)
        drawShadow();
    else if (uStage == 1)
        drawOutline();
    else if (!gl_FrontFacing)
        drawHollowWall();
    else
        drawFace();
}
)";

/// Two triangles for each of the block's six sides: a corner and the way its side faces.
auto MakeCorners() -> std::vector<float>
{
    constexpr float kTriangles[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    std::vector<float> corners;
    for (std::size_t axis = 0; axis < 3; ++axis)
        for (const float side : {-1.0f, 1.0f})
            for (const auto& spot : kTriangles)
            {
                // The other two ways, in the order that keeps the corners turning left as seen
                // from outside.
                std::array<float, 6> corner{};
                corner[axis] = corner[axis + 3] = side;
                corner[(axis + 1) % 3] = spot[0] * side;
                corner[(axis + 2) % 3] = spot[1];
                corners.insert(corners.end(), corner.begin(), corner.end());
            }
    return corners;
}

} // namespace

Solids::Solids()
    : m_program(kVertex, kFragment)
{
    static_assert(sizeof(Solid) == 28 * sizeof(float));
    const std::vector<float> corners = MakeCorners();
    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_corners);
    glGenBuffers(1, &m_copies);
    glBindVertexArray(m_shape);

    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(corners.size() * sizeof(float)),
                 corners.data(), GL_STATIC_DRAW);
    ReadFloats(0, 3, kCornerFloats, 0, false);
    ReadFloats(1, 3, kCornerFloats, 3, false);

    glBindBuffer(GL_ARRAY_BUFFER, m_copies);
    for (GLuint i = 0; i < 7; ++i)
        ReadFloats(2 + i, 4, kSolidFloats, static_cast<int>(i) * 4, true);
}

void Solids::SetSheet(const Sheet& sheet, Stage stage) const
{
    m_program.Use();
    m_program.Set("uStage", static_cast<int>(stage));
    m_program.Set("uEye", sheet.eye);
    m_program.Set("uLens", sheet.lens);
    m_program.Set("uFloor", sheet.floor);
    m_program.Set("uFloorUndone", Undone(sheet.floor));
    m_program.Set("uWindow", sheet.width, sheet.height);
    m_program.Set("uLine", sheet.line);
    m_program.Set("uInk", kInk);
    m_program.Set("uPaper", kPaper);
    m_program.Set("uPixelled", sheet.isPixelled ? 1 : 0);
    m_program.Set("uPicture", 0);
    m_program.Set("uGroupRim", kGroupRim);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sheet.picture);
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

    SetSheet(sheet, stage);
    glBindVertexArray(m_shape);
    if (stage == Stage::Outline)
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
    }
    glDrawArraysInstanced(GL_TRIANGLES, 0, kCornerCount, m_copyCount);
    glDisable(GL_CULL_FACE);
}

} // namespace gv::prototype
