#pragma once

// The canvas's previews of field and 3D object nodes: each frame, which previews the shown scene
// has, which are stale or live, and which take their turn on the preview renderer. When is
// PreviewSchedule's (pure); this adds what each kind of node shows. The canvas draws the pictures
// in the nodes (GraphEditorNodes.cpp).

#include "app/ObjectPreviews.hpp"
#include "app/ParticleDots.hpp"
#include "app/PreviewFrame.hpp"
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

/// What's written in place of a field's or an object's picture that isn't there.
inline auto DescribeNoPicture(const thumbnails::PreviewPicture& picture) -> const char*
{
    if (!picture.words.empty())
        return picture.words.c_str();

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

    /// The nodes whose pictures its previews show on Materials, for ChainPreviews to keep copying.
    /// After Plan.
    [[nodiscard]] auto NeededPictures() const -> const NeededNodes&
    {
        return m_neededPictures;
    }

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
    void CompileEditedFields(const PreviewFrame& frame, bool isEdited);
    /// Compiles `node`'s field if it's new or its code would change (not for a value: those are
    /// uniforms), and marks its preview edited if a setting upstream changed.
    void CompileWhenEdited(const PreviewFrame& frame,
                           const model::Node& node,
                           const thumbnails::NodesById& nodes);
    /// Marks previews moved whose field's settings a Number wire changed this frame.
    void FollowNumberWires(const PreviewFrame& frame);
    void SendTurns(const PreviewFrame& frame);
    /// What to draw for the preview `key`; nullopt when it can't be drawn.
    auto JobFor(const std::string& key, const PreviewFrame& frame)
        -> std::optional<thumbnails::PreviewJob>;
    [[nodiscard]] auto KeyOf(const std::string& node) const -> std::string;

    thumbnails::PreviewRenderer* m_renderer{nullptr};
    thumbnails::PreviewSchedule m_schedule;
    std::map<std::string, FieldPreview> m_fields; //!< By preview key.
    ObjectPreviews m_objects;
    ParticleDots m_dots;                   //!< For m_objects.
    NeededNodes m_neededPictures;
    std::map<std::string, double> m_costs; //!< By preview key: its estimated GPU ms a drawing.
    metrics::Gauge m_gpuGauge{"node previews", metrics::GaugeKind::GpuMs};
    /// The graph last frame: while it's the same, nothing upstream was edited.
    model::Graph m_lastGraph;
    std::string m_sceneId;
    bool m_on{true};
};

} // namespace gv::app
