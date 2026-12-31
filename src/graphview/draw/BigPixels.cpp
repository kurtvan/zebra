// Finds edges between surfaces, and enlarges. See BigPixels.hpp.

#include "graphview/draw/BigPixels.hpp"

namespace gv::graphview {

namespace {

const char* const kVertex = R"(
void main()
{
    vec2 at = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0);
}
)";

// A surface is a number and a depth (see Solids.cpp). The number's lowest three bits say which part
// of its shape it is, the next that it's dark, and the rest which shape. 0: nothing to outline,
// so it's bare: a wire, or with the furthest depth nothing at all.
const char* const kOutlines = R"(
uniform usampler2D uSurfaces;
uniform vec3 uInk, uPaper;
uniform int uIsOnWhite;
out vec4 fragColor;

const ivec2 kBeside[4] = ivec2[](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));

bool isNothing(uvec2 surface)
{
    return surface.x == 0u && uintBitsToFloat(surface.y) >= 1.0;
}

// On a picture a wire has an edge of ink, laid where there's nothing.
bool isEdgeOfWire(ivec2 at, ivec2 last)
{
    for (int i = 0; i < 4; ++i)
    {
        uvec2 there = texelFetch(uSurfaces, clamp(at + kBeside[i], ivec2(0), last), 0).xy;
        if (there.x == 0u && !isNothing(there))
            return true;
    }
    return false;
}

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(uSurfaces, 0) - 1;
    uvec2 here = texelFetch(uSurfaces, at, 0).xy;
    if (here.x == 0u)
    {
        if (uIsOnWhite == 1 || !isNothing(here) || !isEdgeOfWire(at, last))
            discard;
        fragColor = vec4(uInk, 1.0);
        return;
    }

    bool isRim = false;  // where the shape ends, inked on the nearer of the two
    bool isFold = false; // between two parts of it, inked on the higher-numbered
    for (int i = 0; i < 4; ++i)
    {
        uvec2 there = texelFetch(uSurfaces, clamp(at + kBeside[i], ivec2(0), last), 0).xy;
        // A bare thing lying on a shape is no edge of it, though on a turned one it can be a
        // little deeper.
        float room = there.x == 0u ? 0.00025 : 0.0;
        if (there.x >> 4 != here.x >> 4)
            isRim = isRim || uintBitsToFloat(here.y) + room < uintBitsToFloat(there.y);
        else
            isFold = isFold || (here.x & 7u) > (there.x & 7u);
    }
    if (!isRim && !isFold)
        discard;

    // A dark shape's rim would be lost on a dark picture.
    bool isDark = (here.x & 8u) != 0u;
    bool isLight = isDark && (!isRim || uIsOnWhite == 0);
    fragColor = vec4(isLight ? mix(uInk, uPaper, 0.8) : uInk, 1.0);
}
)";

const char* const kBehind = R"(
uniform sampler2D uPicture;
uniform vec2 uSize;
uniform vec4 uPlace, uGround, uOver; // the place: left, bottom, right, top
uniform int uHasPicture;
out vec4 fragColor;

void main()
{
    vec2 at = (gl_FragCoord.xy / uSize - uPlace.xy) / (uPlace.zw - uPlace.xy);
    bool isOnPicture = all(greaterThanEqual(at, vec2(0.0))) && all(lessThanEqual(at, vec2(1.0)));
    vec3 seen = uGround.rgb;
    if (uHasPicture == 1 && isOnPicture)
        seen = textureLod(uPicture, at, 0.0).rgb;
    fragColor = vec4(mix(seen, uOver.rgb, uOver.a), 1.0);
}
)";

const char* const kEnlarge = R"(
uniform sampler2D uPicture;
uniform usampler2D uSurfaces;
uniform int uTimes;
out vec4 fragColor;

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy) / uTimes;
    fragColor = texelFetch(uPicture, at, 0);
    gl_FragDepth = uintBitsToFloat(texelFetch(uSurfaces, at, 0).y);
}
)";

} // namespace

BigPixels::BigPixels()
    : m_outlines("outlines", kVertex, kOutlines)
    , m_behind("picture behind", kVertex, kBehind)
    , m_enlarge("big pixels", kVertex, kEnlarge)
{
}

void BigPixels::DrawOutlines(const Paper& small, bool isOnWhite) const
{
    small.BeginInking();
    small.ReadIn(0, 1);
    glBindTexture(GL_TEXTURE_2D, 0); // it's being drawn on
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_empty);
    m_outlines.Use();
    m_outlines.Set("uSurfaces", 1);
    m_outlines.Set("uInk", kInk);
    m_outlines.Set("uPaper", kPaper);
    m_outlines.Set("uIsOnWhite", isOnWhite ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void BigPixels::LayBehind(const Backdrop& behind, int width, int height) const
{
    const Rect& place = behind.place;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, behind.picture);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_empty);
    m_behind.Use();
    m_behind.Set("uPicture", 0);
    m_behind.Set("uSize", static_cast<float>(width), static_cast<float>(height));
    m_behind.Set("uPlace", Shade{place.left, place.bottom, place.right, place.top});
    m_behind.Set("uGround", behind.ground);
    m_behind.Set("uOver", behind.over);
    m_behind.Set("uHasPicture", behind.picture != 0 ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void BigPixels::Enlarge(const Paper& small, int times) const
{
    small.ReadIn(0, 1);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // its colours already count how solid they are
    glBindVertexArray(m_empty);
    m_enlarge.Use();
    m_enlarge.Set("uPicture", 0);
    m_enlarge.Set("uSurfaces", 1);
    m_enlarge.Set("uTimes", times);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glDepthFunc(GL_LESS);
}

} // namespace gv::graphview
