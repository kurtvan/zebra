#pragma once

#include "app/VideoPace.hpp"
#include "common/metrics/Metrics.hpp"
#include "engine/Engine.hpp"
#include "io/VideoSource.hpp"
#include "model/Performance.hpp"

#include <deque>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

namespace gv::app {

/// Owns the performance's video sources and gives the engine their frames.
///
/// There is one source per video file with a given start and fit, and per Syphon server, shared by every scene
/// and node using it: a video that's already playing carries on from the same place unless something restarts
/// it, at the speed of the scene on screen (the live one, when two are). The engine
/// decides what plays (engine::VideoNeeds): the videos on screen play, the rest pause where they are; the
/// live scene's next videos (its video switchers') wait paused at their start points, so the change is a clean
/// cut. Main thread only, with the editor's GL context current (the sources convert frames on it; lanes see
/// the textures through the share group).
///
/// Live, file videos play on AVPlayer. A render makes its own VideoManager whose files are stepped sources
/// (io::CreateSteppedVideoSource), so the same rules play them frame-exactly on the render's clock.
class VideoManager final : public engine::VideoProvider
{
public:
    /// Opens a video file as a source.
    using OpenFile = std::function<std::unique_ptr<io::VideoSource>(const std::filesystem::path&)>;

    explicit VideoManager(OpenFile openFile = io::CreateFileVideoSource)
        : m_openFile(std::move(openFile))
    {
    }
    ~VideoManager() override;

    VideoManager(const VideoManager&) = delete;
    auto operator=(const VideoManager&) -> VideoManager& = delete;

    /// Creates sources for every video file (one per start and fit the video source nodes play it with) and
    /// every Syphon server a node uses, keeping sources that are still in use and releasing the rest. A
    /// source whose node's start or fit changed is kept too, jumping to the new start. Also used after edits.
    /// Videos inside groups play too.
    void Load(const model::Performance& performance);

    /// The output canvas size, which file videos are fitted to. Cheap when unchanged; call every frame.
    void SetCanvasSize(int width, int height);

    /// Called just before scene `scene` is triggered at preset entry `item`: restarts each video it
    /// starts with whose Video node asks for that.
    void OnTrigger(int scene, int item, int liveScene) override;

    // engine::VideoProvider
    void BeginFrame(const engine::VideoNeeds& needs) override;
    auto FrameFor(const model::VideoSource& source) -> engine::VideoFrame override;

    /// A video source's playback and description, for the scene list and the canvas. Nullopt / empty if
    /// there's no such source (no video chosen).
    auto StateOf(const model::VideoSource& source) const -> std::optional<io::VideoState>;
    auto Describe(const model::VideoSource& source) const -> std::string;
    auto FramesShown(const model::VideoSource& source) const -> long long;
    /// How `source` keeps up while it's drawn; null if there's no such source.
    auto PaceOf(const model::VideoSource& source) const -> const VideoPace*;

private:
    /// Load, for a performance with no groups (model::FlattenScenes).
    void LoadSources(const model::Performance& performance);

    struct SourceEntry
    {
        std::unique_ptr<io::VideoSource> source;
        long long updatedFrame{-1};
        engine::VideoFrame frame;
        model::VideoSource plays; //!< File sources: the video, start and fit.
        double speed{1.0};
        VideoPace pace;
        bool isLost{false}; //!< Its file went away after it was opened.
    };

    /// A video that a show's nodes play.
    struct WantedVideo {
        model::VideoSource source;
        bool isMissing{false}; //!< Its file isn't there: it isn't opened.
    };

    /// The videos of `performance`, each start and fit of a file once.
    static auto VideosOf(const model::Performance& performance) -> std::vector<WantedVideo>;
    /// Moves the source that plays `video` from `before` to m_sources, if it can play on.
    void KeepSource(const WantedVideo& video, std::map<std::string, SourceEntry>& before);
    /// Adds a source for `video`: one of `before` that plays the same file, else a new one.
    void AddSource(const WantedVideo& video, std::map<std::string, SourceEntry>& before);
    /// The player of `video`'s file: the one in `before` if it can play on, else a new one. Without
    /// a source if the file is missing.
    auto PlayerOf(const WantedVideo& video, std::map<std::string, SourceEntry>& before)
        -> SourceEntry;

    /// "file:<path>\n<start>\n<fit>" for a video file, "syphon:<app>\n<server>"; empty for a file source with no video.
    static auto KeyOf(const model::VideoSource& source) -> std::string;
    auto Find(const model::VideoSource& source) -> SourceEntry*;
    auto Find(const model::VideoSource& source) const -> const SourceEntry*;
    auto UpdateEntry(SourceEntry& entry) -> engine::VideoFrame;
    void Clear();
    void DropOldFences();
    /// Those a switcher moved on to play from their start points. One waiting there is ready; any
    /// other jumps there now.
    void PlaySwitchedTo(const std::vector<model::VideoSource>& sources);
    /// Those a switcher moves on to next wait at their start points, unless they're `playing`.
    void LineUpUpcoming(const std::vector<model::VideoSource>& sources,
                        const std::set<std::string>& playing);
    /// Only the videos on screen play, so any other keeps its place for the next scene that uses
    /// it. A shared one loops or not, and is as fast, as the last of `uses` says.
    void PlayOnly(const std::vector<engine::VideoUse>& uses, const std::set<std::string>& playing);
    /// Notes, and logs once, which of those `playing` fall behind.
    void MeasurePaces(const std::set<std::string>& playing);
    /// The videos of the scenes around the live one, and its next ones, stay paused but keep their
    /// current frame converted, so a cut to them shows video straight away.
    void KeepFramesReady(const engine::VideoNeeds& needs, const std::set<std::string>& playing);

    OpenFile m_openFile;
    model::Performance m_performance;
    std::map<std::string, SourceEntry> m_sources;
    metrics::Gauge m_sourcesGauge{"video sources", metrics::GaugeKind::CacheSize};
    /// The live scene's next videos, by key: whether each waits at its start point (it doesn't when
    /// it was on screen as it was planned).
    std::map<std::string, bool> m_upcoming;
    long long m_frame{0};
    int m_canvasWidth{0};
    int m_canvasHeight{0};
    std::deque<std::pair<long long, GLsync>> m_fences;
};

} // namespace gv::app
