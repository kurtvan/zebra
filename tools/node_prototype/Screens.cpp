// Little drawings of what each node makes. See Screens.hpp.

#include "Screens.hpp"

#include "Signals.hpp"

#include <algorithm>
#include <string>

namespace gv::prototype {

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

// `vAt` is 0..1 each way; `p` is the same in the node's units, so round things stay round.
const char* const kContent = R"(
in vec2 vAt;
uniform vec4 uFace;
uniform int uShows;
uniform float uSeconds, uBeat, uLfo, uScale, uOctaves, uHeight, uSunTurn, uSunTilt;
uniform float uShape, uStrength;
uniform vec3 uInk, uPaper;
uniform sampler2D uPicture;

float hash(vec2 p)
{
    p = fract(p * vec2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y) * p.x);
}
float noise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1, 0)), f.x),
               mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), f.x), f.y);
}
float layered(vec2 p, float layers)
{
    float sum = 0.0;
    float size = 0.5;
    for (int i = 0; i < 7; ++i)
    {
        sum += size * clamp(layers - float(i), 0.0, 1.0) * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p;
        size *= 0.5;
    }
    return sum;
}
float cover(float distance_)
{
    return clamp(0.5 - distance_ / fwidth(distance_), 0.0, 1.0);
}
float steps(float v)
{
    float s = v * 5.0;
    return (floor(s) + smoothstep(0.5 - fwidth(s), 0.5 + fwidth(s), fract(s) )) / 5.0;
}
float curve(float y, float at, float width)
{
    float slope = length(vec2(1.0, dFdx(at) / max(dFdx(vAt.x) * (uFace.z - uFace.x), 1e-6)));
    return cover(abs(y - at) / slope - width);
}

// How much ink there is at `p` on a screen this size, for each kind of screen.
float waveform(vec2 p, vec2 size)
{
    float wave = 0.0;
    for (int i = 1; i < 6; ++i)
        wave += sin(vAt.x * 9.0 * float(i) + uSeconds * (3.0 + float(i) * 2.0)) / float(i);
    return curve(p.y, size.y * (0.5 + 0.17 * wave * (0.55 + 0.7 * uBeat)), 1.6);
}
float bars(vec2 p, vec2 size)
{
    float bar = floor(vAt.x * 12.0);
    float tall = (0.15 + 0.75 * hash(vec2(bar, floor(uSeconds * 8.0))) * (0.35 + 0.65 * uBeat));
    tall *= mix(1.0, 0.35, bar / 12.0);
    float across = abs(fract(vAt.x * 12.0) - 0.5) - 0.3;
    return cover(max(across * size.x / 12.0, p.y - tall * size.y));
}
float sine(vec2 p, vec2 size)
{
    float ink = curve(p.y, size.y * (0.5 + 0.34 * sin(vAt.x * 12.566)), 1.6);
    vec2 dot_ = vec2(0.5, 0.5 + 0.34 * (uLfo * 2.0 - 1.0)) * size;
    return max(ink, cover(length(p - dot_) - 7.0));
}
float sun(vec2 p, vec2 size)
{
    vec2 middle = vec2(0.5 + uSunTurn / 420.0, 0.12 + uSunTilt / 85.0 * 0.62) * size;
    vec2 away = p - middle;
    float ink = cover(length(away) - size.y * 0.15);
    float ray = abs(fract(atan(away.y, away.x) / 6.28318 * 12.0) - 0.5) * 6.28318 / 12.0;
    float ring = abs(length(away) - size.y * 0.27) - size.y * 0.055;
    ink = max(ink, cover(max(ray * length(away) - 1.2, ring)));
    return max(ink, cover(abs(p.y - size.y * 0.14) - 0.8));
}
float contours(vec2 p)
{
    float ground = layered(p * 0.018 * uScale + uSeconds * 0.05, uOctaves);
    float level = ground * (2.0 + 7.0 * uHeight);
    return 1.0 - clamp(abs(fract(level) - 0.5) / fwidth(level) - 0.5, 0.0, 1.0);
}
// The scene's picture, cropped to fill the screen.
float picture(vec2 size)
{
    float shape = size.x / size.y;
    vec2 share = shape > uShape ? vec2(1.0, uShape / shape) : vec2(shape / uShape, 1.0);
    vec3 seen = texture(uPicture, (vAt - 0.5) * share + 0.5).rgb;
    return 1.0 - clamp((seen.g - uInk.g) / (uPaper.g - uInk.g), 0.0, 1.0);
}

float inkAt()
{
    vec2 size = uFace.zw - uFace.xy;
    vec2 p = vAt * size;
    if (uShows == 1)
        return waveform(p, size);
    if (uShows == 2)
        return bars(p, size);
    if (uShows == 3)
        return 1.0 - steps(noise(p * 0.045 * uScale + uSeconds * 0.15));
    if (uShows == 4)
        return 1.0 - steps(layered(p * 0.03 * uScale + uSeconds * 0.1, uOctaves) * 1.05);
    if (uShows == 5)
        return sine(p, size);
    if (uShows == 6)
        return sun(p, size);
    if (uShows == 7)
        return contours(p);
    return picture(size);
}
)";

