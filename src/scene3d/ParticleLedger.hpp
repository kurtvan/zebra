#pragma once

// Which particles of one Particles node are alive: when each starts, where and how fast, how long
// it lives, and which slot of the GPU's buffers it's in. Pure (no GL), so tests check it.
// ParticleSystem moves them.

#include "model/Graph.hpp"
#include "scene3d/EmitSurface.hpp"
#include "scene3d/Scene3d.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace gv::scene3d {

/// One particle, laid out as the GPU's buffers keep it.
struct Particle {
    Vec3 position{};
    float age{0.0f}; //!< Seconds since it started.
    Vec3 velocity{};
    float life{0.0f}; //!< Seconds it lives.

    auto operator==(const Particle&) const -> bool = default;
};

/// The `number`th particle of a node, at the moment it starts: always the same for the same
/// settings, seed and `surface`. It starts on the surface, straight out from it; with none, in the
/// settings' shape, upwards. Either way within the settings' spread.
auto StartParticle(const model::ParticlesParams& settings,
                   std::uint64_t number,
                   const EmitSurface* surface = nullptr) -> Particle;

/// The most places one particle tries under a Where field before it isn't started.
constexpr int kMostTriesEach = 64;
/// The most times one Advance reads a Where field, for each Particles node, so a heavy one can't
/// hold up a frame for long.
/// Particles past it aren't started.
constexpr int kMostFieldReads = 20000;

/// StartParticle, at a place `where` lets it: the field's number there, in the scene, is the
/// chance, never at 0 or less and always at 1 or more. A refused place is tried again elsewhere.
/// Each try takes one from `readsLeft`. Nullopt when none passed.
auto StartParticleWhere(const model::ParticlesParams& settings,
                        std::uint64_t number,
                        const EmitSurface* surface,
                        const ParticleField& where,
                        int& readsLeft) -> std::optional<Particle>;

/// What starts in one Advance besides the settings' flow, and where all of them do.
struct Births {
    int burst{0}; //!< This many at once, at the end of it.
    /// Null: in the settings' shape. One with no area: nowhere, so none start.
    const EmitSurface* surface{nullptr};
    const ParticleField* where{nullptr}; //!< Null: anywhere there.
};

/// Neighbouring slots.
struct SlotRun {
    int first{0};
    int count{0};

    auto operator==(const SlotRun&) const -> bool = default;
};

/// Up to two runs, to loop over: fixed, as they're worked out several times a frame.
class SlotRuns
{
public:
    void Add(SlotRun run)
    {
        m_runs[m_count++] = run;
    }
    [[nodiscard]] auto begin() const -> const SlotRun*
    {
        return m_runs.data();
    }
    [[nodiscard]] auto end() const -> const SlotRun*
    {
        return m_runs.data() + m_count;
    }

private:
    std::array<SlotRun, 2> m_runs{};
    size_t m_count{0};
};

/// The slots of particles `begin` up to `end` in a ring of `capacity`: two runs if they wrap.
auto SlotRunsOf(std::uint64_t begin, std::uint64_t end, int capacity) -> SlotRuns;

/// Keeps count of a node's particles. They're counted as they start, and particle n is in slot n
/// modulo the capacity, so those in use are always neighbours: Oldest() up to End(). Some between
/// them may have died.
class ParticleLedger
{
public:
    /// Back to none, as when its scene goes live. The next one started is number 0 again.
    void Reset();

    /// Moves on by `seconds`: starts those `settings` ask for, each at its own moment within them,
    /// then the burst of `births`, and lets go of the dead, and of the oldest past
    /// `settings.mostAtOnce`.
    void Advance(const model::ParticlesParams& settings, double seconds, const Births& births = {});

    [[nodiscard]] auto Oldest() const -> std::uint64_t
    {
        return m_oldest;
    }
    [[nodiscard]] auto End() const -> std::uint64_t
    {
        return m_end;
    }
    /// Those the last Advance started: the last of them up to End(), as they were when they
    /// started.
    [[nodiscard]] auto Started() const -> std::span<const Particle>
    {
        return m_started;
    }
    /// How long before the end of the last Advance each of Started() did, in seconds.
    [[nodiscard]] auto StartedAgo() const -> std::span<const float>
    {
        return m_startedAgo;
    }
    [[nodiscard]] auto Alive() const -> int
    {
        return m_alive;
    }
    /// The last particle a Where field was asked about found no place, so it didn't start.
    [[nodiscard]] auto Refused() const -> bool
    {
        return m_refused;
    }
    /// Slots in the ring: a power of two, at least twice the most at once, so ones that died early
    /// don't push out ones still alive. It only grows, and only for a higher `mostAtOnce`.
    [[nodiscard]] auto Capacity() const -> int
    {
        return static_cast<int>(m_deaths.size());
    }

private:
    void GrowFor(int mostAtOnce);
    void StartNew(const model::ParticlesParams& settings,
                  double seconds,
                  int mostAtOnce,
                  const Births& births);
    /// Passes over `count` that the cap has no room for, and the old ones they'd have replaced.
    void SkipPast(std::uint64_t count, const Births& births);
    /// Starts the next one, `ago` seconds before now, if `births` has a place for it.
    void StartOne(const model::ParticlesParams& settings, const Births& births, double ago);
    /// The next one as it starts, or nullopt if Where refused it.
    auto DrawNext(const model::ParticlesParams& settings, const Births& births)
        -> std::optional<Particle>;
    void DropOldest(int mostAtOnce);
    [[nodiscard]] auto CountAlive() const -> int;
    /// When particle `number` dies, on this ledger's clock.
    [[nodiscard]] auto DeathOf(std::uint64_t number) const -> double;

    double m_now{0.0};  //!< Seconds advanced since Reset.
    double m_owed{0.0}; //!< The part of a particle due since the last one started, 0 to 1.
    std::uint64_t m_oldest{0};
    std::uint64_t m_end{0};
    /// Picks the next one's random numbers: End(), but that a refused one uses up a number too,
    /// else the next would try the same places again.
    std::uint64_t m_number{0};
    int m_readsLeft{0}; //!< Of the Where field, in this Advance.
    bool m_refused{false};
    int m_alive{0};
    std::vector<double> m_deaths; //!< By slot.
    std::vector<Particle> m_started;
    std::vector<float> m_startedAgo;
};

} // namespace gv::scene3d
