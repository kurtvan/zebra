#include "app/VideoManager.hpp"

#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/RenderPlan.hpp"
#include "model/Groups.hpp"
#include "model/MissingFiles.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace gv::app {

namespace {

constexpr const char* kLogCategory = "video";
constexpr long long kFenceLifetimeFrames = 8; //!< Lanes wait on a fence within a frame or two; keep a margin.

auto ToIo(model::VideoFit fit) -> io::VideoFit
{
    switch (fit)
    {
        case model::VideoFit::Fill:
            return io::VideoFit::Fill;
        case model::VideoFit::Fit:
            return io::VideoFit::Fit;
        case model::VideoFit::Stretch:
            return io::VideoFit::Stretch;
    }
    return io::VideoFit::Fill;
}

} // namespace

VideoManager::~VideoManager()
{
    Clear();
}

void VideoManager::Clear()
{
    for (auto& [frame, fence] : m_fences)
        gl::DeleteSync(fence);
    m_fences.clear();
    m_sources.clear();
}

auto VideoManager::KeyOf(const model::VideoSource& source) -> std::string
{
    return model::PlayerKey(source);
}

void VideoManager::Load(const model::Performance& performance)
{
    LoadSources(model::FlattenScenes(performance));
}

void VideoManager::LoadSources(const model::Performance& performance)
{
    m_performance = performance;

    // Sources still used are kept, so an edit doesn't restart a playing video, and the rest go.
    // Every video file gets a player per start and fit its nodes play it with, so scenes switching
    // to it carry on from where it was.
    const std::vector<WantedVideo> wanted = VideosOf(m_performance);
    auto before = std::exchange(m_sources, {});

    for (const WantedVideo& video : wanted)
        KeepSource(video, before);

    for (const WantedVideo& video : wanted)
    {
        if (!m_sources.contains(KeyOf(video.source)))
            AddSource(video, before);
    }

    m_sourcesGauge.Set(static_cast<double>(m_sources.size()));
    GV_LOG_INFO(kLogCategory, "%zu video source(s) for %zu scenes", m_sources.size(),
                m_performance.scenes.size());
}

auto VideoManager::VideosOf(const model::Performance& performance) -> std::vector<WantedVideo>
{
    std::vector<WantedVideo> videos;
    std::set<std::string> seen;

    for (const auto& scene : performance.scenes)
    {
        for (const auto& node : scene.graph.nodes)
        {
            if (node.type != model::NodeType::VideoSource)
                continue;

            const auto& source = model::ParamsOf<model::VideoSourceParams>(node).source;
            const std::string key = KeyOf(source);
            const bool isNew = !key.empty() && seen.insert(key).second;

            if (isNew)
                videos.push_back({source, model::IsFileMissing(scene.graph, node)});
        }
    }

    return videos;
}

void VideoManager::KeepSource(const WantedVideo& video, std::map<std::string, SourceEntry>& before)
{
    const auto kept = before.find(KeyOf(video.source));

    if (kept == before.end())
        return;

    // A file that went away may play on from memory. One that's back is opened again.
    const bool isBack = kept->second.isLost && !video.isMissing;

    if (!isBack)
    {
        kept->second.isLost = video.isMissing;
        m_sources.insert(std::move(*kept));
    }

    before.erase(kept);
}

void VideoManager::AddSource(const WantedVideo& video, std::map<std::string, SourceEntry>& before)
{
    const model::VideoSource& source = video.source;
    SourceEntry entry;

    if (source.type == model::VideoSourceType::Syphon)
    {
        entry.source = io::CreateSyphonVideoSource(source.appName, source.serverName);
        entry.plays = source;
        m_sources.emplace(KeyOf(source), std::move(entry));
        return;
    }

    entry = PlayerOf(video, before);

    if (entry.source == nullptr)
        return;

    entry.plays = source;
    entry.isLost = video.isMissing;
    entry.source->SetPlayback(source.startSeconds, entry.speed);

    if (m_canvasWidth > 0)
        entry.source->SetLayout(ToIo(source.fit), m_canvasWidth, m_canvasHeight);

    m_sources.emplace(KeyOf(source), std::move(entry));
}

