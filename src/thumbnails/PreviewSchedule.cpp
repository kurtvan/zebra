// When each node preview is redrawn (PreviewSchedule.hpp): staleness, live frames and turns in a
// budget.

#include "thumbnails/PreviewSchedule.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace gv::thumbnails {

namespace {

constexpr double kNotDue = std::numeric_limits<double>::infinity();
/// A live preview is due a little early, so frame-to-frame jitter doesn't skip a whole editor
/// frame.
constexpr double kLiveSlack = 0.9;
constexpr double kRounding = 1e-6; //!< Seconds that sums of frame times may be short by.

/// The first tick of a shared kMovedInterval clock after `drawnAt`. Previews moved by Number wires
/// come due on the same ticks, so they're drawn together, in one batch, not one per frame.
auto NextMovedTick(double drawnAt) -> double
{
    const double interval = PreviewSchedule::kMovedInterval;
    const double ticksSoFar = std::floor(drawnAt / interval + kRounding);
    return (ticksSoFar + 1.0) * interval;
}

} // namespace

void PreviewSchedule::SetWanted(const std::vector<PreviewWant>& wants, double now)
{
    std::map<std::string, Entry> entries;
    for (const auto& want : wants)
    {
        auto known = m_entries.find(want.key);
        const bool isNew = known == m_entries.end();
        Entry entry = isNew ? Entry{.staleSince = now} : known->second;
        entry.mode = want.mode;
        entry.refreshSeconds = want.refreshSeconds;
        entries[want.key] = entry;
    }
    m_entries = std::move(entries);
}

void PreviewSchedule::MarkStale(Entry& entry, double now)
{
    const bool wasStale = entry.edited || entry.moved;
    if (!wasStale)
        entry.staleSince = now;
}

void PreviewSchedule::MarkEdited(const std::string& key, double now)
{
    auto found = m_entries.find(key);
    if (found == m_entries.end())
        return;

    MarkStale(found->second, now);
    found->second.edited = true;
}

void PreviewSchedule::MarkMoved(const std::string& key, double now)
{
    auto found = m_entries.find(key);
    if (found == m_entries.end())
        return;

    MarkStale(found->second, now);
    found->second.moved = true;
}

auto PreviewSchedule::DueSince(const Entry& entry, double now) -> double
{
    // An edit, or a live frame, waits only for the live frame rate: a slider dragged every frame
    // redraws at 15 fps, not at the editor's.
    const double liveTurn = entry.drawnAt + kLiveInterval * kLiveSlack;
    if (entry.edited)
    {
        const double editTurn = std::max(entry.staleSince, liveTurn);
        return editTurn <= now ? editTurn : kNotDue;
    }

    if (entry.mode == PreviewMode::Live)
        return liveTurn <= now ? liveTurn : kNotDue;

    const bool neverDrawn = entry.drawnAt == kNever;
    const double movedTick = neverDrawn ? kNever : NextMovedTick(entry.drawnAt);
    const double movedTurn = std::max(entry.staleSince, movedTick);
    const bool movedAndDue = entry.moved && movedTurn <= now + kRounding;
    if (movedAndDue)
        return movedTurn;

    const double refreshTurn = entry.drawnAt + entry.refreshSeconds;
    return refreshTurn <= now ? refreshTurn : kNotDue;
}

auto PreviewSchedule::TakeTurns(double now, double budgetMs) -> std::vector<std::string>
{
    // Live first, then whoever has waited longest; the key breaks ties so turns are stable.
    using Turn = std::tuple<bool, double, std::string>;
    std::vector<Turn> due;
    for (const auto& [key, entry] : m_entries)
    {
        const double since = DueSince(entry, now);
        const bool isDue = since < kNotDue;
        if (isDue)
            due.emplace_back(entry.mode != PreviewMode::Live, since, key);
    }
    std::ranges::sort(due);

    std::vector<std::string> turns;
    double spentMs = 0.0;
    for (const auto& [still, since, key] : due)
    {
        Entry& entry = m_entries.at(key);
        const bool overBudget = !turns.empty() && spentMs + entry.costMs > budgetMs;
        if (overBudget)
            break;

        spentMs += entry.costMs;
        entry.edited = false;
        entry.moved = false;
        entry.drawnAt = now;
        turns.push_back(key);
    }
    return turns;
}

void PreviewSchedule::RecordCost(const std::string& key, double ms)
{
    auto found = m_entries.find(key);
    if (found == m_entries.end())
        return;

    Entry& entry = found->second;
    const double measuredMs = std::max(ms, 0.0);
    const double risenMs = entry.costMs + kCostRise * (measuredMs - entry.costMs);

    entry.costMs = entry.measured ? std::min(measuredMs, risenMs) : measuredMs;
    entry.measured = true;
}

auto PreviewSchedule::CostOf(const std::string& key) const -> double
{
    auto found = m_entries.find(key);
    if (found == m_entries.end())
        return kFirstCostMs;

    return found->second.costMs;
}

} // namespace gv::thumbnails
