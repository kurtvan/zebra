// The canvas's Number and Audio node previews (SignalPreviews.hpp): which nodes have one, what
// they record, and that every frame redraws them.

#include "app/SignalPreviews.hpp"

#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>

namespace gv::app {

namespace {

/// The value kept at `key` in `values` (a Number output's signal, or an audio node's level), or 0.
auto ValueOf(const model::SignalValues& values, const std::string& key) -> float
{
    const auto found = values.find(key);
    return found != values.end() ? found->second : 0.f;
}

} // namespace

auto SignalPreviews::KeyOf(const std::string& node, const std::string& output) const -> std::string
{
    // One graph per Number output: a node with several outputs adds its output's name here.
    const std::string source = output.empty() ? node : node + "/" + output;
    return thumbnails::PreviewKey(m_sceneId, source);
}

auto SignalPreviews::Shows(const model::Node& node) const -> bool
{
    return m_on && node.preview && thumbnails::SignalShapeOf(node).has_value();
}

auto SignalPreviews::PictureOf(const std::string& node, const std::string& output) const
    -> const std::vector<float>&
{
    return m_history.Samples(KeyOf(node, output));
}

void SignalPreviews::Plan(const PreviewFrame& frame)
{
    m_sceneId = frame.sceneId;
    m_on = frame.on;
    if (frame.graph == nullptr)
        return;

    // With previews off nothing is shown, so nothing is kept or recorded.
    RecordValues(frame, ShownKeys(frame));
}

auto SignalPreviews::ShownKeys(const PreviewFrame& frame) const -> std::vector<std::string>
{
    std::vector<std::string> keys;
    for (const auto& node : frame.graph->nodes)
    {
        const bool shown = Shows(node) && node.expanded;
        if (!shown)
            continue;

        for (const auto& source : thumbnails::SignalSourcesOf(node))
            keys.push_back(KeyOf(node.id, source.output));
    }
    return keys;
}

void SignalPreviews::RecordValues(const PreviewFrame& frame, const std::vector<std::string>& keys)
{
    m_history.Keep(keys);

    for (const auto& node : frame.graph->nodes)
        RecordNodeValues(frame, node, keys);
}

void SignalPreviews::RecordNodeValues(const PreviewFrame& frame,
                                      const model::Node& node,
                                      const std::vector<std::string>& keys)
{
    const bool isMeter = thumbnails::SignalShapeOf(node) == thumbnails::SignalShape::Meter;
    const model::SignalValues& values = isMeter ? frame.levels : frame.signals;

    for (const auto& source : thumbnails::SignalSourcesOf(node))
    {
        const std::string key = KeyOf(node.id, source.output);
        const bool shown = std::ranges::find(keys, key) != keys.end();
        if (shown)
            m_history.Record(key, ValueOf(values, source.key), frame.now);
    }
}

} // namespace gv::app