auto VideoManager::PlayerOf(const WantedVideo& video, std::map<std::string, SourceEntry>& before)
    -> SourceEntry
{
    // A node's start or fit changed: its player carries on with the new ones (jumping to the new
    // start), even if its file went away. One whose file is back is opened again.
    const auto sameFile = std::ranges::find_if(before, [&](const auto& item) {
        const auto& [key, entry] = item;
        const bool isBack = entry.isLost && !video.isMissing;
        return entry.plays.type == model::VideoSourceType::File &&
               entry.plays.path == video.source.path && !isBack;
    });

    SourceEntry player;

    if (sameFile != before.end())
    {
        player = std::move(sameFile->second);
        before.erase(sameFile);
    }
    else if (!video.isMissing)
    {
        player.source = m_openFile(video.source.path);
    }

    return player;
}

void VideoManager::BeginFrame(const engine::VideoNeeds& needs)
{
    m_frame++;
    DropOldFences();

    std::set<std::string> playing;
    for (const auto& use : needs.onScreen)
        playing.insert(KeyOf(use.source));

    PlaySwitchedTo(needs.switchedTo);
    LineUpUpcoming(needs.upcoming, playing);
    PlayOnly(needs.onScreen, playing);
    MeasurePaces(playing);
    KeepFramesReady(needs, playing);
}

void VideoManager::DropOldFences()
{
    while (!m_fences.empty() && m_fences.front().first < m_frame - kFenceLifetimeFrames)
    {
        gl::DeleteSync(m_fences.front().second);
        m_fences.pop_front();
    }
}

void VideoManager::PlaySwitchedTo(const std::vector<model::VideoSource>& sources)
{
    for (const auto& source : sources)
    {
        const auto upcoming = m_upcoming.find(KeyOf(source));
        const bool waitsAtStart = upcoming != m_upcoming.end() && upcoming->second;

        if (upcoming != m_upcoming.end())
            m_upcoming.erase(upcoming);

        SourceEntry* entry = Find(source);

        if (entry == nullptr)
            continue;

        if (!waitsAtStart)
            entry->source->Restart();

        GV_LOG_INFO(kLogCategory, "video switcher: now on %s", entry->source->Describe().c_str());
    }
}

void VideoManager::LineUpUpcoming(const std::vector<model::VideoSource>& sources,
                                  const std::set<std::string>& playing)
{
    std::map<std::string, bool> upcoming;

    for (const auto& source : sources)
    {
        const std::string key = KeyOf(source);
        const auto planned = m_upcoming.find(key);

        if (planned != m_upcoming.end())
        {
            upcoming.insert(*planned);
            continue;
        }

        SourceEntry* entry = Find(source);
        const bool canWait = entry != nullptr && !playing.contains(key);
        const bool isNew = upcoming.emplace(key, canWait).second;

        if (isNew && canWait)
            entry->source->Restart();
    }

    m_upcoming = std::move(upcoming);
}

void VideoManager::PlayOnly(const std::vector<engine::VideoUse>& uses,
                            const std::set<std::string>& playing)
{
    for (auto& [key, entry] : m_sources)
        entry.source->SetActive(playing.contains(key));

    std::map<std::string, const engine::VideoUse*> lastUses;
    for (const auto& use : uses)
        lastUses.insert_or_assign(KeyOf(use.source), &use);

    for (const auto& [key, use] : lastUses)
    {
        SourceEntry* entry = Find(use->source);

        if (entry == nullptr)
            continue;

        entry->source->SetLoop(use->loop);
        const bool isFile = use->source.type == model::VideoSourceType::File;

        if (isFile && use->speed != entry->speed)
        {
            entry->speed = use->speed;
            entry->source->SetPlayback(entry->plays.startSeconds, use->speed);
        }
    }
}

void VideoManager::MeasurePaces(const std::set<std::string>& playing)
{
    const double now = static_cast<double>(profiler::NowNs()) / 1.0e9;

    for (auto& [key, entry] : m_sources)
    {
        const bool wasBehind = entry.pace.IsBehind();
        const double fps = entry.source->FramesPerSecond();
        // A scene still loading has videos that play, but nothing draws their frames yet.
        const bool wasDrawn = playing.contains(key) && entry.updatedFrame + 1 == m_frame;
        entry.pace.Count(wasDrawn, entry.source->FramesShown(), fps, now);
        const bool fellBehind = entry.pace.IsBehind() && !wasBehind;

        if (fellBehind)
            GV_LOG_WARN(kLogCategory, "%s can't keep up: it shows %.0f of its %.0f frames a second",
                        entry.source->Describe().c_str(), entry.pace.ShownFps(), fps);
    }
}

