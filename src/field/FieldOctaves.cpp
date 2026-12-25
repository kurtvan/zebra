// Octaves, and sampling a field at a moved position, in GLSL and on the CPU, line for line the same
// (FieldOctaves.hpp).

#include "field/FieldOctaves.hpp"

#include <algorithm>
#include <cmath>

namespace gv::field {

namespace {

constexpr int kMostOctaves = 32; // first (at most 16) + count (at most 16)

/// The band, rounded and kept in range as the GLSL does.
auto Band(const OctaveSettings& settings) -> OctaveSettings
{
    OctaveSettings band = settings;
    band.first = std::clamp(std::floor(settings.first + 0.5), 0.0, 16.0);
    band.count = std::clamp(settings.count, 0.0, 16.0);
    return band;
}

/// `a * b * k`.
auto Times(const Matrix& a, const Matrix& b, double k) -> Matrix
{
    Matrix m{};
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
        {
            for (size_t i = 0; i < 3; ++i)
                m[column][row] += a[i][row] * b[column][i] * k;
        }
    }
    return m;
}

/// Each octave in the band: its index, its weight (the last fades in), its amplitude and its move.
void ForEachOctave(const OctaveSettings& settings, int dims, const std::function<void(double weight, double amplitude, const Matrix& move)>& visit)
{
    const OctaveSettings band = Band(settings);
    Matrix move{{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
    double amplitude = 1.0;
    for (int octave = 0; octave < kMostOctaves; ++octave)
    {
        const double o = octave;
        if (o >= band.first + band.count)
            break;
        if (o >= band.first)
            visit(std::clamp(band.first + band.count - o, 0.0, 1.0), amplitude, move);
        move = Times(OctaveTurn(dims), move, band.scaleStep);
        amplitude *= band.gain;
    }
}

} // namespace

auto Apply(const Matrix& move, std::array<double, 3> p) -> std::array<double, 3>
{
    std::array<double, 3> q{};
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            q[row] += move[column][row] * p[column];
    }
    return q;
}

auto PullBack(const Dual& atMoved, const Matrix& move) -> Dual
{
    Dual d{atMoved.value, {}};
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            d.gradient[column] += move[column][row] * atMoved.gradient[row];
    }
    return d;
}

auto OctaveTurn(int dims) -> Matrix
{
    if (dims == 3)
        return {{{0.00, 0.80, 0.60}, {-0.80, 0.36, -0.48}, {-0.60, -0.48, 0.64}}};
    return {{{0.80, 0.60, 0.0}, {-0.60, 0.80, 0.0}, {0.0, 0.0, 1.0}}};
}

auto LayerOctaves(const OctaveSettings& settings, int dims, std::array<double, 3> p, const std::function<Dual(std::array<double, 3>)>& field) -> Dual
{
    Dual sum;
    ForEachOctave(settings, dims, [&](double weight, double amplitude, const Matrix& move) {
        const Dual copy = PullBack(field(Apply(move, p)), move);
        sum.value += weight * amplitude * copy.value;
        for (size_t a = 0; a < 3; ++a)
            sum.gradient[a] += weight * amplitude * copy.gradient[a];
    });
    return sum;
}

auto OctavesLipschitz(const OctaveSettings& settings, double inputLipschitz) -> double
{
    if (inputLipschitz == 0.0)
        return 0.0;
    double sum = 0.0;
    double scale = 1.0;
    const OctaveSettings band = Band(settings);
    for (int octave = 0; octave < kMostOctaves && octave < band.first + band.count; ++octave)
    {
        if (octave >= band.first)
            sum += std::clamp(band.first + band.count - octave, 0.0, 1.0) * std::pow(std::abs(band.gain), octave) * scale;
        scale *= std::abs(band.scaleStep);
    }
    return sum == 0.0 ? 0.0 : sum * inputLipschitz; // no copies: constant, even of an unbounded field
}

auto MovedPositionGlsl() -> const char*
{
    // A row vector times a matrix is the matrix's transpose times it: the chain rule for f(move * p).
    return R"(vec4 gvFieldPullBack(vec4 atMoved, mat3 move)
{
    return vec4(atMoved.x, atMoved.yzw * move);
}
const mat3 gvFieldTurn2 = mat3(0.80, 0.60, 0.0, -0.60, 0.80, 0.0, 0.0, 0.0, 1.0);
const mat3 gvFieldTurn3 = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
)";
}

auto OctavesGlsl(const std::string& name, const std::string& field, int dims) -> std::string
{
    return "vec4 " + name +
           "(vec3 p, float count, float scaleStep, float gain, float first)\n{\n"
           "    first = clamp(floor(first + 0.5), 0.0, 16.0);\n"
           "    count = clamp(count, 0.0, 16.0);\n"
           "    mat3 move = mat3(1.0);\n"
           "    float amplitude = 1.0;\n"
           "    vec4 sum = vec4(0.0);\n"
           "    float blur = gvFieldBlur;\n"
           "    for (int octave = 0; octave < 32; ++octave)\n    {\n"
           "        float o = float(octave);\n"
           "        if (o >= first + count)\n            break;\n"
           "        if (o >= first)\n"
           "            sum += clamp(first + count - o, 0.0, 1.0) * amplitude * gvFieldPullBack(" +
           field +
           "(move * p), move);\n"
           "        move = gvFieldTurn" +
           (dims == 3 ? "3" : "2") +
           " * move * scaleStep;\n"
           "        amplitude *= gain;\n"
           "        gvFieldBlur *= scaleStep;\n    }\n"
           "    gvFieldBlur = blur;\n"
           "    return sum;\n}\n";
}

} // namespace gv::field
