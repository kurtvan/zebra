// The --smoke test driver: cuts through the show, reports what played, saves snapshots and
// paces hidden windows. Never part of a normal launch. Its scripted edits are in
// AppSmokeEdits.cpp and AppSmokeCanvas.cpp.

#include "app/App.hpp"

#include "app/Help.hpp"
#include "app/macos/Displays.hpp"
#include "app/macos/Window.hpp"
#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>
#include <utility>

namespace gv::app {

namespace {

constexpr size_t kBmpHeaderBytes = 54;

/// Writes `value` into `bytes` at `at`, least significant byte first.
void PutLittleEndian32(std::vector<unsigned char>& bytes, size_t at, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
}

/// A 24-bit BMP file's bytes, from bottom-up RGBA pixels (as GL reads them).
auto BmpBytes(const std::vector<unsigned char>& rgba, int width, int height)
    -> std::vector<unsigned char>
{
    const int rowBytes = (width * 3 + 3) & ~3;
    const uint32_t imageBytes = static_cast<uint32_t>(rowBytes * height);
    std::vector<unsigned char> bmp(kBmpHeaderBytes + imageBytes, 0);

    bmp[0] = 'B';
    bmp[1] = 'M';
    PutLittleEndian32(bmp, 2, kBmpHeaderBytes + imageBytes);
    PutLittleEndian32(bmp, 10, kBmpHeaderBytes);
    PutLittleEndian32(bmp, 14, 40);
    PutLittleEndian32(bmp, 18, static_cast<uint32_t>(width));
    PutLittleEndian32(bmp, 22, static_cast<uint32_t>(height));
    bmp[26] = 1;
    bmp[28] = 24;
    PutLittleEndian32(bmp, 34, imageBytes);

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const unsigned char* rgb = &rgba[static_cast<size_t>((y * width + x) * 4)];
            unsigned char* bgr = &bmp[kBmpHeaderBytes + static_cast<size_t>(y * rowBytes + x * 3)];
            bgr[0] = rgb[2];
            bgr[1] = rgb[1];
            bgr[2] = rgb[0];
        }
    }
    return bmp;
}

/// How many of a scene's live frames were dropped, for the smoke summary.
auto DroppedFramesText(double droppedFraction) -> std::string
{
    if (droppedFraction < 0.0)
        return "never live long enough";

    char text[32];
    std::snprintf(text, sizeof(text), "%.1f%% of its live frames", droppedFraction * 100.0);
    return text;
}

auto PercentOf(long long part, long long whole) -> double
{
    return whole > 0 ? 100.0 * part / whole : 0.0;
}

} // namespace

auto App::SmokeSucceeded() const -> bool
{
    return m_smokeOk;
}

void App::PaceSmoke()
{
    m_smokeDeadline += std::chrono::microseconds(16667);
    const auto now = Clock::now();
    if (m_smokeDeadline < now)
        m_smokeDeadline = now;
    std::this_thread::sleep_until(m_smokeDeadline);
}

auto App::SmokeDisplays() const -> std::vector<Display>
{
    const double third = m_options.smokeSeconds / 3.0;
    const std::chrono::duration<double> elapsed = Clock::now() - m_smokeStart;
    const bool unplugged = m_options.smokeOutputUnplug && m_smokeStart != Clock::time_point{} &&
                           elapsed.count() > third && elapsed.count() < 2.0 * third;

    if (unplugged)
        return {};

    static const std::vector<Display> pretend = [] {
        std::vector<Display> displays = ListDisplays();
        displays.resize(std::min<size_t>(displays.size(), 1));

        for (Display& display : displays)
            display.name = "Smoke display";

        return displays;
    }();

    return pretend;
}

void App::HoldAsAMenuWhenDue(double elapsed)
{
    const bool due = m_options.smokeMenuSeconds > 0.0 && elapsed > 2.0 && !m_smokeMenuOpened;
    if (!due)
        return;

    m_smokeMenuOpened = true;
    const long long shownBefore = m_engine.GetStats().presentedFrames;
    HoldMainThreadAsAMenuDoes(m_options.smokeMenuSeconds);
    m_smokeFramesDuringMenu = m_engine.GetStats().presentedFrames - shownBefore;

    GV_LOG_INFO(kLogCategory, "smoke: the engine made %lld frames in %.1f s with a menu open",
                m_smokeFramesDuringMenu, m_options.smokeMenuSeconds);
}

