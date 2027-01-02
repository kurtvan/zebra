// The history behind Number and Audio node previews (SignalHistory.hpp).

#include "thumbnails/SignalHistory.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace gv::thumbnails {

auto SignalShapeOf(const model::Node& node) -> std::optional<SignalShape>
{
    const bool isAudioNode =
        node.type == model::NodeType::AudioIn || node.type == model::NodeType::Band;
    if (isAudioNode)
        return SignalShape::Meter;

    const model::NodeDef& def = model::Def(node.type);
    const bool hasSignal = def.signal != nullptr || def.outputSignal != nullptr;
    const bool givesNumber = model::OutputKind(node) == model::PortKind::Number;
    if (hasSignal && givesNumber)
        return SignalShape::Graph;

    return std::nullopt;
}

auto SignalSourcesOf(const model::Node& node) -> std::vector<SignalSource>
{
    const auto outputs = model::Outputs(node);
    const bool hasOne = outputs.size() <= 1;

    if (hasOne)
        return {{"", node.id}};

    std::vector<SignalSource> sources;
    for (int output = 0; output < static_cast<int>(outputs.size()); ++output)
    {
        const model::OutputDef& each = outputs[static_cast<size_t>(output)];
        if (each.kind != model::PortKind::Number)
            continue;

        sources.push_back({each.name, model::SignalKey(node.id, output)});
    }
    return sources;
}

auto PlotRangeOf(const std::vector<float>& samples) -> PlotRange
{
    PlotRange range;
    for (const float sample : samples)
    {
        if (!std::isfinite(sample))
            continue;

        range.low = std::min(range.low, sample);
        range.high = std::max(range.high, sample);
    }
    return range;
}

auto MeterFill(float level) -> float
{
    return std::clamp(std::sqrt(std::max(level, 0.f)), 0.f, 1.f);
}

auto PlotHeights(const std::vector<float>& samples, SignalShape shape) -> std::vector<float>
{
    const PlotRange range = PlotRangeOf(samples);
    const float span = std::max(range.high - range.low, 1e-6f);

    std::vector<float> heights;
    heights.reserve(samples.size());
    for (const float sample : samples)
    {
        const float value = std::isfinite(sample) ? sample : 0.f;
        const bool isLevel = shape == SignalShape::Meter;
        const float height = isLevel ? MeterFill(value) : (value - range.low) / span;
        heights.push_back(std::clamp(height, 0.f, 1.f));
    }
    return heights;
}

auto SignalHistory::Record(const std::string& key, float value, double now) -> bool
{
    const auto found = m_series.find(key);
    if (found == m_series.end())
    {
        m_series[key] = {.samples = {value}, .sampledAt = now, .latest = value};
        return true;
    }

    Series& series = found->second;
    const bool moved = std::abs(value - series.latest) > kMoveEpsilon;
    series.latest = value;

    // A quarter of an interval's slack, so a frame a little early (frame times jitter) isn't
    // pushed to the next one, which would stutter the line.
    const double sinceSample = now - series.sampledAt;
    const bool dueSample = sinceSample >= kSampleInterval * 0.75;
    if (!dueSample)
        return moved;

    // Keep to the grid while frames keep up; after a stall, start again from now.
    const bool stalled = sinceSample > 2.0 * kSampleInterval;
    series.sampledAt = stalled ? now : series.sampledAt + kSampleInterval;
    series.samples.push_back(value);
    if (series.samples.size() > kSampleCount)
        series.samples.erase(series.samples.begin());

    return moved;
}

auto SignalHistory::Samples(const std::string& key) const -> const std::vector<float>&
{
    static const std::vector<float> none;
    const auto found = m_series.find(key);
    return found != m_series.end() ? found->second.samples : none;
}

void SignalHistory::Keep(const std::vector<std::string>& keys)
{
    const std::set<std::string> kept(keys.begin(), keys.end());
    std::erase_if(m_series, [&](const auto& series) { return !kept.contains(series.first); });
}

} // namespace gv::thumbnails
