// The profiler's record of one track's finished zones: a fixed ring that keeps the newest ones.
// One thread writes; any thread may copy it out at any time, without a lock (Profiler.hpp).

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gv::profiler {

/// One finished zone: what ran, and when, in nanoseconds on the profiler's clock.
struct ZoneRecord
{
    const char* name{nullptr};   //!< A string that lives for the whole run (a literal or Intern).
    const char* detail{nullptr}; //!< Optional, e.g. a shader's name; also a lasting string.
    std::uint64_t startNs{0};
    std::uint64_t endNs{0};
    std::uint64_t flowOut{0}; //!< Non-zero: an arrow starts here, to the zone with this flowIn.
    std::uint64_t flowIn{0};  //!< Non-zero: the arrow with this id ends here.
};

/// The newest `capacity` zones of one track. When full, a new zone replaces the oldest.
class ZoneRing
{
public:
    explicit ZoneRing(size_t capacity)
        : m_slots(capacity)
    {
    }

    /// Adds a finished zone. Only the track's one writer calls this.
    void Push(const ZoneRecord& zone)
    {
        const std::uint64_t written = m_written.load(std::memory_order_relaxed);
        m_slots[written % m_slots.size()] = zone;
        m_written.store(written + 1, std::memory_order_release);
    }

    /// The newest zones the ring holds (up to capacity - 1), oldest first. Safe while the writer
    /// keeps writing: the slot it may be filling, and any it overwrote during the copy, are left
    /// out.
    auto Copy() const -> std::vector<ZoneRecord>
    {
        const std::uint64_t capacity = m_slots.size();
        const std::uint64_t before = m_written.load(std::memory_order_acquire);
        const std::uint64_t first = before > capacity ? before - capacity : 0;

        std::vector<ZoneRecord> zones;
        zones.reserve(before - first);
        for (std::uint64_t i = first; i < before; ++i)
            zones.push_back(m_slots[i % capacity]);

        std::atomic_thread_fence(std::memory_order_acquire);
        const std::uint64_t after = m_written.load(std::memory_order_relaxed);
        const std::uint64_t safeFrom = after + 1 > capacity ? after + 1 - capacity : 0;
        const std::uint64_t overwritten = safeFrom > first ? safeFrom - first : 0;

        const auto dropped =
            static_cast<std::ptrdiff_t>(std::min<std::uint64_t>(overwritten, zones.size()));
        zones.erase(zones.begin(), zones.begin() + dropped);
        return zones;
    }

    /// How many zones were ever pushed (also those since replaced).
    auto Written() const -> std::uint64_t
    {
        return m_written.load(std::memory_order_acquire);
    }

    auto Capacity() const -> size_t
    {
        return m_slots.size();
    }

private:
    std::vector<ZoneRecord> m_slots;
    std::atomic<std::uint64_t> m_written{0};
};

} // namespace gv::profiler