auto App::SmokeOutputPassed() const -> bool
{
    if (!m_options.smokeOutput)
        return true;

    const bool open = m_liveOutput.IsOpen();
    if (!open)
        GV_LOG_ERROR(kLogCategory, "smoke: the output window isn't open");

    // Far fewer than 60 a second: a busy machine still passes, a stopped show doesn't.
    const double fewest = m_options.smokeMenuSeconds * 5.0;
    const bool movedDuringMenu = static_cast<double>(m_smokeFramesDuringMenu) >= fewest;
    if (!movedDuringMenu)
        GV_LOG_ERROR(kLogCategory, "smoke: the show stopped while a menu was open");

    return open && movedDuringMenu;
}

void App::KeepEditorBusyWhenAsked() const
{
    const auto until =
        Clock::now() + std::chrono::duration<double, std::milli>(m_options.smokeEditorBusyMs);

    while (Clock::now() < until) {}
}

void App::SmokeStep()
{
    StartSmokeClockOnce();
    const double elapsed = std::chrono::duration<double>(Clock::now() - m_smokeStart).count();
    const auto& performance = m_document.Get(); // as it was before this step's edits
    if (performance.scenes.empty())
    {
        GV_LOG_ERROR(kLogCategory, "smoke: no performance loaded");
        m_smokeDone = true;
        return;
    }

    const bool rendersVideo = !m_options.smokeRender.empty();
    if (rendersVideo)
        return RunSmokeRender();

    const bool exportsForWeb = !m_options.smokeExportWeb.empty();
    if (exportsForWeb)
        return RunSmokeWebExport();

    RunSmokeEditsWhenAsked(elapsed);

    const bool crashDrillDue = m_options.smokeCrash && elapsed > 2.0;
    if (crashDrillDue)
        SimulateCrash();

    HoldAsAMenuWhenDue(elapsed);
    CutWhenDue(elapsed, performance);
    ReportSoakWhenDue(elapsed);
    PushInputWhenDue(elapsed);

    if (elapsed >= m_options.smokeSeconds)
        FinishSmokeRun(elapsed, performance);
}

/// Twice a second, a key let go that nothing listens for: an input the latency metrics follow
/// to the screen, as they would a person's.
void App::PushInputWhenDue(double elapsed)
{
    constexpr double kInputsPerSecond = 2.0;
    const int due = static_cast<int>(elapsed * kInputsPerSecond);

    if (due <= m_smokeInputsPushed)
        return;

    m_smokeInputsPushed = due;

    SDL_Event keyUp{};
    keyUp.type = SDL_KEYUP;
    keyUp.key.timestamp = SDL_GetTicks();
    keyUp.key.keysym.scancode = SDL_SCANCODE_UNKNOWN;
    SDL_PushEvent(&keyUp);
}

void App::StartSmokeClockOnce()
{
    const bool started = m_smokeStart.time_since_epoch().count() != 0;
    if (started)
        return;

    m_smokeStart = Clock::now();
    m_smokeDeadline = m_smokeStart;
    if (m_options.smokeLivePreview)
        StartLivePreview();
}

/// --smoke-render: starts the render on the first step, and ends the run when it's over.
void App::RunSmokeRender()
{
    if (!m_smokeRenderStarted)
        StartSmokeRender();

    m_smokeRenderStarted = true;
    m_smokeDone = !m_renderJob; // finished (ReportVideoRender says how) or never started
}

/// --smoke-export-web: starts the export on the first step, and ends the run once it's written
/// (ReportFinishedWebExport says whether it passed).
void App::RunSmokeWebExport()
{
    if (!m_smokeExportStarted)
        StartSmokeWebExport();

    m_smokeExportStarted = true;
    m_smokeDone = !m_webExport.valid();
}

void App::StartSmokeRender()
{
    const bool lengthGiven = m_options.smokeRenderSeconds > 0.0;
    const double length =
        lengthGiven ? m_options.smokeRenderSeconds : DefaultRenderSeconds(DecodedTimelineSeconds());

    RenderChoices choices;
    choices.fps = m_options.smokeRenderFps;
    choices.seconds = length;
    StartVideoRender(m_options.smokeRender, choices);
}

