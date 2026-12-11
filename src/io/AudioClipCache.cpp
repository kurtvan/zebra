#include "io/AudioClipCache.hpp"

#include "common/Profiler.hpp"

namespace gv::io {

AudioClipCache::AudioClipCache(int sampleRate, Decoder decode)
    : m_sampleRate(sampleRate)
    , m_decode(std::move(decode))
    , m_worker([this] { Run(); })
{
}

AudioClipCache::~AudioClipCache()
{
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_changed.notify_all();
    m_worker.join();
}

void AudioClipCache::Request(const std::filesystem::path& file)
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_entries.try_emplace(file).second)
            return;
        m_queue.push_back(file);
    }
    m_changed.notify_all();
}

void AudioClipCache::Request(const model::Timeline& timeline)
{
    for (const auto& track : timeline.tracks)
    {
        for (const auto& clip : track.clips)
        {
            if (!clip.path.empty())
                Request(clip.path);
        }
    }
}

auto AudioClipCache::StateOf(const std::filesystem::path& file) const -> State
{
    std::lock_guard lock(m_mutex);
    const auto it = m_entries.find(file);
    return it == m_entries.end() ? State::Unknown : it->second.state;
}

auto AudioClipCache::Error(const std::filesystem::path& file) const -> std::string
{
    std::lock_guard lock(m_mutex);
    const auto it = m_entries.find(file);
    return it == m_entries.end() ? std::string{} : it->second.error;
}

auto AudioClipCache::Audio(const std::filesystem::path& file) const -> std::span<const float>
{
    std::lock_guard lock(m_mutex);
    const auto it = m_entries.find(file);
    if (it == m_entries.end() || it->second.state != State::Ready)
        return {};
    return it->second.audio;
}

auto AudioClipCache::Lookup() const -> model::ClipAudio
{
    return [this](const std::filesystem::path& file) { return Audio(file); };
}

auto AudioClipCache::LockFreeLookup() const -> model::ClipAudio
{
    return [this](const std::filesystem::path& file) -> std::span<const float> {
        const Snapshot* snapshot = m_snapshot.load(std::memory_order_acquire);
        if (snapshot == nullptr)
            return {};
        const auto it = snapshot->find(file.native());
        return it == snapshot->end() ? std::span<const float>{} : it->second;
    };
}

void AudioClipCache::PublishSnapshot()
{
    auto snapshot = std::make_unique<Snapshot>();
    for (const auto& [path, entry] : m_entries)
    {
        if (entry.state == State::Ready)
            snapshot->emplace(path.native(), entry.audio);
    }
    m_snapshot.store(snapshot.get(), std::memory_order_release);
    m_snapshots.push_back(std::move(snapshot));
}

void AudioClipCache::WaitUntilIdle()
{
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [this] { return m_queue.empty() && !m_busy; });
}

void AudioClipCache::Run()
{
    profiler::NameThisThread("Clip decoder");
    std::unique_lock lock(m_mutex);

    for (;;)
    {
        m_changed.wait(lock, [this] { return m_stop || !m_queue.empty(); });
        if (m_stop)
            return;

        const std::filesystem::path file = m_queue.front();
        m_queue.pop_front();
        m_busy = true;

        lock.unlock();
        DecodedAudio decoded = DecodeClip(file);
        lock.lock();

        StoreDecoded(file, std::move(decoded));
        m_busy = false;
        m_changed.notify_all();
    }
}

auto AudioClipCache::DecodeClip(const std::filesystem::path& file) -> DecodedAudio
{
    profiler::Zone zone("Clip decoder: decode a file");
    zone.Describe(file.filename().string());
    return m_decode(file, m_sampleRate);
}

void AudioClipCache::StoreDecoded(const std::filesystem::path& file, DecodedAudio decoded)
{
    auto& entry = m_entries[file];
    entry.audio = std::move(decoded.stereo);
    entry.error = std::move(decoded.error);
    entry.state = entry.error.empty() ? State::Ready : State::Failed;

    if (entry.state == State::Ready)
        PublishSnapshot();
}

} // namespace gv::io
