// Pictures, films and speeds, with no window to be seen. See Prototype.hpp.

#include "Prototype.hpp"

#include "Face.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace gv::prototype {

/// Holds the node a picture was asked for with --turn.
void Prototype::PoseNode()
{
    if (m_options.turnedNode < 0)
        return;

    Level& level = m_graph.levels[static_cast<std::size_t>(m_hands.LevelHere())];
    Node& node = level.nodes.at(static_cast<std::size_t>(m_options.turnedNode));
    node.turn += m_options.turn;
    node.tip = m_options.tip;
}

auto Prototype::SaveSnapshot() -> int
{
    // Long enough for the beat to be in a good place.
    for (int frame = 0; frame < 68; ++frame)
        DrawFrame(frame == 67 ? 0.0001f : 1.0f / 60.0f, false);
    return m_paper->SavePng(m_options.snapshot) ? 0 : 1;
}

auto Prototype::SaveFilmFrame() -> bool
{
    constexpr float kFrame = 1.0f / 50.0f; // as fast as a GIF can go
    DrawFrame(kFrame, false);
    std::array<char, 24> name{};
    std::snprintf(name.data(), name.size(), "/%04d.png", m_filmed++);
    return m_paper->SavePng(m_options.film + name.data());
}

/// Into both groups and back, with every node turned right round on the way.
auto Prototype::SaveFilm() -> int
{
    constexpr int kFlies = -1; // where a stop below isn't a turn
    struct Stop {
        int level{0};
        int turns{kFlies};
        int frames{40};
    };
    constexpr std::array<Stop, 9> kStops{{{0}, {1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {2}, {1}, {0}}};

    m_sharpness = 1.0f;
    for (const Stop& stop : kStops)
    {
        if (stop.turns == kFlies)
            m_hands.Open(stop.level);
        else
            m_hands.TurnAll(stop.turns);
        for (int frame = 0; frame < stop.frames; ++frame)
        {
            if (!SaveFilmFrame())
                return 1;
        }
    }
    return 0;
}

/// Sliders pushed one after another, in the scene and then in Sun, so their displays answer.
auto Prototype::SaveDisplaysFilm() -> int
{
    struct Push {
        int level{0}, node{0}, row{0};
        std::array<float, 4> goes{}; //!< Shares of the way along, a stretch between each two.
    };
    constexpr int kFramesPerStretch = 24;
    constexpr std::array<Push, 6> kPushes{{{0, 1, 1, {0.7f, 0.1f, 1.0f, 0.7f}},
                                           {0, 3, 1, {0.67f, 0.0f, 1.0f, 0.67f}},
                                           {0, 5, 1, {0.33f, 1.0f, 0.0f, 0.33f}},
                                           {2, 1, 0, {0.06f, 0.6f, 0.0f, 0.2f}},
                                           {2, 2, 0, {0.39f, 0.95f, 0.05f, 0.39f}},
                                           {2, 2, 1, {0.5f, 0.0f, 1.0f, 0.5f}}}};

    m_sharpness = 1.0f;
    int level = 0;
    for (const Push& push : kPushes)
    {
        if (push.level != level)
            m_hands.Open(push.level);
        level = push.level;
        for (int frame = 0; frame < kFramesPerStretch * 3; ++frame)
        {
            const auto stretch = static_cast<std::size_t>(frame / kFramesPerStretch);
            const float along =
                static_cast<float>(frame % kFramesPerStretch + 1) / kFramesPerStretch;
            if (m_hands.LevelHere() == level)
                Slide(
                    {push.node, push.row, Mix(push.goes[stretch], push.goes[stretch + 1], along)});
            if (!SaveFilmFrame())
                return 1;
        }
    }
    return 0;
}

/// Sets a slider on the level being worked in, as a hand would.
void Prototype::Slide(const Slid& slid)
{
    const Level& level = m_graph.levels[static_cast<std::size_t>(m_hands.LevelHere())];
    const Node& node = level.nodes.at(static_cast<std::size_t>(slid.node));
    const int place = node.rows.at(static_cast<std::size_t>(slid.row)).setting;
    if (place < 0)
        return;

    const Rect groove = GrooveOf(node, slid.row);
    SlideTo(node, {slid.row, false}, m_graph.settings[static_cast<std::size_t>(place)],
            Mix(groove.left, groove.right, slid.share));
}

/// Those a picture was asked for with --slide.
void Prototype::SetSliders()
{
    for (const Slid& slid : m_options.slid)
        Slide(slid);
}

void Prototype::Measure()
{
    constexpr int kWarmUp = 40;
    constexpr int kFrames = 240;
    std::vector<float> card;
    std::vector<float> landscape;
    std::vector<float> processor;
    for (int frame = 0; frame < kWarmUp + kFrames; ++frame)
    {
        const auto began = std::chrono::steady_clock::now();
        DrawFrame(1.0f / 60.0f, false);
        const std::chrono::duration<float, std::milli> took =
            std::chrono::steady_clock::now() - began;
        glFinish();
        if (frame < kWarmUp)
            continue;

        card.push_back(m_graphTimer.Last());
        landscape.push_back(m_landscapeTimer.Last());
        processor.push_back(took.count());
    }

    std::ranges::sort(card);
    std::ranges::sort(landscape);
    std::ranges::sort(processor);
    const std::size_t nodes = m_graph.levels.front().nodes.size();
    std::printf(
        "%zu nodes: graph %.2f ms (p95 %.2f), landscape %.2f ms, processor %.2f ms (p95 %.2f)\n",
        nodes, static_cast<double>(card[kFrames / 2]),
        static_cast<double>(card[kFrames * 95 / 100]), static_cast<double>(landscape[kFrames / 2]),
        static_cast<double>(processor[kFrames / 2]),
        static_cast<double>(processor[kFrames * 95 / 100]));
}

} // namespace gv::prototype
