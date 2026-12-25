// Which of a Particles node's particles are alive, and how each starts (ParticleLedger.hpp).

#include "scene3d/ParticleLedger.hpp"

#include "field/FieldNoise.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

constexpr int kFewestSlots = 1024;
/// A particle this close to due starts now: seconds summed frame by frame land a hair early or
/// late.
constexpr double kDueTolerance = 1e-6;

/// One particle's random numbers, the same for the same seed and number on every computer.
class Randomness
{
public:
    Randomness(float seed, std::uint64_t number)
    {
        const auto low = static_cast<std::uint32_t>(number);
        const auto high = static_cast<std::uint32_t>(number >> 32);
        const auto which = static_cast<std::uint32_t>(std::lround(std::max(seed, 0.0f)));
        m_bits = field::HashBits(low ^ field::HashBits(high ^ field::HashBits(which)));
    }

    /// The next one, from 0 up to 1.
    auto Next() -> float
    {
        m_bits = field::HashBits(m_bits + 0x9e3779b9u);
        return static_cast<float>(m_bits >> 8) * 0x1p-24f;
    }

private:
    std::uint32_t m_bits{0};
};

/// A direction at most `spread` degrees from straight up, every one as likely.
auto DirectionWithin(float spread, Randomness& random) -> Vec3
{
    const float widest = std::cos(spread * std::numbers::pi_v<float> / 180.0f);
    const float up = 1.0f + (widest - 1.0f) * random.Next();
    const float round = 2.0f * std::numbers::pi_v<float> * random.Next();
    const float level = std::sqrt(std::max(0.0f, 1.0f - up * up));

    return {level * std::cos(round), up, level * std::sin(round)};
}

/// A place inside `shape`, every one as likely: each axis -0.5 to 0.5.
auto PlaceInside(model::EmitShape shape, Randomness& random) -> Vec3
{
    if (shape == model::EmitShape::Point)
        return {};

    if (shape == model::EmitShape::Box)
    {
        const float x = random.Next() - 0.5f;
        const float y = random.Next() - 0.5f;
        return {x, y, random.Next() - 0.5f};
    }

    const Vec3 way = DirectionWithin(180.0f, random);
    const float radius = 0.5f * std::cbrt(random.Next());
    return {way[0] * radius, way[1] * radius, way[2] * radius};
}

/// A place in the settings' starting shape, facing up.
auto PlaceInShape(const model::ParticlesParams& settings, Randomness& random) -> SurfacePoint
{
    const Vec3 place = PlaceInside(settings.shape, random);
    return {{settings.x + place[0] * settings.sizeX, settings.y + place[1] * settings.sizeY,
             settings.z + place[2] * settings.sizeZ}};
}

/// A place on `surface`, every one as likely.
auto PlaceOn(const EmitSurface& surface, Randomness& random) -> SurfacePoint
{
    SurfacePick pick;
    pick.triangle = random.Next();
    pick.across = random.Next();
    pick.along = random.Next();
    return surface.PointAt(pick);
}

/// `way`, given around straight up, turned to lie the same way around `normal`.
auto TurnUpTo(Vec3 normal, Vec3 way) -> Vec3
{
    // Two directions square to the normal and to each other, exact for any normal (Duff and
    // others, "Building an Orthonormal Basis, Revisited", 2017).
    const auto [x, y, z] = normal;
    const float sign = y < 0.0f ? -1.0f : 1.0f;
    const float share = -1.0f / (sign + y);
    const Vec3 right{1.0f + sign * x * x * share, -sign * x, sign * x * z * share};
    const Vec3 back{x * z * share, -z, sign + z * z * share};

    Vec3 turned{};
    for (size_t axis = 0; axis < 3; ++axis)
        turned[axis] = right[axis] * way[0] + normal[axis] * way[1] + back[axis] * way[2];
    return turned;
}

} // namespace

auto StartParticle(const model::ParticlesParams& settings,
                   std::uint64_t number,
                   const EmitSurface* surface) -> Particle
{
    Randomness random(settings.seed, number);
    const SurfacePoint place =
        surface != nullptr ? PlaceOn(*surface, random) : PlaceInShape(settings, random);
    const Vec3 way = TurnUpTo(place.normal, DirectionWithin(settings.spread, random));
    const float shorter = settings.lifeVariation * random.Next();

    Particle particle;
    particle.position = place.position;
    particle.velocity = {way[0] * settings.speed, way[1] * settings.speed, way[2] * settings.speed};
    particle.life = settings.life * (1.0f - shorter);
    return particle;
}

