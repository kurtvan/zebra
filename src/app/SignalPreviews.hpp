#pragma once

// The canvas's previews of Number and Audio nodes: a small graph of the last few seconds, or a level
// meter. They share the node previews' rule (PreviewSchedule): a still by default, redrawn when the
// value moves (a few times a second), live at 15 fps under the pointer. Drawn with ImGui on the CPU,
// so no GPU time. GraphEditorPreviews.cpp draws them; NodePreviews plans the field nodes'.

#include "app/NodePreviews.hpp"
#include "thumbnails/PreviewSchedule.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <map>
#include <string>
#include <vector>

namespace gv::app {

/// The Number and Audio node previews of the scene on the canvas.
class SignalPreviews
{
public:
    /// Before the nodes are drawn: records each shown node's value, and redraws (takes a new
    /// picture of) the ones whose turn it is.
    void Plan(const PreviewFrame& frame);

    /// Whether `node` shows a signal preview this frame.
    [[nodiscard]] auto Shows(const model::Node& node) const -> bool;
    /// The samples `node`'s graph of `output` shows now, oldest first ("": its only one).
    [[nodiscard]] auto PictureOf(const std::string& node, const std::string& output = "") const
        -> const std::vector<float>&;

private:
    auto WantedPreviews(const PreviewFrame& frame) const -> std::vector<thumbnails::PreviewWant>;
    void RecordValues(const PreviewFrame& frame, const std::vector<thumbnails::PreviewWant>& wants);
    /// Records the value of each of `node`'s graphs that is wanted.
    void RecordNodeValues(const PreviewFrame& frame, const model::Node& node);
    void TakePictures(const PreviewFrame& frame);
    /// The key of a node's graph, or of one of its outputs' ("": its only one).
    [[nodiscard]] auto KeyOf(const std::string& node, const std::string& output = "") const
        -> std::string;

    thumbnails::PreviewSchedule m_schedule;
    thumbnails::SignalHistory m_history;
    std::map<std::string, std::vector<float>> m_pictures; //!< By preview key: as last drawn.
    std::string m_sceneId;
    bool m_on{true};
};

} // namespace gv::app
