// A noise landscape in flat greys with contour lines. See Landscape.hpp.

#include "Landscape.hpp"

#include "DemoGraph.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace gv::prototype {

using namespace graphview;

namespace {

const char* const kFullWindow = R"(
out vec2 vAt;
void main()
{
    vAt = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vAt * 2.0 - 1.0, 0.0, 1.0);
}
)";

// The ground, and how to walk along a line of sight until it meets it.
const char* const kGround = R"(
in vec2 vAt;
uniform float uShape, uFlown, uHeight, uScale, uOctaves, uEyeHeight;
uniform sampler2D uRandom;
const float kFarthest = 30.0;

// Four random numbers with one look at uRandom, which is faster than working them out.
float noise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = p - cell;
    f = f * f * (3.0 - 2.0 * f);
    vec4 corners = textureGather(uRandom, (cell + 1.0) / vec2(textureSize(uRandom, 0)));
    return mix(mix(corners.w, corners.z, f.x), mix(corners.x, corners.y, f.x), f.y);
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

vec3 eyePlace()
{
    return vec3(0.0, uEyeHeight + 0.55, -uFlown);
}

vec3 sightAt(vec2 at)
{
    vec2 screen = (at * 2.0 - 1.0) * vec2(uShape, 1.0);
    return normalize(vec3(screen.x, screen.y - 0.36, -1.9));
}

float heightAbove(vec3 along, float travelled)
{
    // The small bumps only matter close up.
    float octaves = min(uOctaves, max(6.0 - travelled * 0.3, 2.0));
    vec3 p = eyePlace() + along * travelled;
    return p.y - ground(p.xz, octaves);
}

// The last step above the ground (x) and the first one under it (y), from `start` on. Both are
// kFarthest if there's only sky.
vec2 walkToGround(vec3 along, float start)
{
    // Nothing is higher than this, so a line of sight can go straight down to it.
    float highest = 0.75 * 2.6 * uHeight;
    float above = eyePlace().y - highest;
    if (above > 0.0)
        start = along.y < 0.0 ? max(start, above / -along.y) : kFarthest;

    float before = start;
    float travelled = start;
    for (int i = 0; i < 120 && travelled < kFarthest; ++i)
    {
        float height = heightAbove(along, travelled);
        if (height < 0.0)
            return vec2(before, travelled);

        before = travelled;
        travelled += max(height * 0.5, 0.006 * travelled);
    }
    return vec2(kFarthest);
}
)";

// A first, small picture: how far each line of sight can go before it's near the ground.
const char* const kDistance = R"(
out float distance_;
void main()
{
    distance_ = walkToGround(sightAt(vAt), 0.05).x;
}
)";

const char* const kLandscape = R"(
out vec4 fragColor;
uniform float uHaze, uContrast;
uniform vec3 uToSun, uInk, uPaper;
uniform sampler2D uDistance;

float band(float value, float at)
{
    return smoothstep(at - 0.02, at + 0.02, value);
}

// The nearest of the first picture's distances round here, and a little less.
float safeStart()
{
    ivec2 size = textureSize(uDistance, 0);
    ivec2 middle = ivec2(vAt * vec2(size));
    float nearest = kFarthest;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
        {
            ivec2 at = clamp(middle + ivec2(x, y), ivec2(0), size - 1);
            nearest = min(nearest, texelFetch(uDistance, at, 0).r);
        }
    return nearest * 0.97;
}

// Exactly where the ground is, so it doesn't matter where the walk began.
float distanceToGround(vec3 along)
{
    vec2 around = walkToGround(along, safeStart());
    if (around.y >= kFarthest)
        return kFarthest;

    // Aims for where the slope between the two would meet the ground.
    vec2 heights = vec2(heightAbove(along, around.x), heightAbove(along, around.y));
    for (int i = 0; i < 3; ++i)
    {
        float share = clamp(heights.x / max(heights.x - heights.y, 1e-6), 0.05, 0.95);
        float middle = mix(around.x, around.y, share);
        float height = heightAbove(along, middle);
        if (height < 0.0)
        {
            around.y = middle;
            heights.y = height;
        }
        else
        {
            around.x = middle;
            heights.x = height;
        }
    }
    float share = clamp(heights.x / max(heights.x - heights.y, 1e-6), 0.0, 1.0);
    return mix(around.x, around.y, share);
}

// Bare paper, with the sun as a ringed disc.
float skyTone(vec3 along)
{
    float toSun = acos(clamp(dot(along, uToSun), -1.0, 1.0));
    float ring = 1.0 - smoothstep(0.002, 0.004, abs(toSun - 0.075));
    return mix(1.0, 0.35, ring);
}

