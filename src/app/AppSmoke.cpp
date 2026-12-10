// The --smoke test driver: cuts through the show, reports what played, saves snapshots and
// paces hidden windows. Never part of a normal launch.

#include "app/App.hpp"

#include "common/log.hpp"
#include "common/memory.hpp"

#include <fstream>
#include <thread>

namespace gv::app {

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

void App::SmokeStep()
{
    if (m_smokeStart.time_since_epoch().count() == 0)
    {
        m_smokeStart = Clock::now();
        m_smokeDeadline = m_smokeStart;
    }
    const double elapsed = std::chrono::duration<double>(Clock::now() - m_smokeStart).count();
    const auto& performance = m_document.Get();
    if (performance.scenes.empty())
    {
        GV_LOG_ERROR(kLogCategory, "smoke: no performance loaded");
        m_smokeDone = true;
        return;
    }
    if (!m_options.smokeRender.empty())
    {
        if (!m_smokeRenderStarted)
            StartSmokeRender();
        m_smokeRenderStarted = true;
        m_smokeDone = !m_renderJob; // finished (ReportVideoRender says how) or never started
        return;
    }
    if (m_options.smokeEdits)
    {
        SmokeEdits(elapsed);
        // Held ticks in the half second after each canvas edit (the edit's own cost).
        if (m_smokeCanvasEditAt >= 0.0 && elapsed >= m_smokeCanvasEditAt + 0.5)
        {
            const long long held = m_engine.GetStats().heldTicks - m_smokeCanvasHeldBefore;
            m_smokeCanvasHeld += held;
            GV_LOG_INFO(kLogCategory, "smoke edit (canvas): %lld held ticks in the 0.5 s after it", held);
            m_smokeCanvasEditAt = -1.0;
        }
    }
    if (m_options.smokeEdits && m_options.smokeLayer.rfind("texture", 0) == 0)
        SmokeToggleTexture(elapsed);
    if (m_options.smokeCrash && elapsed > 2.0)
    {
        auto edited = m_document.Get();
        edited.name = "recovered by the crash drill";
        Edit(std::move(edited), "Rename Performance", {});
        WriteRecovery();
        GV_LOG_INFO(kLogCategory, "smoke: simulating a crash with unsaved changes");
        std::_Exit(3);
    }
    // --smoke-cut-every 0: no automatic cuts (e.g. when MIDI drives the scenes).
    const int cut = m_options.smokeCutSeconds > 0 ? static_cast<int>(elapsed / m_options.smokeCutSeconds) : 0;
    if (cut != m_smokeLastCut && m_smokeLastCut >= 0 && !m_options.smokeSnapshots.empty())
    {
        SaveSnapshot(m_options.smokeSnapshots / ("cut" + std::to_string(m_smokeLastCut) + "-scene" + std::to_string(m_engine.LiveScene()) + ".bmp"));
    }
    if (cut != m_smokeLastCut)
    {
        m_smokeLastCut = cut;
        // Sequential, or random (out-of-order jumps, as a show with improvised triggers would do).
        const int scene = m_options.smokeRandom ? static_cast<int>(m_smokeRandom() % performance.scenes.size())
                                                : cut % static_cast<int>(performance.scenes.size());
        Trigger(scene);
        m_smokeCuts++;
    }
    if (m_options.smokeReportSeconds > 0 && elapsed >= m_smokeNextReport)
    {
        m_smokeNextReport = elapsed + m_options.smokeReportSeconds;
        const auto stats = m_engine.GetStats();
        GV_LOG_INFO(kLogCategory, "soak: %.0f min, footprint %.0f MB, %d cuts, held %lld of %lld (%.2f%%), frames over 25 ms %lld, preview instances %d",
                    elapsed / 60.0, gv::PhysicalFootprintBytes() / 1048576.0, m_smokeCuts, stats.heldTicks, stats.ticks,
                    stats.ticks > 0 ? 100.0 * stats.heldTicks / stats.ticks : 0.0, m_slowFrames, m_thumbnails.LiveInstances());
    }
    if (elapsed >= m_options.smokeSeconds)
    {
        const auto stats = m_engine.GetStats();
        const long long liveTicks = stats.ticks;
        GV_LOG_INFO(kLogCategory, "smoke: %.1fs, %d cuts, %lld ticks, %lld presented, %lld held (%.2f%%: %lld waiting for a scene to prepare, %lld late within 0.5 s of a cut, %lld late otherwise), frames over 25 ms: %lld, pre-warm %d/%d",
                    elapsed, m_smokeCuts, liveTicks, stats.presentedFrames, stats.heldTicks,
                    liveTicks > 0 ? 100.0 * stats.heldTicks / liveTicks : 0.0, stats.heldWaitingTicks, stats.heldNearCutTicks, stats.heldTicks - stats.heldWaitingTicks - stats.heldNearCutTicks,
                    m_slowFrames, stats.warmDone, stats.warmTotal);
        GV_LOG_INFO(kLogCategory, "smoke: render size %dx%d (%s)", m_engine.RenderWidth(), m_engine.RenderHeight(),
                    performance.canvas.matchScreen ? "match screen" : "show canvas");
        for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
        {
            const auto info = m_engine.Scene(i);
            const auto held = stats.heldByScene.count(i) ? stats.heldByScene.at(i) : 0;
            const auto source = m_engine.VideoSourceOf(i);
            const auto video = source ? m_video.StateOf(*source) : std::nullopt;
            char dropped[32] = "never live long enough";
            if (info.droppedFraction >= 0.0)
                std::snprintf(dropped, sizeof(dropped), "%.1f%% of its live frames", info.droppedFraction * 100.0);
            char gpu[32] = "-";
            if (auto it = m_gpuByScene.find(i); it != m_gpuByScene.end() && it->second.second > 0)
                std::snprintf(gpu, sizeof(gpu), "%.1f ms", it->second.first / static_cast<double>(it->second.second));
            GV_LOG_INFO(kLogCategory, "smoke: scene %d %-10s %6.1f ms/frame%s, live GPU %s, held %lld (%s), video %s", i,
                        performance.scenes[static_cast<size_t>(i)].id.c_str(), info.frameMs, info.heavy ? " (heavy)" : "", gpu, held,
                        dropped, video ? gv::io::ToString(*video) : "-");
        }
        const auto clock = m_midi->Clock();
        GV_LOG_INFO(kLogCategory, "smoke: MIDI clock %s, %.1f BPM, %s, position %s, source %s", clock.receiving ? "receiving" : "absent", clock.bpm,
                    clock.running ? "running" : "stopped", clock.positionKnown ? "known" : "unknown", clock.sourceName.c_str());
        if (m_options.smokeEdits)
            GV_LOG_INFO(kLogCategory, "smoke: canvas edits refused: %d, held ticks within 0.5 s after them: %lld", m_smokeCanvasRefusals, m_smokeCanvasHeld);
        m_smokeOk = stats.presentedFrames > liveTicks / 2 && m_smokeCanvasRefusals == 0;
        m_smokeDone = true;
    }
}

void App::StartSmokeRender()
{
    gv::app::RenderChoices choices;
    choices.fps = m_options.smokeRenderFps;
    choices.seconds = m_options.smokeRenderSeconds > 0.0 ? m_options.smokeRenderSeconds : gv::app::DefaultRenderSeconds(DecodedTimelineSeconds());
    StartVideoRender(m_options.smokeRender, choices);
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
}

void App::SaveSnapshot(const std::filesystem::path& file)
{
    const int width = m_engine.RenderWidth();
    const int height = m_engine.RenderHeight();
    if (m_readFbo == 0)
        glGenFramebuffers(1, &m_readFbo);
    std::vector<unsigned char> rgba(static_cast<size_t>(width) * height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_engine.PresentedTexture(), 0);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    WriteBmp(file, rgba, width, height);
}

void App::WriteBmp(const std::filesystem::path& file, const std::vector<unsigned char>& rgba, int width, int height)
{
    const int rowBytes = (width * 3 + 3) & ~3;
    const uint32_t imageBytes = static_cast<uint32_t>(rowBytes * height);
    std::vector<unsigned char> bmp(54 + imageBytes, 0);
    auto put32 = [&](size_t at, uint32_t value) { for (int i = 0; i < 4; ++i) bmp[at + i] = static_cast<unsigned char>(value >> (8 * i)); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, 54 + imageBytes);
    put32(10, 54);
    put32(14, 40);
    put32(18, static_cast<uint32_t>(width));
    put32(22, static_cast<uint32_t>(height));
    bmp[26] = 1;
    bmp[28] = 24;
    put32(34, imageBytes);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const unsigned char* p = &rgba[static_cast<size_t>((y * width + x) * 4)];
            unsigned char* q = &bmp[54 + static_cast<size_t>(y * rowBytes + x * 3)];
            q[0] = p[2];
            q[1] = p[1];
            q[2] = p[0];
        }
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
}

} // namespace gv::app
