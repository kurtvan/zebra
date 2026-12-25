// Value and gradient noise for fields, in GLSL and on the CPU, line for line the same (FieldNoise.hpp).

#include "field/FieldNoise.hpp"

#include <algorithm>
#include <cmath>

namespace gv::field {

namespace {

constexpr double kSlopeMax = 1.875; // the quintic fade's steepest slope, at 0.5
constexpr double kHalfRoot2 = 0.70710678118654752;
constexpr std::int64_t kCellBias = 0x40000000; // keeps cell numbers positive before they're hashed

/// One of the 12 directions to a cube's edge midpoints (Perlin's improved noise), length 1.
auto CornerSlope(std::uint32_t h) -> std::array<double, 3>
{
    const double a = (h & 1u) != 0u ? -kHalfRoot2 : kHalfRoot2;
    const double b = (h & 2u) != 0u ? -kHalfRoot2 : kHalfRoot2;
    switch ((h >> 2) % 3u)
    {
        case 0: return {a, b, 0.0};
        case 1: return {a, 0.0, b};
        default: return {0.0, a, b};
    }
}

auto CellBits(double cell, int offset) -> std::uint32_t
{
    return static_cast<std::uint32_t>(static_cast<std::int64_t>(cell) + offset + kCellBias);
}

} // namespace

auto HashBits(std::uint32_t x) -> std::uint32_t
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

auto NoiseAt(int kind, int dims, double scale, double seed, std::array<double, 3> p) -> Dual
{
    const double k = 1.0 / std::max(scale, 0.001);
    const std::uint32_t seedBits = HashBits(static_cast<std::uint32_t>(std::max(seed, 0.0) + 0.5));
    std::array<double, 3> cell{}, f{}, u{}, du{};
    for (size_t a = 0; a < 3; ++a)
    {
        const double q = (dims == 3 || a < 2 ? p[a] : 0.0) * k;
        cell[a] = std::floor(q);
        f[a] = q - cell[a];
        u[a] = f[a] * f[a] * f[a] * (f[a] * (f[a] * 6.0 - 15.0) + 10.0);
        du[a] = 30.0 * f[a] * f[a] * (f[a] * (f[a] - 2.0) + 1.0);
    }
    Dual n;
    for (int corner = 0; corner < (dims == 3 ? 8 : 4); ++corner)
    {
        const std::array<int, 3> side{corner & 1, (corner >> 1) & 1, corner >> 2};
        const std::uint32_t h =
            HashBits(CellBits(cell[0], side[0]) ^ HashBits(CellBits(cell[1], side[1]) ^ HashBits(CellBits(cell[2], side[2]) ^ seedBits)));
        std::array<double, 3> w{}, dw{};
        for (size_t a = 0; a < 3; ++a)
        {
            w[a] = side[a] == 1 ? u[a] : 1.0 - u[a];
            dw[a] = side[a] == 1 ? du[a] : -du[a];
        }
        const double weight = w[0] * w[1] * w[2];
        const std::array<double, 3> dweight{dw[0] * w[1] * w[2], w[0] * dw[1] * w[2], w[0] * w[1] * dw[2]};
        Dual value;
        if (kind == 0)
            value.value = static_cast<double>(h >> 8) / 8388607.5 - 1.0;
        else
        {
            value.gradient = CornerSlope(h);
            for (size_t a = 0; a < 3; ++a)
                value.value += value.gradient[a] * (f[a] - side[a]);
        }
        n.value += weight * value.value;
        for (size_t a = 0; a < 3; ++a)
            n.gradient[a] += dweight[a] * value.value + weight * value.gradient[a];
    }
    for (size_t a = 0; a < 3; ++a)
        n.gradient[a] = dims == 3 || a < 2 ? n.gradient[a] * k : 0.0;
    return n;
}

auto NoiseLipschitz(int kind, int dims, double scale) -> double
{
    // Along one axis: the fade's slope times the most two corners differ (value: 2; gradient: 2 root 2, as a
    // corner's slope has two parts of root 1/2 and the point is within 1 of it on each axis), plus, for
    // gradient noise, the corners' own slopes blended (at most root 1/2).
    const double perAxis = kind == 0 ? kSlopeMax * 2.0 : kSlopeMax * 2.0 * std::sqrt(2.0) + kHalfRoot2;
    return perAxis * std::sqrt(static_cast<double>(dims)) / std::max(scale, 0.001);
}

auto NoiseGlsl() -> const char*
{
    return R"(// The size of the smallest detail worth drawing, where the field is being asked about. Whoever calls the field
// sets it; at 0 (as the CPU's twin always is) there's no limit.
float gvFieldBlur = 0.0;
uint gvFieldHash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
vec3 gvFieldCornerSlope(uint h)
{
    float a = (h & 1u) != 0u ? -0.70710678 : 0.70710678;
    float b = (h & 2u) != 0u ? -0.70710678 : 0.70710678;
    uint axis = (h >> 2) % 3u;
    return axis == 0u ? vec3(a, b, 0.0) : axis == 1u ? vec3(a, 0.0, b) : vec3(0.0, a, b);
}
vec4 gvFieldNoise(vec3 p, int kind, int dims, float scale, float seed)
{
    float k = 1.0 / max(scale, 0.001);
    float kept = 1.0 - smoothstep(0.5, 1.0, gvFieldBlur * k); // blobs under 2 across fade, under 1 are gone
    if (kept <= 0.0)
        return vec4(0.0);
    vec3 q = (dims == 3 ? p : vec3(p.xy, 0.0)) * k;
    vec3 cell = floor(q);
    vec3 f = q - cell;
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec3 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    ivec3 c = ivec3(cell) + 0x40000000;
    uint seedBits = gvFieldHash(uint(max(seed, 0.0) + 0.5));
    vec4 n = vec4(0.0);
    for (int corner = 0; corner < (dims == 3 ? 8 : 4); ++corner)
    {
        ivec3 side = ivec3(corner & 1, (corner >> 1) & 1, corner >> 2);
        uvec3 bits = uvec3(c + side);
        uint h = gvFieldHash(bits.x ^ gvFieldHash(bits.y ^ gvFieldHash(bits.z ^ seedBits)));
        vec3 w = mix(1.0 - u, u, vec3(side));
        vec3 dw = mix(-du, du, vec3(side));
        float weight = w.x * w.y * w.z;
        vec3 dweight = vec3(dw.x * w.y * w.z, w.x * dw.y * w.z, w.x * w.y * dw.z);
        vec4 value = vec4(float(h >> 8) / 8388607.5 - 1.0, vec3(0.0));
        if (kind == 1)
        {
            vec3 slope = gvFieldCornerSlope(h);
            value = vec4(dot(slope, f - vec3(side)), slope);
        }
        n += vec4(weight * value.x, dweight * value.x + weight * value.yzw);
    }
    return kept * vec4(n.x, (dims == 3 ? n.yzw : vec3(n.yz, 0.0)) * k);
}
)";
}

} // namespace gv::field