/// On the shapes: round corners and a hairline round the edge.
const char* const kOnShapes = R"(
out vec4 fragColor;
uniform float uCorner;
void main()
{
    vec3 colour = mix(uPaper, uInk, inkAt());
    vec2 half_ = (uFace.zw - uFace.xy) * 0.5;
    vec2 q = abs(vAt * 2.0 - 1.0) * half_ - half_ + uCorner;
    float edge = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uCorner;
    float line = clamp(edge / fwidth(edge) + 2.0, 0.0, 1.0);
    fragColor = vec4(mix(colour, uInk, line), uStrength * cover(edge));
}
)";

/// In the places left clear on a Small paper, inside their outlines.
const char* const kInPlaces = R"(
out vec4 fragColor;
uniform sampler2D uSmall;
uniform usampler2D uSurfaces;
uniform int uTimes, uNumber;
uniform vec3 uUnder;
void main()
{
    vec3 colour = mix(uPaper, uInk, inkAt());
    ivec2 at = ivec2(gl_FragCoord.xy) / uTimes;
    bool isMine = int(texelFetch(uSurfaces, at, 0).x >> 4) == uNumber;
    bool isInk = texelFetch(uSmall, at, 0).a > 0.5;
    if (!isMine || isInk)
        discard;
    fragColor = vec4(mix(uUnder, colour, uStrength), 1.0);
}
)";

const char* const kPlace = R"(
uniform int uNumber;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out uvec2 surface; // see Solids.cpp
void main()
{
    fragColor = vec4(0.0);
    surface = uvec2((uint(uNumber) << 4) | 6u, floatBitsToUint(gl_FragCoord.z));
}
)";

} // namespace

Screens::Screens()
    : m_onShapes(kVertex, std::string(kContent) + kOnShapes)
    , m_inPlaces(kVertex, std::string(kContent) + kInPlaces)
    , m_place(kVertex, kPlace)
{
    glGenVertexArrays(1, &m_empty);
    glGenSamplers(1, &m_shrinks);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/// Smaller copies of the scene's picture, so it stays smooth on a little screen. Only if one
/// shows it.
void Screens::ShrinkPicture(const std::vector<ScreenLook>& looks, GLuint picture)
{
    const bool isShown = std::ranges::any_of(
        looks, [](const ScreenLook& look) { return look.shows == Screen::Picture; });
    if (!isShown)
        return;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glGenerateMipmap(GL_TEXTURE_2D);
}

void Screens::Begin(const Program& program, const ScreensNow& now) const
{
    const auto value = [&](SettingPlace place) { return now.graph.settings[place].now; };
    program.Use();
    program.Set("uView", now.view);
    program.Set("uSeconds", static_cast<float>(now.seconds));
    program.Set("uBeat", BeatAt(now.seconds));
    program.Set("uLfo", LfoNow(now.graph));
    program.Set("uScale", value(kNoiseScale));
    program.Set("uOctaves", value(kOctaves));
    program.Set("uHeight", value(kHeight));
    program.Set("uSunTurn", value(kSunTurn));
    program.Set("uSunTilt", value(kSunTilt));
    program.Set("uShape", now.shape);
    program.Set("uInk", kInk);
    program.Set("uPaper", kPaper);
    program.Set("uPicture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, now.picture);
    glBindSampler(0, m_shrinks);
    glBindVertexArray(m_empty);
}

void Screens::DrawOne(const Program& program, const ScreenLook& look) const
{
    program.Set("uBody", look.body);
    program.SetFace("uFace", look.face.left, look.face.bottom, look.face.right, look.face.top);
    program.Set("uUp", look.height);
    program.Set("uNumber", static_cast<int>(look.number));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Screens::Draw(const std::vector<ScreenLook>& looks, const ScreensNow& now) const
{
    if (looks.empty())
        return;

    ShrinkPicture(looks, now.picture);
    Begin(m_onShapes, now);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (const ScreenLook& look : looks)
    {
        m_onShapes.Set("uShows", static_cast<int>(look.shows));
        m_onShapes.Set("uStrength", look.strength);
        m_onShapes.Set("uCorner", look.corner);
        DrawOne(m_onShapes, look);
    }
    glBindSampler(0, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Screens::ClearPlaces(const std::vector<ScreenLook>& looks, const Mat4& view) const
{
    m_place.Use();
    m_place.Set("uView", view);
    glBindVertexArray(m_empty);
    for (const ScreenLook& look : looks)
        DrawOne(m_place, look);
}

void Screens::FillPlaces(const std::vector<ScreenLook>& looks,
                         const ScreensNow& now,
                         const Paper& small,
                         int times) const
{
    if (looks.empty())
        return;

    ShrinkPicture(looks, now.picture);
    small.ReadIn(1, 2);
    Begin(m_inPlaces, now);
    m_inPlaces.Set("uSmall", 1);
    m_inPlaces.Set("uSurfaces", 2);
    m_inPlaces.Set("uTimes", times);
    glDisable(GL_DEPTH_TEST); // the small paper already knows what's in front
    for (const ScreenLook& look : looks)
    {
        m_inPlaces.Set("uShows", static_cast<int>(look.shows));
        m_inPlaces.Set("uStrength", look.strength);
        m_inPlaces.Set("uUnder", look.under);
        DrawOne(m_inPlaces, look);
    }
    glBindSampler(0, 0);
}

} // namespace gv::prototype
