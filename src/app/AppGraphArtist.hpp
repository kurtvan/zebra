#pragma once

// Draws the 3D graph for the Graph pane (Graph3DPane.hpp) with the library's GraphPainter, in the
// editor window's OpenGL context. The App has one: the pane's own code never uses OpenGL.

#include "app/Graph3DPane.hpp"
#include "common/GpuTimer.hpp"

#include <functional>
#include <memory>

namespace gv::graphview {
class GraphPainter;
}

namespace gv::app {

/// Everything is called on the main thread, with that context current.
class AppGraphArtist final : public GraphArtist
{
public:
    static constexpr const char* kGpuZone = "Graph: 3D picture";

    /// `gpu` times its drawing. Null: nothing does. `waitForPictures` is called before it draws:
    /// the Library's pictures come from another context, which may not have finished them.
    explicit AppGraphArtist(profiler::GpuTimer* gpu, std::function<void()> waitForPictures = {});
    ~AppGraphArtist() override;

    /// The first call makes the painter: until the 3D graph shows, there's none.
    auto CanDraw() -> bool override;
    auto DrawGraph(const GraphToDraw& wanted) -> unsigned int override;

    /// Lets the painter go.
    void Release();

private:
    void MakePainter();

    profiler::GpuTimer* m_gpu{nullptr};
    std::function<void()> m_waitForPictures{};
    std::unique_ptr<graphview::GraphPainter> m_painter{};
};

} // namespace gv::app
