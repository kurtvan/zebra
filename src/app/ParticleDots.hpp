#pragma once

// The dots that the canvas's previews of Particles nodes show, and of nodes after them: the live
// show's own, copied out of its frames (engine::ParticleCopies). This plans whose and when, by
// PreviewSchedule's rule: once a second for a still, live under the pointer. NodePreviews has one.

#include "app/PreviewFrame.hpp"
#include "scene3d/CopiedDots.hpp"
#include "thumbnails/PreviewSchedule.hpp"

#include <map>
#include <string>
#include <vector>

namespace gv::app {

class ParticleDots
{
public:
    /// How often a still's dots are copied again while its scene is live.
    static constexpr double kRefreshSeconds = 1.0;
    /// Copies asked for per editor frame, at most: the live lane makes them, so this is what keeps
    /// them from slowing the show.
    static constexpr int kMostCopiesPerFrame = 2;

    /// The Particles nodes whose dots previews in sight show; true: also the one under the pointer.
    using Needed = std::map<std::string, bool>;

    /// Asks for the dots whose turn it is, and returns the last ones the live show had. A node
    /// without any has none here.
    auto Take(const PreviewFrame& frame, const Needed& needed) -> scene3d::DotsByNode;
    /// Take's rule: the nodes whose dots to copy now.
    auto TakeTurns(const PreviewFrame& frame, const Needed& needed) -> std::vector<std::string>;

private:
    thumbnails::PreviewSchedule m_schedule; //!< By node.
    std::string m_sceneId;
};

} // namespace gv::app
