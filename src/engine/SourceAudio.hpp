#pragma once

// What each Audio In hears in one tick, by its source: the live input, the timeline's tracks (one, or the mix of
// all) or both summed. Pure (no device), so tests feed it made-up tones.

#include "engine/TimelinePlayer.hpp"
#include "model/Graph.hpp"
#include "model/Timeline.hpp"

#include <map>
#include <span>
#include <string>
#include <vector>

namespace gv::engine {

/// The timeline's part of a tick.
struct TrackAudio
{
    const model::Timeline* timeline{nullptr}; //!< Null: no timeline, so track sources are silent.
    model::ClipAudio audio;                   //!< The clips' decoded audio, at `sampleRate`.
    int sampleRate{48000};
    FrameSpan heard; //!< The timeline frames heard this tick (TimelinePlayer::TakeHeard); none while stopped.
};

class SourceAudio
{
public:
    /// Starts a tick: `live` is the input's samples (interleaved stereo at `sampleRate`), `tracks` the timeline's
    /// part (may be null). Both must outlive the tick's For calls.
    void Begin(std::span<const float> live, int sampleRate, const TrackAudio* tracks);

    /// What an Audio In set to `params` hears this tick. While the timeline is stopped its part is a tick of
    /// silence, as long as the live input's. Valid until the next Begin.
    auto For(const model::AudioInParams& params) -> std::span<const float>;

    /// Whether the timeline is heard this tick.
    auto TracksPlaying() const -> bool
    {
        return m_tracks != nullptr && m_tracks->timeline != nullptr && m_tracks->heard.count > 0;
    }

private:
    /// Track `id`'s audio (empty: the mix of all) over this tick, at the live input's rate.
    auto Track(const std::string& id) -> const std::vector<float>&;

    std::span<const float> m_live;
    int m_sampleRate{48000};
    const TrackAudio* m_tracks{nullptr};
    std::map<std::string, std::vector<float>> m_mixed; //!< This tick's, by "track:<id>" or "both:<id>".
};

} // namespace gv::engine
