#pragma once

// The canvas's previews of Number and Audio nodes: a small graph of the last few seconds, or a level
// meter. Unlike the picture previews they don't use the schedule (PreviewSchedule): a graph is a few
// samples drawn by ImGui on the CPU, so every shown one is recorded and redrawn every editor frame,
// hovered or not. GraphEditorPreviews.cpp draws them; NodePreviews plans the field nodes'.

#include "app/NodePreviews.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <string>
#include <vector>

namespace gv::app {

/// The Number and Audio node previews of the scene on the canvas.
class SignalPreviews
{
public:
    /// Before the nodes are drawn: records each shown node's value.
    void Plan(const PreviewFrame& frame);

    /// Whether `node` shows a signal preview this frame.
    [[nodiscard]] auto Shows(const model::Node& node) const -> bool;
    /// The samples `node`'s graph of `output` shows now, oldest first, up to this frame's ("": its
    /// only one).
    [[nodiscard]] auto PictureOf(const std::string& node, const std::string& output = "") const
        -> const std::vector<float>&;

private:
    /// The keys of the graphs and meters shown this frame.
    auto ShownKeys(const PreviewFrame& frame) const -> std::vector<std::string>;
    void RecordValues(const PreviewFrame& frame, const std::vector<std::string>& keys);
    /// Records the value of each of `node`'s graphs shown this frame.
    void RecordNodeValues(const PreviewFrame& frame,
                          const model::Node& node,
                          const std::vector<std::string>& keys);
    /// The key of a node's graph, or of one of its outputs' ("": its only one).
    [[nodiscard]] auto KeyOf(const std::string& node, const std::string& output = "") const
        -> std::string;

    thumbnails::SignalHistory m_history;
    std::string m_sceneId;
    bool m_on{true};
};

} // namespace gv::app
