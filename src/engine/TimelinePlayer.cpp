#include "engine/TimelinePlayer.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

TimelinePlayer::TimelinePlayer(int sampleRate)
    : m_sampleRate(std::max(1, sampleRate))
{
    Publish(std::make_unique<Program>());
}

TimelinePlayer::~TimelinePlayer() = default; // the device calling Render is closed first

void TimelinePlayer::SetTimeline(const model::Timeline& timeline, model::ClipAudio audio)
{
    auto program = std::make_unique<Program>(*m_current);
    program->timeline = timeline;
    program->audio = std::move(audio);
    Publish(std::move(program));
}

void TimelinePlayer::SetLoop(double start, double end)
{
    auto program = std::make_unique<Program>(*m_current);
    program->loopStart = std::llround(std::max(0.0, start) * m_sampleRate);
    program->loopEnd = std::llround(std::max(0.0, end) * m_sampleRate);
    Publish(std::move(program));
}

auto TimelinePlayer::Loop() const -> std::pair<double, double>
{
    return {static_cast<double>(m_current->loopStart) / m_sampleRate, static_cast<double>(m_current->loopEnd) / m_sampleRate};
}

void TimelinePlayer::Play()
{
    m_playing = true;
}

void TimelinePlayer::Pause()
{
    m_playing = false;
}

auto TimelinePlayer::Playing() const -> bool
{
    return m_playing;
}

void TimelinePlayer::Seek(double seconds)
{
    m_seek = std::llround(std::max(0.0, seconds) * m_sampleRate);
}

auto TimelinePlayer::Frame() const -> int64_t
{
    const int64_t seek = m_seek;
    return seek >= 0 ? seek : m_frame.load();
}

auto TimelinePlayer::Seconds() const -> double
{
    return static_cast<double>(Frame()) / m_sampleRate;
}

auto TimelinePlayer::TakeHeard() -> FrameSpan
{
    FreeRetired();
    const int64_t now = Frame();
    const int64_t from = std::exchange(m_heardUpTo, now);
    if (!m_playing)
        return {now, 0};
    if (now >= from && now - from <= m_sampleRate / 4)
        return {from, now - from};
    const int64_t tick = std::min<int64_t>(now, m_sampleRate / 60); // jumped: just the moment before the playhead
    return {now - tick, tick};
}

void TimelinePlayer::Render(std::span<float> stereo)
{
    m_renders.fetch_add(1); // odd: reading m_program
    const Program& program = *m_program.load();
    if (const int64_t seek = m_seek.exchange(-1); seek >= 0)
        m_frame = seek;
    if (!m_playing)
    {
        std::fill(stereo.begin(), stereo.end(), 0.f);
        m_renders.fetch_add(1);
        return;
    }
    const bool loop = program.loopEnd > program.loopStart;
    int64_t frame = m_frame;
    const size_t frames = stereo.size() / 2;
    for (size_t done = 0; done < frames;)
    {
        int64_t count = static_cast<int64_t>(frames - done);
        if (loop && frame < program.loopEnd)
            count = std::min(count, program.loopEnd - frame);
        model::Mix(program.timeline, m_sampleRate, frame, stereo.subspan(done * 2, static_cast<size_t>(count) * 2), program.audio);
        frame += count;
        done += static_cast<size_t>(count);
        if (loop && frame == program.loopEnd)
            frame = program.loopStart;
    }
    m_frame = frame;
    m_renders.fetch_add(1); // even: done with it
}

void TimelinePlayer::Publish(std::unique_ptr<Program> program)
{
    m_program = program.get();
    // A Render that started before the swap may still read the old program: keep it until that Render ends.
    const uint64_t renders = m_renders;
    if (m_current && renders % 2 == 1)
        m_retired.emplace_back(std::move(m_current), renders);
    m_current = std::move(program);
    FreeRetired();
}

void TimelinePlayer::FreeRetired()
{
    const uint64_t renders = m_renders;
    std::erase_if(m_retired, [&](const auto& retired) { return retired.second != renders; });
}

} // namespace gv::engine
