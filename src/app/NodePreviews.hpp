#pragma once

// The canvas's node previews (field nodes for now): each frame, which previews the shown scene has,
// which are stale or live, and which take their turn on the preview renderer. When is
// PreviewSchedule's (pure); this adds what each kind of node shows. The canvas draws the pictures
// in the nodes (GraphEditorNodes.cpp).

#include "common/metrics/Metrics.hpp"
#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"
#include "thumbnails/FieldPreview.hpp"
#include "thumbnails/PreviewRenderer.hpp"
#include "thumbnails/PreviewSchedule.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gv::app {

/// What the previews need from one canvas frame.
struct PreviewFrame {
    thumbnails::PreviewRenderer* renderer{nullptr};
    const model::Graph* graph{nullptr};
    std::string sceneId;
    model::SignalValues signals;
    model::SignalValues levels; //!< Audio In and Band nodes' levels (SignalInputs::levels).
    std::string hovered; //!< The node under the pointer, or "".
    bool on{true};       //!< The canvas toolbar's Previews switch.
    double now{0.0};     //!< Seconds, on a steady clock.
    /// The only nodes to preview, by id: the 3D graph's that can be seen. Null: all of them.
    const std::set<std::string>* inSight{nullptr};

    [[nodiscard]] auto CanSee(const std::string& node) const -> bool
    {
        return inSight == nullptr || inSight->contains(node);
    }
};

/// What's written in place of a field's picture that isn't there.
inline auto DescribeNoPicture(const thumbnails::PreviewPicture& picture) -> const char*
{
    return picture.error.empty() ? "..." : "can't draw";
}

/// The node previews of the scene on the canvas.
class NodePreviews
{
public:
    /// The GPU time stills may take per editor frame, in turns, in ms.
    static constexpr double kBudgetMs = 2.0;

    /// Before the nodes are drawn: works out this frame's previews and sends the renderer the ones
    /// whose turn it is.
    void Plan(const PreviewFrame& frame);

    /// Whether `node` shows its preview this frame.
    [[nodiscard]] auto Shows(const model::Node& node) const -> bool;
    /// `node`'s picture, or why it can't be drawn.
    [[nodiscard]] auto PictureOf(const std::string& node) const -> thumbnails::PreviewPicture;
    /// 2 or 3 for a field node whose field compiles, else 0.
    [[nodiscard]] auto DimsOf(const std::string& node) const -> int;
    /// What `node`'s preview takes to draw, in GPU ms (PreviewSchedule::CostOf); nullopt before
    /// it's drawn.
    [[nodiscard]] auto CostOf(const std::string& node) const -> std::optional<double>;

private:
    /// A field node's compiled field, kept until something upstream of it is edited.
    struct FieldPreview {
        model::Graph shape; //!< thumbnails::UpstreamShape when it was compiled.
        field::FieldProgram program;
        std::string function;
        std::vector<float> settled;  //!< Its settings' values without the Number wires'.
        std::vector<float> uniforms; //!< Last frame's, with the Number wires'.
    };

    auto WantedPreviews(const PreviewFrame& frame) const -> std::vector<thumbnails::PreviewWant>;
    /// With previews off: frees everything, so they cost nothing.
    void ForgetAll();
    /// Also those out of sight: coming back to one shows its last picture while it's redrawn.
    void KeepPictures(const model::Graph& graph);
    /// Whether `node` has a preview, seen or not. Collapsed, or with previews off, it has none.
    [[nodiscard]] auto IsOpenWithPreview(const model::Node& node) const -> bool;
    /// Drops the compiled fields of nodes the graph no longer has (or of another scene).
    void ForgetGoneNodes(const model::Graph& graph);
    /// Takes the renderer's costs since last frame, for the schedule, the badges and the
    /// "node previews" GPU gauge (their total this frame).
    void RecordCosts();
    void CompileEditedFields(const PreviewFrame& frame);
    /// Compiles `node`'s field if it's new or its code would change (not for a value: those are
    /// uniforms), and marks its preview edited if a setting upstream changed.
    void CompileWhenEdited(const PreviewFrame& frame,
                           const model::Node& node,
                           const thumbnails::NodesById& nodes);
    /// Marks previews moved whose field's settings a Number wire changed this frame.
    void FollowNumberWires(const PreviewFrame& frame);
    void SendTurns(const PreviewFrame& frame);
    [[nodiscard]] auto KeyOf(const std::string& node) const -> std::string;

    thumbnails::PreviewRenderer* m_renderer{nullptr};
    thumbnails::PreviewSchedule m_schedule;
    std::map<std::string, FieldPreview> m_fields; //!< By preview key.
    std::map<std::string, double> m_costs; //!< By preview key: its estimated GPU ms a drawing.
    metrics::Gauge m_gpuGauge{"node previews", metrics::GaugeKind::GpuMs};
    /// The graph last frame: while it's the same, nothing upstream was edited.
    model::Graph m_lastGraph;
    std::string m_sceneId;
    bool m_on{true};
};

} // namespace gv::app
