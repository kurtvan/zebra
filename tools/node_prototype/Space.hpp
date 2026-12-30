#pragma once

// The little 3D maths the prototype needs: points, 4x4 matrices (column by column, as OpenGL reads
// them) and rays. Pure.

#include <array>
#include <cmath>

namespace gv::prototype {

struct Vec3 {
    float x{0.0f}, y{0.0f}, z{0.0f};

    auto operator==(const Vec3&) const -> bool = default;
};

inline auto operator+(Vec3 a, Vec3 b) -> Vec3
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline auto operator-(Vec3 a, Vec3 b) -> Vec3
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline auto operator*(Vec3 a, float s) -> Vec3
{
    return {a.x * s, a.y * s, a.z * s};
}

inline auto Dot(Vec3 a, Vec3 b) -> float
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline auto Length(Vec3 v) -> float
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

inline auto Mix(float a, float b, float t) -> float
{
    return a + (b - a) * t;
}

inline constexpr float kQuarterTurn = 1.57079633f; //!< In radians.

/// 0 up to `low`, 1 from `high`, and an S-curve between.
inline auto SmoothStep(float low, float high, float x) -> float
{
    const float t = std::fmin(std::fmax((x - low) / (high - low), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// `at[column * 4 + row]`.
struct Mat4 {
    std::array<float, 16> at{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

inline auto operator*(const Mat4& a, const Mat4& b) -> Mat4
{
    Mat4 product;
    for (int column = 0; column < 4; ++column)
        for (int row = 0; row < 4; ++row)
        {
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i)
                sum += a.at[i * 4 + row] * b.at[column * 4 + i];
            product.at[column * 4 + row] = sum;
        }
    return product;
}

inline auto Moved(Vec3 by) -> Mat4
{
    Mat4 m;
    m.at[12] = by.x;
    m.at[13] = by.y;
    m.at[14] = by.z;
    return m;
}

inline auto Scaled(float by) -> Mat4
{
    Mat4 m;
    m.at[0] = m.at[5] = m.at[10] = by;
    return m;
}

/// Turned about the upright axis (radians): above 0 brings the left side into view.
inline auto Turned(float angle) -> Mat4
{
    Mat4 m;
    m.at[0] = m.at[10] = std::cos(angle);
    m.at[2] = -std::sin(angle);
    m.at[8] = std::sin(angle);
    return m;
}

/// Tipped about the sideways axis (radians): above 0 brings the top into view.
inline auto Tipped(float angle) -> Mat4
{
    Mat4 m;
    m.at[5] = m.at[10] = std::cos(angle);
    m.at[6] = std::sin(angle);
    m.at[9] = -std::sin(angle);
    return m;
}

inline auto PointAt(const Mat4& m, Vec3 p) -> Vec3
{
    return {m.at[0] * p.x + m.at[4] * p.y + m.at[8] * p.z + m.at[12],
            m.at[1] * p.x + m.at[5] * p.y + m.at[9] * p.z + m.at[13],
            m.at[2] * p.x + m.at[6] * p.y + m.at[10] * p.z + m.at[14]};
}

/// A direction: turned and scaled, not moved.
inline auto Along(const Mat4& m, Vec3 v) -> Vec3
{
    return PointAt(m, v) - PointAt(m, {});
}

/// How much bigger `m` makes things. It scales every direction alike.
inline auto ScaleOf(const Mat4& m) -> float
{
    return Length(Along(m, {1.0f, 0.0f, 0.0f}));
}

/// `m` undone, for one that only moves, turns and scales every direction alike.
inline auto Undone(const Mat4& m) -> Mat4
{
    const float scale = ScaleOf(m);
    const float shrink = 1.0f / (scale * scale);

    Mat4 undone;
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 3; ++row)
            undone.at[column * 4 + row] = m.at[row * 4 + column] * shrink;

    const Vec3 origin = Along(undone, {m.at[12], m.at[13], m.at[14]});
    undone.at[12] = -origin.x;
    undone.at[13] = -origin.y;
    undone.at[14] = -origin.z;
    return undone;
}

struct Ray {
    Vec3 from{}, along{};
};

inline auto RayIn(const Mat4& m, const Ray& ray) -> Ray
{
    return {PointAt(m, ray.from), Along(m, ray.along)};
}

/// Where `ray` meets the plane facing the viewer at height `z`.
inline auto OnPlane(const Ray& ray, float z) -> Vec3
{
    return ray.from + ray.along * ((z - ray.from.z) / ray.along.z);
}

} // namespace gv::prototype
