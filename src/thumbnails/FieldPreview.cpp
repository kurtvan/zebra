// A field node's preview job and its greyscale range (FieldPreview.hpp).

#include "thumbnails/FieldPreview.hpp"

#include <algorithm>
#include <limits>

namespace gv::thumbnails {

namespace {

constexpr int kSamplesAcross = 9;
constexpr int kSamplesDown = 5;
/// A range narrower than this is a field that's the same everywhere.
constexpr float kFlat = 1e-4f;

/// Where sample `index` of `count` sits along -1..1.
auto SamplePosition(int index, int count) -> double
{
    return static_cast<double>(index) / (count - 1) * 2.0 - 1.0;
}

} // namespace

auto FieldPreviewRange(const field::FieldProgram& program, std::span<const float> uniforms)
    -> std::pair<float, float>
{
    const double aspect = static_cast<double>(kPreviewWidth) / kPreviewHeight;
    float lowest = std::numeric_limits<float>::max();
    float highest = std::numeric_limits<float>::lowest();
    for (int across = 0; across < kSamplesAcross; ++across)
    {
        for (int down = 0; down < kSamplesDown; ++down)
        {
            const double x = SamplePosition(across, kSamplesAcross) * aspect;
            const double y = SamplePosition(down, kSamplesDown);
            const auto value =
                static_cast<float>(field::Evaluate(program, uniforms, {x, y, 0.0}).value);
            lowest = std::min(lowest, value);
            highest = std::max(highest, value);
        }
    }

    const bool flat = highest - lowest < kFlat;
    if (flat)
        return {std::min(lowest, 0.0f), std::max(highest, 1.0f)};

    return {lowest, highest};
}

auto MakeFieldPreviewJob(const std::string& key,
                         const field::FieldProgram& program,
                         const std::string& function,
                         std::vector<float> uniforms) -> FieldPreviewJob
{
    return {.key = key, .function = function, .program = program, .uniforms = std::move(uniforms)};
}

auto WithRange(FieldPreviewJob job) -> FieldPreviewJob
{
    const auto [black, white] = FieldPreviewRange(job.program, job.uniforms);
    job.black = black;
    job.white = white;
    return job;
}

} // namespace gv::thumbnails