void App::RunSmokeEditsWhenAsked(double elapsed)
{
    SmokeHoldInputWhenDue(elapsed);

    if (!m_options.smokeEdits)
        return;

    SmokeEdits(elapsed);
    SmokeDragSliderWhenDue(elapsed);
    CountHeldTicksAfterCanvasEdit(elapsed);

    const bool texturesToggle = m_options.smokeLayer.rfind("texture", 0) == 0;
    if (texturesToggle)
        SmokeToggleTexture(elapsed);
}

/// Held ticks in the half second after each canvas edit (the edit's own cost).
void App::CountHeldTicksAfterCanvasEdit(double elapsed)
{
    const bool editCounting = m_smokeCanvasEditAt >= 0.0;
    const bool halfSecondPassed = elapsed >= m_smokeCanvasEditAt + 0.5;
    if (!editCounting || !halfSecondPassed)
        return;

    const long long held = m_engine.GetStats().heldTicks - m_smokeCanvasHeldBefore;
    m_smokeCanvasHeld += held;
    m_smokeCanvasEditAt = -1.0;
    GV_LOG_INFO(kLogCategory, "smoke edit (canvas): %lld held ticks in the 0.5 s after it", held);
}

/// --smoke-crash: an unsaved edit, the recovery copy, then an abrupt exit.
void App::SimulateCrash()
{
    auto edited = m_document.Get();
    edited.name = "recovered by the crash drill";
    Edit(std::move(edited), "Rename Performance", {});
    WriteRecovery();

    GV_LOG_INFO(kLogCategory, "smoke: simulating a crash with unsaved changes");
    std::_Exit(3);
}

/// Cuts to the next scene every --smoke-cut-every seconds, saving a snapshot just before if
/// asked. 0 seconds: no automatic cuts (e.g. when MIDI drives the scenes).
void App::CutWhenDue(double elapsed, const model::Performance& performance)
{
    const bool cutsAutomatically = m_options.smokeCutSeconds > 0;
    const int cut = cutsAutomatically ? static_cast<int>(elapsed / m_options.smokeCutSeconds) : 0;
    if (cut == m_smokeLastCut)
        return;

    const bool snapshotDue = m_smokeLastCut >= 0 && !m_options.smokeSnapshots.empty();
    if (snapshotDue)
        SaveSnapshot(SnapshotFileBeforeCut());

    m_smokeLastCut = cut;
    Trigger(SmokeSceneForCut(cut, performance));
    m_smokeCuts++;
}

auto App::SnapshotFileBeforeCut() const -> std::filesystem::path
{
    const std::string cut = std::to_string(m_smokeLastCut);
    const std::string scene = std::to_string(m_engine.LiveScene());
    return m_options.smokeSnapshots / ("cut" + cut + "-scene" + scene + ".bmp");
}

/// Sequential, or random (out-of-order jumps, as a show with improvised triggers would do).
auto App::SmokeSceneForCut(int cut, const model::Performance& performance) -> int
{
    if (m_options.smokeRandom)
        return static_cast<int>(m_smokeRandom() % performance.scenes.size());

    return cut % static_cast<int>(performance.scenes.size());
}

/// --smoke-report-every: playback so far, and the metrics sampler's newest perf line (memory,
/// fps, GL objects…), for soak tests.
void App::ReportSoakWhenDue(double elapsed)
{
    const bool due = m_options.smokeReportSeconds > 0 && elapsed >= m_smokeNextReport;
    if (!due)
        return;

    m_smokeNextReport = elapsed + m_options.smokeReportSeconds;
    const auto stats = m_engine.GetStats();
    const auto latest = m_metrics.Latest();
    const bool sampled = latest.windowSeconds > 0.0;
    const auto perf = sampled ? metrics::FormatPerfLine(latest) : "no perf line yet";

    GV_LOG_INFO(kLogCategory,
                "soak: %.0f min, %d cuts, held %lld of %lld (%.2f%%), frames over 25 ms %lld, "
                "preview instances %d; %s",
                elapsed / 60.0, m_smokeCuts, stats.heldTicks, stats.ticks,
                PercentOf(stats.heldTicks, stats.ticks), m_slowFrames,
                m_thumbnails.LiveInstances(), perf.c_str());
}

