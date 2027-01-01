// Pictures, films and speeds, with no window to be seen. See Prototype.hpp.

#include "Prototype.hpp"

#include "graphview/Displays.hpp"
#include "graphview/Face.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace gv::prototype {

using namespace graphview;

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
    return m_frame.SavePng(m_options.snapshot) ? 0 : 1;
}

auto Prototype::SaveFilmFrame() -> bool
{
    constexpr float kFrame = 1.0f / 50.0f; // as fast as a GIF can go
    DrawFrame(kFrame, false);
    std::array<char, 24> name{};
    std::snprintf(name.data(), name.size(), "/%04d.png", m_filmed++);
    return m_frame.SavePng(m_options.film + name.data());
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
    constexpr int kFlightFrames = 10; // long enough to get into a group
    constexpr std::array<Push, 6> kPushes{{{0, 1, 1, {0.7f, 0.1f, 1.0f, 0.7f}},
                                           {0, 3, 1, {0.67f, 0.0f, 1.0f, 0.67f}},
                                           {0, 5, 1, {0.33f, 1.0f, 0.0f, 0.33f}},
                                           {2, 1, 0, {0.06f, 0.6f, 0.0f, 0.2f}},
                                           {2, 2, 0, {0.39f, 0.95f, 0.05f, 0.39f}},
                                           {2, 2, 1, {0.5f, 0.0f, 1.0f, 0.5f}}}};

    m_sharpness = 1.0f;
    for (const Push& push : kPushes)
    {
        const bool isElsewhere = m_hands.LevelHere() != push.level;
        if (isElsewhere)
            m_hands.Open(push.level);
        for (int frame = 0; isElsewhere && frame < kFlightFrames; ++frame)
        {
            if (!SaveFilmFrame())
                return 1;
        }
        if (!FilmPush(push))
            return 1;
    }
    return 0;
}

auto Prototype::FilmPush(const Push& push) -> bool
{
    constexpr int kFrames = 40; // for each stretch
    for (std::size_t stretch = 0; stretch + 1 < push.goes.size(); ++stretch)
        for (int frame = 1; frame <= kFrames; ++frame)
        {
            const float along = static_cast<float>(frame) / kFrames;
            Slide({push.node, push.row, Mix(push.goes[stretch], push.goes[stretch + 1], along)});
            if (!SaveFilmFrame())
                return false;
        }
    return true;
}

/// Sets a slider on the level being worked in, as a hand would.
void Prototype::Slide(const Slid& slid)
{
    const Level& level = m_graph.levels[static_cast<std::size_t>(m_hands.LevelHere())];
    const Node& node = level.nodes.at(static_cast<std::size_t>(slid.node));
    const int place = node.rows.at(static_cast<std::size_t>(slid.row)).setting;
    if (place < 0)
        return;

    SetShare(m_graph.settings[static_cast<std::size_t>(place)], false, slid.share);
}

/// Those a picture was asked for with --slide.
void Prototype::SetSliders()
{
    for (const Slid& slid : m_options.slid)
        Slide(slid);
}

/// Where the scene's previews are, in the screen's pixels, clear of their frames and of what's
/// written on them.
auto Prototype::PreviewsInWindow() const -> std::vector<Rect>
{
    constexpr float kFrame = kLargestPixel * 1.5f; // points
    const auto inPixels = [&](Vec3 world, float aside) {
        const Vec3 seen = m_view.InWindow(world);
        return Spot{((seen.x + 1.0f) * 0.5f * static_cast<float>(m_width) + aside) * m_sharpness,
                    ((seen.y + 1.0f) * 0.5f * static_cast<float>(m_height) + aside) * m_sharpness};
    };

    std::vector<Rect> previews;
    const std::vector<PlacedLevel> levels = PlaceNodes(m_graph, m_view);
    for (const PlacedNode& placed : levels.front().nodes)
    {
        const Screen screen = ScreenShownBy(m_graph, 0, placed.node).screen;
        if (screen == Screen::None || IsDisplay(screen))
            continue;

        const Rect face =
            FreeOnFace(m_graph.levels[0].nodes[static_cast<std::size_t>(placed.node)]);
        const Spot low = inPixels(PointAt(placed.body, {face.left, face.bottom, 0.0f}), kFrame);
        const Spot high = inPixels(PointAt(placed.body, {face.right, face.top, 0.0f}), -kFrame);
        const bool hasRoom = high.x > low.x && high.y > low.y;
        if (hasRoom)
            previews.push_back({low.x, low.y, high.x, high.y});
    }
    return previews;
}

auto Prototype::CheckPictures() -> bool
{
    constexpr float kOnePixel = 0.5f;                    // points: as if there were no big ones
    const Rect underNodes{0.0f, 60.0f, 1440.0f, 180.0f}; // points: nothing but the picture behind
    m_options.pixel = kLargestPixel;
    DrawFrame(1.0f, false);
    const std::vector<unsigned char> drawn = m_frame.Pixels();
    m_options.pixel = kOnePixel;
    DrawFrame(0.0f, false);
    const std::vector<unsigned char> fine = m_frame.Pixels();

    const int across = static_cast<int>(static_cast<float>(m_width) * m_sharpness);
    const int up = static_cast<int>(static_cast<float>(m_height) * m_sharpness);
    m_frame.Open(m_landscape.Paled(), across, up);
    const std::vector<unsigned char> alone = m_frame.Pixels();

    const auto isSame = [&](const std::vector<unsigned char>& expected, const Rect& part) {
        for (int y = static_cast<int>(part.bottom); y < static_cast<int>(part.top); ++y)
        {
            const auto from = (y * across + static_cast<int>(part.left)) * 3;
            const auto to = (y * across + static_cast<int>(part.right)) * 3;
            if (!std::equal(drawn.begin() + from, drawn.begin() + to, expected.begin() + from))
                return false;
        }
        return true;
    };
    const std::vector<Rect> previews = PreviewsInWindow();
    const bool areSame =
        std::ranges::all_of(previews, [&](const Rect& preview) { return isSame(fine, preview); });
    const Rect behind{underNodes.left * m_sharpness, underNodes.bottom * m_sharpness,
                      underNodes.right * m_sharpness, underNodes.top * m_sharpness};
    return !previews.empty() && areSame && isSame(alone, behind);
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