void VideoManager::KeepFramesReady(const engine::VideoNeeds& needs,
                                   const std::set<std::string>& playing)
{
    for (const auto& source : needs.nearby)
    {
        SourceEntry* entry = Find(source);

        if (entry != nullptr && !playing.contains(KeyOf(source)))
            UpdateEntry(*entry);
    }

    for (const auto& [key, waitsAtStart] : m_upcoming)
    {
        const auto entry = m_sources.find(key);

        if (waitsAtStart && entry != m_sources.end())
            UpdateEntry(entry->second);
    }
}

void VideoManager::SetCanvasSize(int width, int height)
{
    if (width == m_canvasWidth && height == m_canvasHeight)
        return;
    m_canvasWidth = width;
    m_canvasHeight = height;
    for (auto& [key, entry] : m_sources)
    {
        if (entry.plays.type == model::VideoSourceType::File)
            entry.source->SetLayout(ToIo(entry.plays.fit), width, height);
    }
}

void VideoManager::OnTrigger(int scene, int item, int liveScene)
{
    const bool inShow = scene >= 0 && scene < static_cast<int>(m_performance.scenes.size());

    if (scene == liveScene || !inShow)
        return;

    const auto& graph = m_performance.scenes[static_cast<size_t>(scene)].graph;
    const auto selection = engine::SelectionForItem(graph, item);

    for (const engine::ShownVideo& video : engine::CompileProgram(graph, selection).videos)
    {
        const model::Node* node = graph.Find(video.node);
        SourceEntry* entry = Find(video.source);

        if (node == nullptr || entry == nullptr)
            continue;

        if (model::ParamsOf<model::VideoSourceParams>(*node).restartOnEnter)
            entry->source->Restart();
    }
}

auto VideoManager::FrameFor(const model::VideoSource& source) -> engine::VideoFrame
{
    GV_ZONE("Video: decode and upload frame");
    SourceEntry* entry = Find(source);
    return entry == nullptr ? engine::VideoFrame{} : UpdateEntry(*entry);
}

auto VideoManager::UpdateEntry(SourceEntry& entry) -> engine::VideoFrame
{
    // Several lanes (live + handover) may share a source: convert once per frame.
    if (entry.updatedFrame != m_frame)
    {
        entry.updatedFrame = m_frame;
        const GLuint texture = entry.source->Update();
        GLsync fence = nullptr;
        if (texture != 0)
        {
            fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            glFlush();
            m_fences.emplace_back(m_frame, fence);
        }
        entry.frame = {texture, fence};
    }
    return entry.frame;
}

auto VideoManager::StateOf(const model::VideoSource& source) const -> std::optional<io::VideoState>
{
    if (const auto* entry = Find(source))
        return entry->source->State();
    return std::nullopt;
}

auto VideoManager::Describe(const model::VideoSource& source) const -> std::string
{
    if (const auto* entry = Find(source))
        return entry->source->Describe();
    return {};
}

auto VideoManager::FramesShown(const model::VideoSource& source) const -> long long
{
    const SourceEntry* entry = Find(source);
    return entry != nullptr ? entry->source->FramesShown() : 0;
}

auto VideoManager::PaceOf(const model::VideoSource& source) const -> const VideoPace*
{
    const SourceEntry* entry = Find(source);
    return entry != nullptr ? &entry->pace : nullptr;
}

auto VideoManager::Find(const model::VideoSource& source) -> SourceEntry*
{
    const std::string key = KeyOf(source);
    auto it = key.empty() ? m_sources.end() : m_sources.find(key);
    return it == m_sources.end() ? nullptr : &it->second;
}

auto VideoManager::Find(const model::VideoSource& source) const -> const SourceEntry*
{
    return const_cast<VideoManager*>(this)->Find(source);
}

} // namespace gv::app