/// Logs the summary and decides whether the run passed: most ticks presented a frame, and no
/// canvas edit was refused.
void App::FinishSmokeRun(double elapsed, const model::Performance& performance)
{
    const auto stats = m_engine.GetStats();
    LogSmokeTotals(elapsed, stats, performance);
    for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
        LogSmokeScene(i, stats, performance);
    LogMidiClock();

    if (m_options.smokeEdits)
    {
        GV_LOG_INFO(kLogCategory,
                    "smoke: canvas edits refused: %d, held ticks within 0.5 s after them: %lld",
                    m_smokeCanvasRefusals, m_smokeCanvasHeld);
    }

    const bool mostFramesShown = stats.presentedFrames > stats.ticks / 2;
    m_smokeOk = mostFramesShown && m_smokeCanvasRefusals == 0 && SmokeLivePreviewPassed() &&
                SmokeOutputPassed();
    m_smokeDone = true;
}

void App::LogSmokeTotals(double elapsed,
                         const engine::Engine::Stats& stats,
                         const model::Performance& performance)
{
    const long long liveTicks = stats.ticks;
    const long long heldOtherwise =
        stats.heldTicks - stats.heldWaitingTicks - stats.heldNearCutTicks;
    GV_LOG_INFO(kLogCategory,
                "smoke: %.1fs, %d cuts, %lld ticks, %lld presented, %lld held (%.2f%%: "
                "%lld waiting for a scene to prepare, %lld late within 0.5 s of a cut, "
                "%lld late otherwise), frames over 25 ms: %lld, pre-warm %d/%d",
                elapsed, m_smokeCuts, liveTicks, stats.presentedFrames, stats.heldTicks,
                PercentOf(stats.heldTicks, liveTicks), stats.heldWaitingTicks,
                stats.heldNearCutTicks, heldOtherwise, m_slowFrames, stats.warmDone,
                stats.warmTotal);

    const char* sizeFrom = performance.canvas.matchScreen ? "match screen" : "show canvas";
    GV_LOG_INFO(kLogCategory, "smoke: render size %dx%d (%s)", m_engine.RenderWidth(),
                m_engine.RenderHeight(), sizeFrom);
}

void App::LogSmokeScene(int scene,
                        const engine::Engine::Stats& stats,
                        const model::Performance& performance)
{
    const auto info = m_engine.Scene(scene);
    const auto held = stats.heldByScene.count(scene) ? stats.heldByScene.at(scene) : 0;
    const std::string videos = SmokeSceneVideosText(scene);
    const std::string dropped = DroppedFramesText(info.droppedFraction);
    const std::string gpu = SmokeSceneGpuText(scene);
    const auto& id = performance.scenes[static_cast<size_t>(scene)].id;

    GV_LOG_INFO(kLogCategory,
                "smoke: scene %d %-10s %6.1f ms/frame%s, live GPU %s, held %lld (%s), video %s",
                scene, id.c_str(), info.frameMs, info.heavy ? " (heavy)" : "", gpu.c_str(), held,
                dropped.c_str(), videos.c_str());
}

/// The state of each video the scene shows ("live (300 frames), live (298 frames)"), or "-" with none.
auto App::SmokeSceneVideosText(int scene) const -> std::string
{
    std::string text;

    for (const model::VideoSource& source : m_engine.VideosOf(scene))
    {
        const auto state = m_video.StateOf(source);
        text += text.empty() ? "" : ", ";
        text += state ? io::ToString(*state) : "-";
        text += " (" + std::to_string(m_video.FramesShown(source)) + " frames)";
    }

    return text.empty() ? "-" : text;
}

/// The scene's average live GPU time over the run, or "-" if it was never measured live.
auto App::SmokeSceneGpuText(int scene) const -> std::string
{
    const auto found = m_gpuByScene.find(scene);
    const bool measured = found != m_gpuByScene.end() && found->second.second > 0;
    if (!measured)
        return "-";

    const auto& [sumMs, samples] = found->second;
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f ms", sumMs / static_cast<double>(samples));
    return text;
}

