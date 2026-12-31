#pragma once

// The canvas's previews of picture nodes: each shows what it outputs at its point in the scene's
// chain. The live lane already draws every step, so this only plans whose picture to copy out of
// the live frame (engine::StepPictures), and when: PreviewSchedule's rule, plus a refresh once a
// second, since presets and videos move by themselves. GraphEditorPreviews.cpp draws them.

#include "app/NodePreviews.hpp"
#include "engine/NodePictures.hpp"
#include "engine/PictureSources.hpp"
#include "thumbnails/PreviewSchedule.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace gv::engine {
class Engine;
}

namespace gv::app {

/// The picture nodes' previews of the scene on the canvas.
class ChainPreviews
{
public:
    /// How often a still is copied again while its scene is live.
    static constexpr double kRefreshSeconds = 1.0;
    /// Copies asked for per editor frame, at most: they're drawn on the live lane, so this is what
    /// keeps them from slowing the show.
    static constexpr int kMostCopiesPerFrame = 2;

    /// Before the nodes are drawn: asks `engine` (may be null) for the pictures of scene `scene`
    /// whose turn it is. `needed`: nodes whose pictures other previews show, on a Material.
    void Plan(const PreviewFrame& frame,
              const engine::Engine* engine,
              int scene,
              const NeededNodes& needed);
    /// Plan's rule: the pictures to copy now, given where each node's comes from.
    auto TakeTurns(const PreviewFrame& frame,
                   engine::PictureSources sources,
                   const NeededNodes& needed = {}) -> std::vector<engine::PictureAsk>;

    /// Whether `node` shows a picture this frame.
    [[nodiscard]] auto Shows(const model::Node& node) const -> bool;
    /// Whether the live scene draws `node` now. If not, its picture is an old one.
    [[nodiscard]] auto IsDrawnNow(const std::string& node) const -> bool;
    /// `node`'s last picture of its own.
    [[nodiscard]] auto PictureOf(const std::string& node) const -> engine::NodePicture;
    /// During a preset fade, what `node` makes on the side going out, if it's on both. Its picture
    /// is then FadeMix of PictureOf over this.
    [[nodiscard]] auto FadingFromPictureOf(const std::string& node) const -> engine::NodePicture;
    [[nodiscard]] auto FadeMix() const -> float;

private:
    /// Marks the previews of what was edited since last frame, and everything downstream.
    void MarkEdits(const PreviewFrame& frame);
    /// `sources` with those of the canvas's groups: a group shows what its picture pin puts out.
    [[nodiscard]] auto WithGroups(engine::PictureSources sources) const -> engine::PictureSources;
    /// Marks the previews of what a switcher or a Number wire changed since last frame. A Number
    /// wire inside a group isn't seen: the group's picture is refreshed once a second.
    void MarkMovedOn(const PreviewFrame& frame, const engine::PictureSources& sources);
    /// Marks the previews a switcher mixing two pictures changes: its own, and those after it.
    void MarkMixing(const PreviewFrame& frame, const engine::PictureSources& sources);
    /// Remembers the pictures that nodes on the outgoing side of a new fade still have from an earlier
    /// one, not to show them again.
    void MarkOldFadePictures(const engine::PictureSources& sources);
    /// A preset stepped to another file loads while the old one still plays: its picture is asked
    /// for again until it's of the new one.
    void AskAgainForLoadingPresets(const PreviewFrame& frame);
    auto WantedPreviews(const PreviewFrame& frame) const -> std::vector<thumbnails::PreviewWant>;
    /// Adds those of `needed` that are drawn now to `wants`.
    void AddNeeded(const NeededNodes& needed, std::vector<thumbnails::PreviewWant>& wants) const;

    const engine::Engine* m_engine{nullptr};
    int m_scene{-1};
    std::string m_sceneId;
    engine::PictureSources m_sources; //!< This frame's: the nodes drawn now.
    thumbnails::PreviewSchedule m_schedule;
    model::Graph m_lastGraph; //!< Last frame's, to see what was edited since.
    model::SignalValues m_lastSignals;
    std::set<std::string> m_mixing; //!< The switchers that mixed two pictures last frame.
    std::map<std::string, unsigned int> m_oldFadePictures; //!< Textures, by engine::FadingFrom.
    std::map<std::string, std::string> m_groupNodes; //!< The node inside that each group shows.
    bool m_on{true};
};

} // namespace gv::app
