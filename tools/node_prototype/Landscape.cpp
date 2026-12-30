// A noise landscape in flat greys with contour lines. See Landscape.hpp.

#include "Landscape.hpp"

#include <algorithm>

namespace gv::prototype {

namespace {

constexpr int kMostAcross = 1120; // pixels: it's shown pale and soft, so more wouldn't be seen

const char* const kFullWindow = R"(
out vec2 vAt;
void main()
{
    vAt = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vAt * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* const kLandscape = R"(
in vec2 vAt;
out vec4 fragColor;
uniform float uShape, uFlown, uHeight, uHaze, uScale, uOctaves, uContrast, uEyeHeight;
uniform vec3 uToSun, uInk, uPaper;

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

float ground(vec2 p, float octaves)
{
    p *= 0.32 * uScale;
    float sum = 0.0;
    float size = 0.5;
    for (int i = 0; float(i) < octaves; ++i)
    {
        sum += size * min(octaves - float(i), 1.0) * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p;
        size *= 0.5;
    }
    return (sum - 0.25) * 2.6 * uHeight;
}

float band(float value, float at)
{
    return smoothstep(at - 0.02, at + 0.02, value);
}

void main()
{
    vec2 screen = (vAt * 2.0 - 1.0) * vec2(uShape, 1.0);
    vec3 eye = vec3(0.0, uEyeHeight + 0.55, -uFlown);
    vec3 along = normalize(vec3(screen.x, screen.y - 0.36, -1.9));

    float travelled = 0.05;
    bool isGround = false;
    for (int i = 0; i < 90 && travelled < 30.0; ++i)
    {
        vec3 p = eye + along * travelled;
        // The small bumps only matter close up.
        float octaves = min(uOctaves, max(6.0 - travelled * 0.3, 2.0));
        float above = p.y - ground(p.xz, octaves);
        if (above < 0.002 * travelled)
        {
            isGround = true;
            break;
        }
        travelled += max(above * 0.5, 0.006 * travelled);
    }

    // Sky: bare paper, with the sun as a ringed disc.
    float toSun = acos(clamp(dot(along, uToSun), -1.0, 1.0));
    float ring = 1.0 - smoothstep(0.002, 0.004, abs(toSun - 0.075));
    float tone = mix(1.0, 0.35, ring);

    if (isGround)
    {
        vec3 p = eye + along * travelled;
        float d = 0.004 * travelled + 0.004;
        float h = ground(p.xz, uOctaves);
        vec3 normal = normalize(vec3(h - ground(p.xz + vec2(d, 0), uOctaves), d,
                                h - ground(p.xz + vec2(0, d), uOctaves)));
        float light = dot(normal, uToSun);
        tone = 0.34 + 0.26 * band(light, 0.12) + 0.26 * band(light, 0.48);

        float level = h * 5.0;
        float line = abs(fract(level) - 0.5) / max(fwidth(level), 1e-3);
        tone *= mix(0.55, 1.0, clamp(line - 0.2, 0.0, 1.0));
        tone = mix(1.0, tone, exp(-travelled * travelled * 0.02 * uHaze * 1.6));
    }

    tone = clamp((tone - 0.6) * uContrast + 0.6, 0.0, 1.0);
    fragColor = vec4(mix(uInk, uPaper, tone), 1.0);
}
)";

const char* const kPaled = R"(
in vec2 vAt;
out vec4 fragColor;
uniform sampler2D uPicture;
uniform vec3 uPaper;
uniform float uPale;
void main()
{
    fragColor = vec4(mix(texture(uPicture, vAt).rgb, uPaper, uPale), 1.0);
}
)";

void MakeTarget(GLuint target, GLuint texture, int width, int height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
}

auto DirectionToSun(const Graph& graph) -> Vec3
{
    constexpr float kRadians = 3.14159265f / 180.0f;
    const float turn = graph.settings[kSunTurn].now * kRadians;
    const float tilt = graph.settings[kSunTilt].now * kRadians;
    return {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
}

} // namespace

Landscape::Landscape()
    : m_draw(kFullWindow, kLandscape)
    , m_copy(kFullWindow, kPaled)
{
    glGenVertexArrays(1, &m_empty);
    glGenFramebuffers(1, &m_target);
    glGenFramebuffers(1, &m_paledTarget);
    glGenTextures(1, &m_picture);
    glGenTextures(1, &m_paled);
}

void Landscape::Resize(int width, int height)
{
    if (width == m_width && height == m_height)
        return;

    m_width = width;
    m_height = height;
    MakeTarget(m_target, m_picture, width, height);
    MakeTarget(m_paledTarget, m_paled, width, height);
}

void Landscape::Draw(const Graph& graph, float seconds, int windowWidth, int windowHeight)
{
    const auto now = [&](SettingPlace place) { return graph.settings[place].now; };
    m_flown += seconds * now(kSpeed);
    const int width = std::min(windowWidth / 2, kMostAcross);
    Resize(std::max(width, 1), std::max(width * windowHeight / windowWidth, 1));

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glViewport(0, 0, m_width, m_height);
    glBindVertexArray(m_empty);
    glActiveTexture(GL_TEXTURE0);

    glBindFramebuffer(GL_FRAMEBUFFER, m_target);
    m_draw.Use();
    m_draw.Set("uShape", static_cast<float>(m_width) / static_cast<float>(m_height));
    m_draw.Set("uFlown", m_flown);
    m_draw.Set("uHeight", now(kHeight));
    m_draw.Set("uHaze", now(kHaze));
    m_draw.Set("uScale", now(kNoiseScale));
    m_draw.Set("uOctaves", now(kOctaves));
    m_draw.Set("uContrast", now(kContrast));
    m_draw.Set("uEyeHeight", now(kCameraHeight));
    m_draw.Set("uToSun", DirectionToSun(graph));
    m_draw.Set("uInk", kInk);
    m_draw.Set("uPaper", kPaper);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, m_paledTarget);
    glBindTexture(GL_TEXTURE_2D, m_picture);
    m_copy.Use();
    m_copy.Set("uPicture", 0);
    m_copy.Set("uPaper", kPaper);
    m_copy.Set("uPale", 0.58f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Landscape::FillWindow() const
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_empty);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_paled);
    m_copy.Use();
    m_copy.Set("uPicture", 0);
    m_copy.Set("uPaper", kPaper);
    m_copy.Set("uPale", 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

} // namespace gv::prototype
