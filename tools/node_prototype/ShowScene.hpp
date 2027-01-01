#pragma once

// A scene of a real show, read from its file and laid out as Zebra would, to look at in the
// prototype. Nothing plays: only its LFOs and what follows the time move.

#include "graphview/Graph.hpp"
#include "model/Performance.hpp"

#include <filesystem>
#include <optional>

namespace gv::prototype {

class ShowScene
{
public:
    /// Scene `place` of the show in `file`. Nullopt, with a message: it can't be read, or has no
    /// such scene.
    static auto Open(const std::filesystem::path& file, int place) -> std::optional<ShowScene>;

    /// Read and laid out afresh, as it is at this time.
    auto At(double seconds) const -> graphview::Graph;

private:
    explicit ShowScene(model::Performance show);

    model::Performance m_show; //!< With only that scene.
};

} // namespace gv::prototype
