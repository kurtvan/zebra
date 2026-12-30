// Small previews of what each node makes. See Screens.hpp.

#include "graphview/draw/Screens.hpp"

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

// `vAt` is 0..1 each way; `p` is the same in the node's units, so round things stay round.
const char* const kContent = R"(
in vec2 vAt;
uniform vec4 uFace;
uniform int uShows;
uniform float uSeconds, uScale, uOctaves, uHeight;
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

// How much ink there is at `p`, for each kind of preview.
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
        return 1.0 - steps(noise(p * 0.045 * uScale + uSeconds * 0.15));
    if (uShows == 2)
        return contours(p);
    return picture(size);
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

/// The width of the picture that's bound, or of one of its smaller copies. 0: it isn't there.
auto WidthOfCopy(GLint copy) -> GLint
{
    GLint width = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, copy, GL_TEXTURE_WIDTH, &width);
    return width;
}

/// The same picture's shape, width over height.
auto PictureShape() -> float
{
    GLint height = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    return height > 0 ? static_cast<float>(WidthOfCopy(0)) / static_cast<float>(height) : 1.0f;
}

} // namespace

Screens::Screens()
    : m_inPlaces("previews", kVertex, std::string(kContent) + kInPlaces)
    , m_place("previews' places", kVertex, kPlace)
{
    glSamplerParameteri(m_shrinks, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_shrinks, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Screens::Begin(const ScreensNow& now) const
{
    m_inPlaces.Use();
    m_inPlaces.Set("uView", now.view);
    m_inPlaces.Set("uSeconds", static_cast<float>(now.seconds));
    m_inPlaces.Set("uScale", now.noise.scale);
    m_inPlaces.Set("uOctaves", now.noise.octaves);
    m_inPlaces.Set("uHeight", now.noise.height);
    m_inPlaces.Set("uInk", kInk);
    m_inPlaces.Set("uPaper", kPaper);
    m_inPlaces.Set("uPicture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, now.picture);
    m_inPlaces.Set("uShape", PictureShape());
    // Without any smaller copies, a sampler that wants them would read black.
    glSamplerParameteri(m_shrinks, GL_TEXTURE_MIN_FILTER,
                        WidthOfCopy(1) > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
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

    small.ReadIn(1, 2);
    Begin(now);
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

} // namespace gv::graphview