void App::LogMidiClock()
{
    const auto clock = m_midi->Clock();
    GV_LOG_INFO(kLogCategory, "smoke: MIDI clock %s, %.1f BPM, %s, position %s, source %s",
                clock.receiving ? "receiving" : "absent", clock.bpm,
                clock.running ? "running" : "stopped", clock.positionKnown ? "known" : "unknown",
                clock.sourceName.c_str());
}

void App::SnapshotEditorWhenDue(int width, int height)
{
    const double secondsRunning =
        std::chrono::duration<double>(Clock::now() - m_smokeStart).count();
    const bool due = !m_options.smokeEditorSnapshot.empty() && !m_editorSnapshotTaken &&
                     secondsRunning > m_options.smokeEditorSnapshotAt;

    if (!due)
        return;

    std::vector<unsigned char> rgba(static_cast<size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    WriteBmp(m_options.smokeEditorSnapshot, rgba, width, height);
    m_editorSnapshotTaken = true;
    LogSmokeHelp();
}

/// --smoke-help: turns help on and rests the pointer at the point asked for. Call before
/// ImGui::NewFrame, after the window's own events.
void App::PointAtSmokeHelp()
{
    if (m_options.smokeHelp.empty())
        return;

    float x = 0.f;
    float y = 0.f;
    if (std::sscanf(m_options.smokeHelp.c_str(), "%f,%f", &x, &y) != 2)
        return;

    ImGui::GetIO().AddMousePosEvent(x, y);

    if (!HelpStaysOn())
        ToggleHelp();
}

/// --smoke-clicks: moves the pointer to the place whose turn it is, and clicks there. Call it as
/// PointAtSmokeHelp.
void App::ClickSmokePlaces()
{
    constexpr double kFrom = 2.0;
    constexpr double kEach = 0.5;
    constexpr double kPress = 0.2, kRelease = 0.3; // after the pointer has got there
    const double since = ImGui::GetTime() - kFrom;
    if (m_options.smokeClicks.empty() || since < 0.0)
        return;

    std::istringstream places(m_options.smokeClicks);
    std::string place;
    int count = 0;
    ImVec2 at;
    ImGuiMouseButton button = ImGuiMouseButton_Left;
    bool wasHeld = false, isHeld = false; // at the place before, and at this one
    bool isWithShift = false;
    while (count <= static_cast<int>(since / kEach) && std::getline(places, place, ';'))
    {
        count += std::sscanf(place.c_str(), "%f,%f", &at.x, &at.y) == 2 ? 1 : 0;
        button = place.ends_with(",right") ? ImGuiMouseButton_Right : ImGuiMouseButton_Left;
        isWithShift = place.ends_with(",shift");
        wasHeld = std::exchange(isHeld, place.ends_with(",hold"));
    }

    const double here = since - (count - 1) * kEach;
    const bool isPressed = wasHeld || here >= kPress;
    const bool isLetGo = !isHeld && here >= kRelease;
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, isWithShift);
    ImGui::GetIO().AddMousePosEvent(at.x, at.y);
    ImGui::GetIO().AddMouseButtonEvent(button, isPressed && !isLetGo);
}

void App::LogSmokeHelp()
{
    if (!m_options.smokeHelp.empty())
        GV_LOG_INFO(kLogCategory, "smoke: help at %s says: %s", m_options.smokeHelp.c_str(),
                    ExplainedNow().c_str());
}

void App::SaveSnapshot(const std::filesystem::path& file)
{
    const int width = m_engine.RenderWidth();
    const int height = m_engine.RenderHeight();
    if (m_readFbo == 0)
        gl::GenFramebuffers(1, &m_readFbo);

    std::vector<unsigned char> rgba(static_cast<size_t>(width) * height * 4);
    const GLuint presented = m_engine.PresentedTexture();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, presented, 0);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    WriteBmp(file, rgba, width, height);
}

void App::WriteBmp(const std::filesystem::path& file,
                   const std::vector<unsigned char>& rgba,
                   int width,
                   int height)
{
    const auto bmp = BmpBytes(rgba, width, height);

    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
}

} // namespace gv::app
