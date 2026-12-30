// gv_node_prototype: the node graph as soft 3D shapes, to try by hand. Zebra doesn't use it, and it reads
// and writes none of Zebra's files. See README.md for the keys and the flags.

#include "GraphPicture.hpp"
#include "Hands.hpp"
#include "Hud.hpp"
#include "Landscape.hpp"
#include "Paper.hpp"
#include "Pinch.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gv::prototype {

namespace {

constexpr int kWindowWidth = 1440;
constexpr int kWindowHeight = 900;

struct Options {
    std::string snapshot{}; //!< Saves one picture here and quits.
    std::string film{};     //!< Saves a flight into both groups and back, picture by picture, here.
    bool measures{false};   //!< Prints how long frames take and quits.
    int extraNodes{0};
    int level{0};        //!< Where to start.
    float towards{1.0f}; //!< How far into that level's group, for a picture on the way.
    int turnedNode{-1};
    float turn{0.0f}, tip{0.0f};
    int picked{-1};
    float lean{0.0f};
};

auto ReadOptions(int count, char** words) -> Options
{
    Options options;
    for (int i = 1; i < count; ++i)
    {
        const std::string_view word = words[i];
        const auto next = [&] { return i + 1 < count ? words[++i] : "0"; };
        const auto number = [&] { return static_cast<float>(std::atof(next())); };
        if (word == "--snapshot")
            options.snapshot = next();
        else if (word == "--film")
            options.film = next();
        else if (word == "--measure")
            options.measures = true;
        else if (word == "--extra-nodes")
            options.extraNodes = std::atoi(next());
        else if (word == "--level")
            options.level = std::clamp(std::atoi(next()), 0, 2);
        else if (word == "--towards")
            options.towards = number();
        else if (word == "--turn")
        {
            options.turnedNode = std::atoi(next());
            options.turn = number();
            options.tip = number();
        }
        else if (word == "--picked")
            options.picked = std::atoi(next());
        else if (word == "--lean")
            options.lean = number();
        else
        {
            std::fprintf(stderr, "gv_node_prototype: unknown flag %s (see README.md)\n", words[i]);
            std::exit(1);
        }
    }
    return options;
}

/// Times the graphics card, a few frames behind so it never waits.
class CardTimer
{
public:
    CardTimer()
    {
        glGenQueries(static_cast<GLsizei>(m_queries.size()), m_queries.data());
    }

    void Begin()
    {
        glBeginQuery(GL_TIME_ELAPSED, m_queries[m_frame % m_queries.size()]);
    }

    void End()
    {
        glEndQuery(GL_TIME_ELAPSED);
        ++m_frame;
        if (m_frame < m_queries.size())
            return;

        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(m_queries[m_frame % m_queries.size()], GL_QUERY_RESULT, &nanoseconds);
        m_last = static_cast<float>(nanoseconds) * 1e-6f;
        m_steady = m_steady < 0.0f ? m_last : Mix(m_steady, m_last, 0.05f);
    }

    auto Last() const -> float
    {
        return m_last;
    }
    auto Steady() const -> float
    {
        return m_steady;
    }

private:
    std::array<GLuint, 4> m_queries{};
    std::size_t m_frame{0};
    float m_last{-1.0f}, m_steady{-1.0f};
};

class Prototype
{
public:
    Prototype(SDL_Window* window, const Options& options);

    void RunWindow();
    auto SaveSnapshot() -> int;
    auto SaveFilm() -> int;
    void Measure();

private:
    void DrawFrame(float seconds, bool showsTime);
    void TakeEvents();
    void TakeKey(SDL_Keycode key);
    void PressButton(const SDL_MouseButtonEvent& button);
    void ReleaseButton(const SDL_MouseButtonEvent& button);
    auto At(int x, int y) const -> Pointer;

    SDL_Window* m_window;
    Options m_options;
    int m_width{kWindowWidth}, m_height{kWindowHeight}; //!< In points.
    float m_sharpness{2.0f};                            //!< Pixels in a point.
    double m_seconds{0.0};
    bool m_quits{false};
    Uint8 m_heldButton{0}; //!< 0: none.

