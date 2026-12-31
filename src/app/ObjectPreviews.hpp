#pragma once

// The canvas's previews of 3D object nodes: what each shows (thumbnails/ObjectPreview.hpp), and
// what makes one stale. NodePreviews has one, and takes their turns along with the fields'.

#include "app/ParticleDots.hpp"
#include "app/PreviewFrame.hpp"
#include "thumbnails/ObjectPreview.hpp"
#include "thumbnails/PreviewSchedule.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

class ObjectPreviews
{
public:
    /// Marks in `schedule` the previews that something upstream has changed since last frame.
    /// `isEdited`: the graph isn't last frame's.
    void Follow(const PreviewFrame& frame, bool isEdited, thumbnails::PreviewSchedule& schedule);

    /// The Particles nodes whose dots the previews that `schedule` wants show. After Follow.
    [[nodiscard]] auto NeededDots(const PreviewFrame& frame,
                                  const thumbnails::PreviewSchedule& schedule) const -> NeededNodes;
    /// Shows `dots` from now on, and marks the previews with new ones in `schedule`.
    void ShowDots(scene3d::DotsByNode dots,
                  const PreviewFrame& frame,
                  thumbnails::PreviewSchedule& schedule);

    /// The nodes whose pictures are on the Materials of the previews that `schedule` wants, as far
    /// as they've been drawn.
    [[nodiscard]] auto NeededPictures(const PreviewFrame& frame,
                                      const thumbnails::PreviewSchedule& schedule) const
        -> NeededNodes;
    /// Shows `pictures` on Materials from now on, and marks the previews with new ones.
    void ShowPictures(scene3d::PictureTextures pictures,
                      const PreviewFrame& frame,
                      thumbnails::PreviewSchedule& schedule);

    /// What to draw for `node`, whose turn it is; nullopt when there's nothing to see (WordsFor).
    auto JobFor(const std::string& node, const PreviewFrame& frame)
        -> std::optional<thumbnails::ObjectPreviewJob>;
    /// What to write in place of `node`'s picture, if its last JobFor found nothing to see; else "".
    [[nodiscard]] auto WordsFor(const std::string& node) const -> std::string;

    void ForgetAll();

private:
    /// What a node's preview is made from, kept until something upstream of it is edited.
    struct Shown {
        int edition{0};     //!< m_edition when `part` was read.
        model::Graph part;  //!< thumbnails::PartForObjectPreview.
        model::Graph shape; //!< thumbnails::UpstreamShape when `compiled` was made.
        /// Lends its compiled fields to each later scene.
        std::optional<scene3d::Scene> compiled;
        std::string words; //!< WordsFor.
        std::vector<std::string> pictures; //!< The nodes whose pictures its Materials show.
    };

    void ReadGraph(const model::Graph& graph);
    /// `before` and `fromBefore`: m_flat and m_from before the edit.
    void MarkEdits(const model::Graph& before,
                   const std::map<std::string, std::string>& fromBefore,
                   const PreviewFrame& frame,
                   thumbnails::PreviewSchedule& schedule);
    void MarkMoved(const PreviewFrame& frame, thumbnails::PreviewSchedule& schedule);
    void FollowPointer(const PreviewFrame& frame, thumbnails::PreviewSchedule& schedule);
    /// m_dots of the Particles nodes that `node` shows.
    [[nodiscard]] auto DotsFor(const std::string& node) const -> scene3d::DotsByNode;
    /// `node`'s, read again if the graph was edited since.
    auto ReadShown(const std::string& node) -> Shown&;

    std::string m_sceneId;
    model::Graph m_flat;                       //!< The graph with its groups' nodes laid out.
    std::map<std::string, std::string> m_from; //!< Each object node: whose objects it shows. A
                                               //!< group's are those of a node in it.
    /// Each object node that shows particles: of which Particles nodes.
    std::map<std::string, std::vector<std::string>> m_particles;
    scene3d::DotsByNode m_dots;                //!< The last copies of theirs.
    scene3d::PictureTextures m_pictures;       //!< The last ones of those nodes.
    model::SignalValues m_signals;             //!< Last frame's.
    std::map<std::string, Shown> m_shown;      //!< By node.
    int m_edition{0};                          //!< Counts edits.
    std::string m_hovered;
    double m_hoveredSince{0.0};
};

} // namespace gv::app
