// The field maths operations' GLSL helpers, for the prelude (FieldMaths.hpp). Their CPU twins, line
// for line the same, are in FieldMaths.cpp. GLSL ES 3.00 only, so they run in WebGL 2.

#include "field/FieldMaths.hpp"

namespace gv::field {

namespace {

/// Multiply, Mix, Remap, Clamp and Smoothstep. Add and Subtract are vec4's own.
constexpr const char* kArithmetic = R"(vec4 gvFieldMul(vec4 a, vec4 b)
{
    return vec4(a.x * b.x, a.x * b.yzw + b.x * a.yzw);
}
vec4 gvFieldMix(vec4 a, vec4 b, vec4 t)
{
    return a + (b - a) * t.x + (b.x - a.x) * vec4(0.0, t.yzw);
}
vec4 gvFieldRemap(vec4 x, float low, float high, float toLow, float toHigh)
{
    float k = high == low ? 0.0 : (toHigh - toLow) / (high - low);
    return vec4(toLow + (x.x - low) * k, x.yzw * k);
}
vec4 gvFieldClamp(vec4 x, float low, float high)
{
    return vec4(min(max(x.x, low), high), x.x > low && x.x < high ? x.yzw : vec3(0.0));
}
vec4 gvFieldSmoothstep(vec4 x, float low, float high)
{
    if (high == low)
        return vec4(x.x < low ? 0.0 : 1.0, vec3(0.0));
    float t = clamp((x.x - low) / (high - low), 0.0, 1.0);
    return vec4(t * t * (3.0 - 2.0 * t), x.yzw * (6.0 * t * (1.0 - t) / (high - low)));
}
)";

/// Abs, Sign, Floor, Fract, Mod, Step, Min, Max and the smooth minimum and maximum.
constexpr const char* kShaping = R"(vec4 gvFieldAbs(vec4 a)
{
    return vec4(abs(a.x), sign(a.x) * a.yzw);
}
vec4 gvFieldSign(vec4 a)
{
    return vec4(sign(a.x), vec3(0.0));
}
vec4 gvFieldFloor(vec4 a)
{
    return vec4(floor(a.x), vec3(0.0));
}
vec4 gvFieldFract(vec4 a)
{
    return vec4(a.x - floor(a.x), a.yzw);
}
vec4 gvFieldMod(vec4 a, vec4 b)
{
    if (b.x == 0.0)
        return a;
    return a - floor(a.x / b.x) * b;
}
vec4 gvFieldStep(vec4 a, float edge)
{
    return vec4(a.x < edge ? 0.0 : 1.0, vec3(0.0));
}
vec4 gvFieldMin(vec4 a, vec4 b)
{
    return b.x < a.x ? b : a;
}
vec4 gvFieldMax(vec4 a, vec4 b)
{
    return b.x > a.x ? b : a;
}
vec4 gvFieldSmoothMin(vec4 a, vec4 b, float smoothness)
{
    if (smoothness <= 0.0)
        return gvFieldMin(a, b);
    float h = clamp(0.5 + 0.5 * (b.x - a.x) / smoothness, 0.0, 1.0);
    vec4 blend = a * h + b * (1.0 - h);
    return vec4(blend.x - smoothness * h * (1.0 - h), blend.yzw);
}
vec4 gvFieldSmoothMax(vec4 a, vec4 b, float smoothness)
{
    return -gvFieldSmoothMin(-a, -b, smoothness);
}
)";

/// Pow, Exp, Log, Sqrt, Sin, Cos, Atan2 and Length.
constexpr const char* kFunctions = R"(vec4 gvFieldPow(vec4 a, vec4 b)
{
    float base = abs(a.x);
    if (base == 0.0)
        return vec4(b.x > 0.0 ? 0.0 : 1.0, vec3(0.0));
    float value = pow(base, b.x);
    return vec4(value, value * (b.x * sign(a.x) / base * a.yzw + log(base) * b.yzw));
}
vec4 gvFieldExp(vec4 a)
{
    float value = exp(a.x);
    return vec4(value, value * a.yzw);
}
vec4 gvFieldLog(vec4 a)
{
    if (a.x <= 1e-6)
        return vec4(log(1e-6), vec3(0.0));
    return vec4(log(a.x), a.yzw / a.x);
}
vec4 gvFieldSqrt(vec4 a)
{
    if (a.x <= 0.0)
        return vec4(0.0);
    float root = sqrt(a.x);
    return vec4(root, a.yzw * (0.5 / root));
}
vec4 gvFieldSin(vec4 a)
{
    return vec4(sin(a.x), cos(a.x) * a.yzw);
}
vec4 gvFieldCos(vec4 a)
{
    return vec4(cos(a.x), -sin(a.x) * a.yzw);
}
vec4 gvFieldAtan2(vec4 y, vec4 x)
{
    float lengthSquared = y.x * y.x + x.x * x.x;
    if (lengthSquared == 0.0)
        return vec4(0.0);
    return vec4(atan(y.x, x.x), (x.x * y.yzw - y.x * x.yzw) / lengthSquared);
}
vec4 gvFieldLength(vec4 a, vec4 b, vec4 c)
{
    float len = length(vec3(a.x, b.x, c.x));
    if (len == 0.0)
        return vec4(0.0);
    return vec4(len, (a.x * a.yzw + b.x * b.yzw + c.x * c.yzw) / len);
}
)";

} // namespace

auto MathsGlsl() -> const char*
{
    static const std::string glsl = std::string(kArithmetic) + kShaping + kFunctions;
    return glsl.c_str();
}

} // namespace gv::field
