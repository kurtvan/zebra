// The canvas's Number and Audio node previews (SignalPreviews.hpp): which nodes have one, what
// they record, and and that every frame redraws them.

#include "app/SignalPreviews.hpp"

#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>

namespace gv::app {

namespace {

/// `node`'s value in `values` (a Number's signal, or an audio node's level), or 0.
auto ValueOf(const model::SignalValues& values, const std::string& node) -> float
{
    const auto found = values.find(node);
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

auto SignalPreviews::PictureOf(const std::string& node) const -> const std::vector<float>&
{
    return m_history.Samples(KeyOf(node));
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
        if (shown)
            keys.push_back(KeyOf(node.id));
    }
    return keys;
}

void SignalPreviews::RecordValues(const PreviewFrame& frame, const std::vector<std::string>& keys)
{
    m_history.Keep(keys);

    for (const auto& node : frame.graph->nodes)
    {
        const std::string key = KeyOf(node.id);
        const bool shown = std::ranges::find(keys, key) != keys.end();
        if (!shown)
            continue;

        const bool isMeter = thumbnails::SignalShapeOf(node) == thumbnails::SignalShape::Meter;
        const float value = ValueOf(isMeter ? frame.levels : frame.signals, node.id);
        m_history.Record(key, value, frame.now);
    }
}

} // namespace gv::app
