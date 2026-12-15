// The canvas's Number and Audio node previews (SignalPreviews.hpp): which nodes have one, what
// they record, and when each picture is retaken.

#include "app/SignalPreviews.hpp"

#include "thumbnails/PreviewTriggers.hpp"

#include <limits>

namespace gv::app {

namespace {

/// Costs the schedule nothing: a picture is a copy of a few samples, drawn by ImGui.
constexpr double kNoBudget = std::numeric_limits<double>::max();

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
    static const std::vector<float> none;
    const auto found = m_pictures.find(KeyOf(node, output));
    return found != m_pictures.end() ? found->second : none;
}

void SignalPreviews::Plan(const PreviewFrame& frame)
{
    m_sceneId = frame.sceneId;
    m_on = frame.on;
    if (frame.graph == nullptr)
        return;

    // With previews off nothing is wanted, so nothing is kept or recorded.
    const auto wants = WantedPreviews(frame);
    m_schedule.SetWanted(wants, frame.now);
    RecordValues(frame, wants);
    TakePictures(frame);
}

auto SignalPreviews::WantedPreviews(const PreviewFrame& frame) const
    -> std::vector<thumbnails::PreviewWant>
{
    std::vector<thumbnails::PreviewWant> wants;
    for (const auto& node : frame.graph->nodes)
    {
        const bool wanted = Shows(node) && node.expanded;
        if (!wanted)
            continue;

        const auto mode = thumbnails::PreviewModeFor(node.id == frame.hovered);
        for (const auto& source : thumbnails::SignalSourcesOf(node))
            wants.push_back({KeyOf(node.id, source.output), mode});
    }
    return wants;
}

void SignalPreviews::RecordValues(const PreviewFrame& frame,
                                  const std::vector<thumbnails::PreviewWant>& wants)
{
    std::vector<std::string> keys;
    for (const auto& want : wants)
        keys.push_back(want.key);

    m_history.Keep(keys);
    std::erase_if(m_pictures,
                  [&](const auto& picture) { return !m_schedule.Wants(picture.first); });

    for (const auto& node : frame.graph->nodes)
        RecordNodeValues(frame, node);
}

void SignalPreviews::RecordNodeValues(const PreviewFrame& frame, const model::Node& node)
{
    const bool isMeter = thumbnails::SignalShapeOf(node) == thumbnails::SignalShape::Meter;
    const model::SignalValues& values = isMeter ? frame.levels : frame.signals;

    for (const auto& source : thumbnails::SignalSourcesOf(node))
    {
        const std::string key = KeyOf(node.id, source.output);
        if (!m_schedule.Wants(key))
            continue;

        const bool moved = m_history.Record(key, ValueOf(values, source.key), frame.now);
        if (moved)
            m_schedule.MarkMoved(key, frame.now);
    }
}

void SignalPreviews::TakePictures(const PreviewFrame& frame)
{
    for (const auto& key : m_schedule.TakeTurns(frame.now, kNoBudget))
        m_pictures[key] = m_history.Samples(key);
}

} // namespace gv::app
