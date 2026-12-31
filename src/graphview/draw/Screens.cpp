// Small previews of what each node makes. See Screens.hpp.

#include "graphview/draw/Screens.hpp"

#include "graphview/StudyLook.hpp"

#include <string>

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

/// In the places left clear on a Small paper, inside their outlines. A picture looks as it does on
/// the 2D graph: the same shape, chequer, tint and fade.
const char* const kInPlaces = R"(
in vec2 vAt;
uniform vec4 uFace;
uniform sampler2D uSmall, uPicture, uFadingFrom;
uniform usampler2D uSurfaces;
uniform int uTimes, uNumber;
uniform float uShape, uMix, uStrength;
uniform int uHasPicture, uIsFading, uIsSeeThrough;
uniform vec4 uWell, uChequer, uTint;
uniform vec3 uUnder;
out vec4 fragColor;

// Smooth when it's small, too: then a pixel is the average of all it covers. Drawn at half its size
// or bigger, it's the picture itself. `covers` is a pixel's share of the picture.
vec4 smoothly(sampler2D picture, vec2 at, vec2 covers)
{
    vec2 texels = covers * vec2(textureSize(picture, 0));
    int times = clamp(int(ceil(max(texels.x, texels.y) * 0.5)), 1, 8);
    vec4 sum = vec4(0.0);
    for (int i = 0; i < times * times; ++i)
    {
        vec2 aside = (vec2(i % times, i / times) + 0.5) / float(times) - 0.5;
        vec4 seen = textureLod(picture, at + aside * covers, 0.0);
        sum += vec4(seen.rgb * seen.a, seen.a);
    }
    return vec4(sum.rgb / max(sum.a, 0.0001), sum.a / float(times * times));
}

vec3 over(vec4 top, vec3 under)
{
    return mix(under, top.rgb, top.a);
}

// The squares are as big as on the 2D graph, from the top left.
vec3 chequered(vec3 under, vec2 fromTopLeft)
{
    const float kSquare = 8.0;
    ivec2 square = ivec2(floor(fromTopLeft / kSquare));
    return (square.x + square.y) % 2 == 0 ? over(uChequer, under) : under;
}

void main()
{
    ivec2 place = ivec2(gl_FragCoord.xy) / uTimes;
    bool isMine = int(texelFetch(uSurfaces, place, 0).x >> 4) == uNumber;
    bool isInk = texelFetch(uSmall, place, 0).a > 0.5;

    // As big as fits on the screen, and never stretched.
    vec2 size = uFace.zw - uFace.xy;
    float shape = size.x / size.y;
    vec2 share = shape > uShape ? vec2(uShape / shape, 1.0) : vec2(1.0, shape / uShape);
    vec2 at = (vAt - 0.5) / share + 0.5;
    vec2 covers = fwidth(at);
    if (!isMine || isInk)
        discard;

    vec3 colour = uWell.rgb;
    bool isOnPicture = all(greaterThanEqual(at, vec2(0.0))) && all(lessThanEqual(at, vec2(1.0)));
    if (uHasPicture == 1 && isOnPicture)
    {
        if (uIsSeeThrough == 1)
            colour = chequered(colour, vec2(at.x, 1.0 - at.y) * share * size);
        if (uIsFading == 1)
            colour = over(smoothly(uFadingFrom, at, covers), colour);
        colour = over(smoothly(uPicture, at, covers) * uTint * vec4(1.0, 1.0, 1.0, uMix), colour);
    }
    fragColor = vec4(mix(uUnder, colour, uStrength), 1.0);
}
)";

const char* const kPlace = R"(
uniform int uNumber, uIsOnDark;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // see Solids.cpp
void main()
{
    fragColor = vec4(0.0);
    surface = uvec2((uint(uNumber) << 4) | (uIsOnDark == 1 ? 14u : 6u), floatBitsToUint(gl_FragCoord.z));
}
)";

/// Not if it was deleted meanwhile, which would leave another picture showing in its place.
auto IsThere(GLuint texture) -> bool
{
    return texture != 0 && glIsTexture(texture) == GL_TRUE;
}

void BindPicture(GLenum unit, GLuint texture)
{
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

} // namespace

Screens::Screens()
    : m_inPlaces("previews", kVertex, kInPlaces)
    , m_place("previews' places", kVertex, kPlace)
{
    for (const GLenum filter : {GL_TEXTURE_MAG_FILTER, GL_TEXTURE_MIN_FILTER})
        glSamplerParameteri(m_smooth, filter, GL_LINEAR);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
        glSamplerParameteri(m_smooth, wrap, GL_CLAMP_TO_EDGE);
}

void Screens::Begin(const ScreenColours& colours, const Mat4& view) const
{
    m_inPlaces.Use();
    m_inPlaces.Set("uView", view);
    m_inPlaces.Set("uWell", colours.well);
    m_inPlaces.Set("uChequer", colours.chequer);
    m_inPlaces.Set("uPicture", 0);
    m_inPlaces.Set("uSmall", 1);
    m_inPlaces.Set("uSurfaces", 2);
    m_inPlaces.Set("uFadingFrom", 3);
    glBindSampler(0, m_smooth);
    glBindSampler(3, m_smooth);
    glBindVertexArray(m_empty);
}

void Screens::ShowPicture(const ScreenPicture& picture) const
{
    const bool isThere = IsThere(picture.texture);
    const bool isFading = IsThere(picture.fadingFrom);
    m_inPlaces.Set("uHasPicture", isThere ? 1 : 0);
    m_inPlaces.Set("uIsFading", isFading ? 1 : 0);
    m_inPlaces.Set("uIsSeeThrough", picture.isSeeThrough ? 1 : 0);
    m_inPlaces.Set("uShape", picture.shape);
    m_inPlaces.Set("uMix", isFading ? picture.mix : 1.0f);
    BindPicture(GL_TEXTURE3, isFading ? picture.fadingFrom : 0);
    BindPicture(GL_TEXTURE0, isThere ? picture.texture : 0);
}

void Screens::DrawOne(const Program& program, const ScreenLook& look) const
{
    program.Set("uBody", look.body);
    program.SetFace("uFace", look.face.left, look.face.bottom, look.face.right, look.face.top);
    program.Set("uUp", look.height);
    program.Set("uNumber", static_cast<int>(look.number));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Screens::ClearPlaces(const std::vector<ScreenLook>& looks, const Mat4& view) const
{
    m_place.Use();
    m_place.Set("uView", view);
    m_place.Set("uIsOnDark", StudyNow().isOn() ? 1 : 0);
    glBindVertexArray(m_empty);
    for (const ScreenLook& look : looks)
        DrawOne(m_place, look);
}

void Screens::FillPlaces(const std::vector<ScreenLook>& looks,
                         const ScreenColours& colours,
                         const Mat4& view,
                         const Paper& small,
                         int times) const
{
    constexpr Shade kAsItIs{1.0f, 1.0f, 1.0f, 1.0f};
    if (looks.empty())
        return;

    small.ReadIn(1, 2);
    Begin(colours, view);
    m_inPlaces.Set("uTimes", times);
    glDisable(GL_DEPTH_TEST); // the small paper already knows what's in front
    for (const ScreenLook& look : looks)
    {
        ShowPicture(look.picture);
        m_inPlaces.Set("uTint", look.picture.isOld ? colours.old : kAsItIs);
        m_inPlaces.Set("uStrength", look.strength);
        m_inPlaces.Set("uUnder", look.under);
        DrawOne(m_inPlaces, look);
    }
    glBindSampler(0, 0);
    glBindSampler(3, 0);
}

} // namespace gv::graphview
