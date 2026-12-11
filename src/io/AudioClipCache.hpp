#pragma once

#include "io/AudioFile.hpp"
#include "model/Timeline.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace gv::io {

/// The timeline's audio files, decoded on a background thread and kept, one copy per file, at one sample rate.
///
/// Decoded audio is never changed or freed while the cache lives, so spans from Lookup() stay valid as long as
/// the cache does. A cache serves one rate: for another, make another cache.
class AudioClipCache
{
public:
    using Decoder = std::function<DecodedAudio(const std::filesystem::path&, int sampleRate)>;

    /// `decode` is replaceable for tests.
    explicit AudioClipCache(int sampleRate, Decoder decode = DecodeAudioFile);
    ~AudioClipCache();

    AudioClipCache(const AudioClipCache&) = delete;
    auto operator=(const AudioClipCache&) -> AudioClipCache& = delete;

    /// Queues `file` for decoding, unless it's decoded, queued or has failed already.
    void Request(const std::filesystem::path& file);

    /// Requests every clip's file on the timeline (call after the show opens or changes).
    void Request(const model::Timeline& timeline);

    enum class State
    {
        Unknown,  //!< Never requested.
        Decoding, //!< Queued or being decoded.
        Ready,
        Failed, //!< See Error().
    };
    auto StateOf(const std::filesystem::path& file) const -> State;

    /// Why `file` couldn't be decoded, in plain words; empty unless it failed.
    auto Error(const std::filesystem::path& file) const -> std::string;

    /// The decoded audio of `file` (interleaved stereo at SampleRate()), or empty while it isn't ready.
    auto Audio(const std::filesystem::path& file) const -> std::span<const float>;

    /// A lookup for model::Mix, reading this cache. Valid while the cache lives.
    auto Lookup() const -> model::ClipAudio;

    /// Like Lookup(), but it never waits for a lock or allocates, so the audio thread can mix with it. It reads
    /// a snapshot of the files decoded so far, replaced (never changed) as each one is ready.
    auto LockFreeLookup() const -> model::ClipAudio;

    /// Blocks until everything requested so far is decoded or has failed (renders and tests).
    void WaitUntilIdle();

    auto SampleRate() const -> int
    {
        return m_sampleRate;
    }

private:
    struct Entry
    {
        State state{State::Decoding};
        std::vector<float> audio; //!< Set once, before state becomes Ready; map nodes never move.
        std::string error;
    };

    void Run();
    auto DecodeClip(const std::filesystem::path& file) -> DecodedAudio;
    /// Keeps a decoded clip, under the lock.
    void StoreDecoded(const std::filesystem::path& file, DecodedAudio decoded);
    /// Publishes a snapshot of every Ready file. Call with m_mutex held.
    void PublishSnapshot();

    /// Decoded files by path, for LockFreeLookup. Old snapshots are kept while the cache lives, since the audio
    /// thread may still be reading one (a few small maps: one per file decoded).
    using Snapshot = std::map<std::string, std::span<const float>, std::less<>>;
    std::vector<std::unique_ptr<const Snapshot>> m_snapshots;
    std::atomic<const Snapshot*> m_snapshot{nullptr};

    const int m_sampleRate;
    const Decoder m_decode;
    mutable std::mutex m_mutex;
    std::condition_variable m_changed;
    std::map<std::filesystem::path, Entry> m_entries;
    std::deque<std::filesystem::path> m_queue;
    bool m_busy{false}; //!< The worker is decoding a file taken off the queue.
    bool m_stop{false};
    std::thread m_worker; //!< Last: starts after everything it uses.
};

} // namespace gv::io