    Graph m_graph{MakeLandscapeGraph()};
    View m_view{};
    Hands m_hands{m_graph, m_view};
    Picked m_shownPicked{};
    Lettering m_lettering{PROTOTYPE_FONT};
    GraphPicture m_picture{m_lettering};
    Landscape m_landscape{};
    Paper m_paper{};
    CardTimer m_landscapeTimer{}, m_graphTimer{};
};

Prototype::Prototype(SDL_Window* window, const Options& options)
    : m_window(window)
    , m_options(options)
{
    AddExtraNodes(m_graph, options.extraNodes);
    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height));

    // Part of the way into a group: from its parent's view towards its own, by ratio as a flight goes.
    const Look inside = LookAtLevel(m_graph, m_view, options.level);
    const int parent = std::max(m_graph.levels[static_cast<std::size_t>(options.level)].parent, 0);
    const Look outside = LookAtLevel(m_graph, m_view, parent);
    m_view.Jump(outside);
    if (options.level > 0)
    {
        const float distance =
            outside.distance * std::pow(inside.distance / outside.distance, options.towards);
        const float share = (outside.distance - distance) / (outside.distance - inside.distance);
        m_view.Jump({outside.at + (inside.at - outside.at) * share, distance});
    }

    if (options.picked >= 0)
        m_shownPicked = {m_hands.LevelHere(), options.picked};
}

auto Prototype::At(int x, int y) const -> Pointer
{
    return {static_cast<float>(x), static_cast<float>(m_height - y)};
}

void Prototype::TakeKey(SDL_Keycode key)
{
    switch (key)
    {
        case SDLK_ESCAPE:
        case SDLK_u:
            m_hands.GoUp();
            break;
        case SDLK_f:
            m_hands.ShowAll();
            break;
        case SDLK_t:
            m_view.SetLeans(!m_view.Leans());
            break;
        case SDLK_q:
            m_quits = (SDL_GetModState() & KMOD_GUI) != 0;
            break;
        default:
            break;
    }
}

/// One button holds at a time: another pressed meanwhile does nothing.
void Prototype::PressButton(const SDL_MouseButtonEvent& button)
{
    const bool isKnown = button.button == SDL_BUTTON_LEFT || button.button == SDL_BUTTON_RIGHT;
    if (m_heldButton != 0 || !isKnown)
        return;

    m_heldButton = button.button;
    if (button.button == SDL_BUTTON_LEFT)
        m_hands.PressLeft(At(button.x, button.y), button.clicks);
    else
        m_hands.PressRight(At(button.x, button.y));
}

void Prototype::ReleaseButton(const SDL_MouseButtonEvent& button)
{
    if (button.button != m_heldButton)
        return;

    m_heldButton = 0;
    m_hands.Release();
}

void Prototype::TakeEvents()
{
    constexpr float kPointsPerStep = 10.0f; // SDL's scroll steps are tenths of a trackpad's points
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0)
    {
        if (event.type == SDL_QUIT)
            m_quits = true;
        else if (event.type == SDL_KEYDOWN && event.key.repeat == 0)
            TakeKey(event.key.keysym.sym);
        else if (event.type == SDL_MOUSEMOTION)
            m_hands.Move(At(event.motion.x, event.motion.y));
        else if (event.type == SDL_MOUSEBUTTONDOWN)
            PressButton(event.button);
        else if (event.type == SDL_MOUSEBUTTONUP)
            ReleaseButton(event.button);
        else if (event.type == SDL_MOUSEWHEEL && (SDL_GetModState() & KMOD_GUI) != 0)
            m_hands.Zoom(std::exp(event.wheel.preciseY * 0.12f));
        else if (event.type == SDL_MOUSEWHEEL)
            m_hands.Scroll(-event.wheel.preciseX * kPointsPerStep,
                           -event.wheel.preciseY * kPointsPerStep);
    }

    const float pinch = TakePinch();
    if (pinch != 1.0f)
        m_hands.Zoom(pinch);
}

void Prototype::DrawFrame(float seconds, bool showsTime)
{
    m_seconds += seconds;
    MoveSettings(m_graph, m_seconds);
    m_hands.SetWindow(static_cast<float>(m_width), static_cast<float>(m_height));
    m_hands.Step(seconds);
    if (m_options.lean != 0.0f)
        m_view.Hold(m_options.lean, -0.25f * std::abs(m_options.lean));

    const int width = static_cast<int>(static_cast<float>(m_width) * m_sharpness);
    const int height = static_cast<int>(static_cast<float>(m_height) * m_sharpness);
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);

    m_landscapeTimer.Begin();
    m_landscape.Draw(m_graph, seconds, width, height);
    m_landscapeTimer.End();

    m_graphTimer.Begin();
    m_paper.Begin(width, height);
    m_landscape.FillWindow();
    m_picture.Draw({.graph = m_graph,
                    .view = m_view,
                    .placed = placed,
                    .picked = m_hands.PickedNode().node >= 0 ? m_hands.PickedNode() : m_shownPicked,
                    .seconds = m_seconds,
                    .width = static_cast<float>(width),
                    .height = static_cast<float>(height),
                    .line = 1.4f * m_sharpness,
                    .picture = m_landscape.Picture(),
                    .paled = m_landscape.Paled()});
    DrawHud(m_lettering, {.graph = m_graph,
                          .level = LevelInHand(placed).level,
                          .width = static_cast<float>(m_width),
                          .height = static_cast<float>(m_height),
                          .pixel = 1.0f / m_sharpness,
                          .milliseconds = showsTime ? m_graphTimer.Steady() : -1.0f,
                          .landscapeMilliseconds = m_landscapeTimer.Steady(),
                          .leans = m_view.Leans()});
    m_paper.Finish();
    m_graphTimer.End();
}

