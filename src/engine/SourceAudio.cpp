#include "engine/SourceAudio.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

void SourceAudio::Begin(std::span<const float> live, int sampleRate, const TrackAudio* tracks)
{
    m_live = live;
    m_sampleRate = std::max(1, sampleRate);
    m_tracks = tracks;
    m_mixed.clear();
}

auto SourceAudio::For(const model::AudioInParams& params) -> std::span<const float>
{
    if (params.source == model::AudioSource::Live)
        return m_live;
    const auto& track = Track(params.track);
    if (params.source == model::AudioSource::Track)
        return track;
    auto [it, added] = m_mixed.try_emplace("both:" + params.track);
    if (added)
    {
        it->second.assign(std::max(m_live.size(), track.size()), 0.f);
        for (size_t i = 0; i < m_live.size(); ++i)
            it->second[i] += m_live[i];
        for (size_t i = 0; i < track.size(); ++i)
            it->second[i] += track[i];
    }
    return it->second;
}

auto SourceAudio::Track(const std::string& id) -> const std::vector<float>&
{
    auto [it, added] = m_mixed.try_emplace("track:" + id);
    std::vector<float>& out = it->second;
    if (!added)
        return out;
    if (!TracksPlaying())
    {
        out.assign(m_live.size(), 0.f); // stopped: a tick of silence, so what follows it falls back
        return out;
    }
    const FrameSpan heard = m_tracks->heard;
    std::vector<float> mixed(static_cast<size_t>(heard.count) * 2);
    model::Mix(*m_tracks->timeline, m_tracks->sampleRate, heard.first, mixed, m_tracks->audio, id);
    if (m_tracks->sampleRate == m_sampleRate)
    {
        out = std::move(mixed);
        return out;
    }
    // The input runs at another rate: stretch the tick's frames to it (linear interpolation is plenty for
    // following levels and bands).
    const double step = static_cast<double>(m_tracks->sampleRate) / m_sampleRate;
    const auto frames = static_cast<size_t>(std::llround(static_cast<double>(heard.count) / step));
    out.resize(frames * 2);
    for (size_t f = 0; f < frames; ++f)
    {
        const double at = static_cast<double>(f) * step;
        const auto a = std::min(static_cast<size_t>(at), static_cast<size_t>(heard.count) - 1);
        const size_t b = std::min(a + 1, static_cast<size_t>(heard.count) - 1);
        const auto t = static_cast<float>(at - static_cast<double>(a));
        for (size_t c = 0; c < 2; ++c)
            out[f * 2 + c] = mixed[a * 2 + c] + (mixed[b * 2 + c] - mixed[a * 2 + c]) * t;
    }
    return out;
}

} // namespace gv::engine