auto SlotRunsOf(std::uint64_t begin, std::uint64_t end, int capacity) -> SlotRuns
{
    SlotRuns runs;
    if (begin >= end || capacity <= 0)
        return runs;

    const auto slots = static_cast<std::uint64_t>(capacity);
    const auto count = static_cast<int>(std::min(end - begin, slots));
    const auto first = static_cast<int>(begin % slots);
    const int beforeWrap = std::min(count, capacity - first);

    runs.Add({first, beforeWrap});

    if (beforeWrap < count)
        runs.Add({0, count - beforeWrap});

    return runs;
}

void ParticleLedger::Reset()
{
    m_now = 0.0;
    m_owed = 0.0;
    m_oldest = 0;
    m_end = 0;
    m_alive = 0;
    m_started.clear();
    m_startedAgo.clear();
}

void ParticleLedger::Advance(const model::ParticlesParams& settings,
                             double seconds,
                             const Births& births)
{
    const int most =
        std::clamp(static_cast<int>(std::lround(settings.mostAtOnce)), 1, model::kMostParticles);

    m_now += std::max(seconds, 0.0);
    GrowFor(most);
    StartNew(settings, std::max(seconds, 0.0), most, births);
    DropOldest(most);
}

void ParticleLedger::GrowFor(int mostAtOnce)
{
    const auto wanted =
        std::bit_ceil(static_cast<unsigned>(std::max(2 * mostAtOnce, kFewestSlots)));

    if (wanted <= m_deaths.size())
        return;

    std::vector<double> grown(wanted, 0.0);
    for (std::uint64_t number = m_oldest; number < m_end; ++number)
        grown[number % wanted] = DeathOf(number);

    m_deaths = std::move(grown);
}

void ParticleLedger::StartNew(const model::ParticlesParams& settings,
                              double seconds,
                              int mostAtOnce,
                              const Births& births)
{
    m_started.clear();
    m_startedAgo.clear();

    const double flow = std::max(static_cast<double>(settings.flow), 0.0);
    const double due = m_owed + flow * seconds;
    const double flowing = std::floor(due + kDueTolerance);
    const double owedBefore = m_owed;
    m_owed = due - flowing;

    const bool nowhereToStart = births.surface != nullptr && births.surface->Area() <= 0.0;
    if (nowhereToStart)
        return;

    // After a long gap, or in a burst past the cap, only those the cap has room for: the earlier
    // ones would have made way by now.
    const int burst = std::max(births.burst, 0);
    const double skipped = std::max(flowing + burst - mostAtOnce, 0.0);
    m_end += static_cast<std::uint64_t>(skipped);
    if (skipped > 0.0)
        m_oldest = m_end;

    for (double nth = skipped + 1.0; nth <= flowing; nth += 1.0)
    {
        // The nth came due once nth particles' worth of time had passed since the last one before.
        StartOne(settings, births.surface, std::max(seconds - (nth - owedBefore) / flow, 0.0));
    }

    for (int nth = 0; nth < std::min(burst, mostAtOnce); ++nth)
        StartOne(settings, births.surface, 0.0);
}

void ParticleLedger::StartOne(const model::ParticlesParams& settings,
                              const EmitSurface* surface,
                              double ago)
{
    const Particle particle = StartParticle(settings, m_end, surface);

    m_deaths[m_end % m_deaths.size()] = m_now - ago + static_cast<double>(particle.life);
    m_started.push_back(particle);
    m_startedAgo.push_back(static_cast<float>(ago));
    ++m_end;
}

void ParticleLedger::DropOldest(int mostAtOnce)
{
    const std::uint64_t slots = m_deaths.size();
    if (m_end - m_oldest > slots)
        m_oldest = m_end - slots;

    m_alive = CountAlive();

    while (m_oldest < m_end)
    {
        const bool alive = DeathOf(m_oldest) > m_now;
        if (alive && m_alive <= mostAtOnce)
            return;

        m_alive -= alive ? 1 : 0;
        ++m_oldest;
    }
}

auto ParticleLedger::CountAlive() const -> int
{
    std::ptrdiff_t alive = 0;

    for (const SlotRun& run : SlotRunsOf(m_oldest, m_end, Capacity()))
    {
        const auto first = m_deaths.begin() + run.first;
        alive +=
            std::count_if(first, first + run.count, [this](double death) { return death > m_now; });
    }

    return static_cast<int>(alive);
}

auto ParticleLedger::DeathOf(std::uint64_t number) const -> double
{
    return m_deaths[number % m_deaths.size()];
}

} // namespace gv::scene3d