// Three greys by how much sun it gets, with lines along places of the same height.
float groundTone(vec3 p, float travelled)
{
    float d = 0.004 * travelled + 0.004;
    float h = ground(p.xz, uOctaves);
    vec3 normal = normalize(vec3(h - ground(p.xz + vec2(d, 0), uOctaves), d,
                                 h - ground(p.xz + vec2(0, d), uOctaves)));
    float light = dot(normal, uToSun);
    float tone = 0.34 + 0.26 * band(light, 0.12) + 0.26 * band(light, 0.48);

    float level = h * 5.0;
    float line = abs(fract(level) - 0.5) / max(fwidth(level), 1e-3);
    tone *= mix(0.55, 1.0, clamp(line - 0.2, 0.0, 1.0));
    return mix(1.0, tone, exp(-travelled * travelled * 0.02 * uHaze * 1.6));
}

void main()
{
    vec3 along = sightAt(vAt);
    float travelled = distanceToGround(along);
    float tone = travelled < kFarthest ? groundTone(eyePlace() + along * travelled, travelled)
                                       : skyTone(along);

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
    vec3 picture = texture(uPicture, vAt).rgb;
    fragColor = vec4(mix(picture, uPaper, uPale), 1.0);
}
)";

void MakeTarget(GLuint target, GLuint texture, GLenum format, int width, int height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(format), width, height, 0, GL_RED, GL_FLOAT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
}

/// A square of random numbers, 0 to 1, that repeats. The same ones on every run.
auto MakeRandom() -> GLuint
{
    constexpr int kSide = 1024;
    std::mt19937 random{7};
    std::vector<float> numbers(static_cast<std::size_t>(kSide * kSide));
    for (float& number : numbers)
        number = static_cast<float>(random() >> 8) / 16777216.0f;

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, kSide, kSide, 0, GL_RED, GL_FLOAT, numbers.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return texture;
}

auto DirectionToSun(const Graph& graph) -> Vec3
{
    constexpr float kRadians = 3.14159265f / 180.0f;
    const float turn = graph.settings[kSunTurn].now * kRadians;
    const float tilt = graph.settings[kSunTilt].now * kRadians;
    return {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
}

/// The first picture is this much smaller each way.
auto SmallSide(int pixels) -> int
{
    return std::max(pixels / 4, 1);
}

} // namespace

Landscape::Landscape()
    : m_measure("landscape's distances", kFullWindow, std::string(kGround) + kDistance)
    , m_draw("landscape", kFullWindow, std::string(kGround) + kLandscape)
    , m_copy("paled landscape", kFullWindow, kPaled)
{
    glGenVertexArrays(1, &m_empty);
    m_random = MakeRandom();
    glGenFramebuffers(1, &m_target);
    glGenFramebuffers(1, &m_distanceTarget);
    glGenTextures(1, &m_distance);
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
    MakeTarget(m_target, m_picture, GL_RGBA8, width, height);
    MakeTarget(m_paledTarget, m_paled, GL_RGBA8, width, height);
    MakeTarget(m_distanceTarget, m_distance, GL_R32F, SmallSide(width), SmallSide(height));
}

/// Where the ground is and what it's like, for either program.
void Landscape::SetGround(const Program& program, const Graph& graph) const
{
    program.Use();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_random);
    glActiveTexture(GL_TEXTURE0);
    program.Set("uRandom", 1);
    program.Set("uShape", static_cast<float>(m_width) / static_cast<float>(m_height));
    program.Set("uFlown", m_flown);
    program.Set("uHeight", graph.settings[kHeight].now);
    program.Set("uScale", graph.settings[kNoiseScale].now);
    program.Set("uOctaves", graph.settings[kOctaves].now);
    program.Set("uEyeHeight", graph.settings[kCameraHeight].now);
}

void Landscape::Draw(const Graph& graph, float seconds, int width, int height)
{
    m_flown += seconds * graph.settings[kSpeed].now;
    Resize(std::max(width, 1), std::max(height, 1));

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_empty);
    glActiveTexture(GL_TEXTURE0);

    glBindFramebuffer(GL_FRAMEBUFFER, m_distanceTarget);
    glViewport(0, 0, SmallSide(m_width), SmallSide(m_height));
    SetGround(m_measure, graph);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, m_target);
    glViewport(0, 0, m_width, m_height);
    glBindTexture(GL_TEXTURE_2D, m_distance);
    SetGround(m_draw, graph);
    m_draw.Set("uDistance", 0);
    m_draw.Set("uHaze", graph.settings[kHaze].now);
    m_draw.Set("uContrast", graph.settings[kContrast].now);
    m_draw.Set("uToSun", DirectionToSun(graph));
    m_draw.Set("uInk", kInk);
    m_draw.Set("uPaper", kPaper);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, m_paledTarget);
    glBindTexture(GL_TEXTURE_2D, m_picture);
    glGenerateMipmap(GL_TEXTURE_2D);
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