void Prototype::RunWindow()
{
    ListenForPinches();
    auto before = std::chrono::steady_clock::now();
    while (!m_quits)
    {
        TakeEvents();
        SDL_GetWindowSize(m_window, &m_width, &m_height);
        int pixelsWide = 0;
        SDL_GL_GetDrawableSize(m_window, &pixelsWide, nullptr);
        m_sharpness = static_cast<float>(pixelsWide) / static_cast<float>(m_width);

        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - before).count();
        before = now;
        DrawFrame(std::min(seconds, 0.05f), true);
        m_paper.CopyToWindow();
        SDL_GL_SwapWindow(m_window);
    }
}

auto Prototype::SaveSnapshot() -> int
{
    // Long enough for the lean to settle and the beat to be in a good place.
    for (int frame = 0; frame < 78; ++frame)
    {
        if (m_options.turnedNode >= 0)
        {
            Level& level = m_graph.levels[static_cast<std::size_t>(m_hands.LevelHere())];
            Node& node = level.nodes.at(static_cast<std::size_t>(m_options.turnedNode));
            node.turn = m_options.turn;
            node.tip = m_options.tip;
            node.turnSpeed = node.tipSpeed = 0.0f;
        }
        DrawFrame(frame == 77 ? 0.0001f : 1.0f / 60.0f, false);
    }
    return m_paper.SavePng(m_options.snapshot) ? 0 : 1;
}

auto Prototype::SaveFilm() -> int
{
    constexpr float kFrame = 1.0f / 30.0f;
    constexpr int kStops[] = {0, 1, 2, 1, 0};
    m_sharpness = 1.0f;
    int saved = 0;
    for (const int level : kStops)
    {
        m_hands.Open(level);
        for (int frame = 0; frame < 54; ++frame)
        {
            DrawFrame(kFrame, false);
            std::array<char, 24> name{};
            std::snprintf(name.data(), name.size(), "/%04d.png", saved++);
            if (!m_paper.SavePng(m_options.film + name.data()))
                return 1;
        }
    }
    return 0;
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

/// A window with OpenGL ready to draw in it, or null with the reason printed.
auto OpenWindow(bool isShown) -> SDL_Window*
{
    const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE |
                         (isShown ? SDL_WINDOW_SHOWN : SDL_WINDOW_HIDDEN);

    SDL_Window* window = nullptr;
    if (SDL_Init(SDL_INIT_VIDEO) == 0)
    {
        // After SDL_Init, which puts these back to their defaults.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        window = SDL_CreateWindow("Node prototype", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  kWindowWidth, kWindowHeight, flags);
    }
    if (window == nullptr || SDL_GL_CreateContext(window) == nullptr)
    {
        std::fprintf(stderr, "gv_node_prototype: %s\n", SDL_GetError());
        return nullptr;
    }

    SDL_GL_SetSwapInterval(isShown ? 1 : 0);
    return window;
}

auto Run(const Options& options) -> int
{
    const bool isShown = !options.measures && options.snapshot.empty() && options.film.empty();
    SDL_Window* window = OpenWindow(isShown);
    if (window == nullptr)
        return 1;

    int status = 0;
    {
        const auto prototype = std::make_unique<Prototype>(window, options);
        if (options.measures)
            prototype->Measure();
        else if (!options.snapshot.empty())
            status = prototype->SaveSnapshot();
        else if (!options.film.empty())
            status = prototype->SaveFilm();
        else
            prototype->RunWindow();
    }
    SDL_GL_DeleteContext(SDL_GL_GetCurrentContext());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}

} // namespace

} // namespace gv::prototype

auto main(int count, char** words) -> int
{
    return gv::prototype::Run(gv::prototype::ReadOptions(count, words));
}
