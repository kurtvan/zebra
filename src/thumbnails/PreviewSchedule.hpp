#pragma once

// When each node preview on the canvas is redrawn: a still by default, live at 15 fps while
// hovered, redrawn after an edit upstream, and at most a few times a second while a Number wire
// moves a setting. Stills take turns within a GPU time budget per frame. Pure, so it can be tested
// without GL; every kind of preview (fields, pictures, numbers, 3D objects) shares it and only adds
// how its kind is drawn.

#include <limits>
#include <map>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// How a preview runs now.
enum class PreviewMode
{
    Still, //!< One frame, redrawn when what it shows changes.
    Live,  //!< Redrawn kLiveInterval apart (the pointer is over its node).
};

/// A preview the canvas shows this frame: its key (scene and node) and how it runs.
struct PreviewWant {
    std::string key;
    PreviewMode mode{PreviewMode::Still};
    /// A still is redrawn at least this often, in seconds: what it shows moves by itself.
    double refreshSeconds{std::numeric_limits<double>::infinity()};
};

/// Still or live: live while the pointer is over the node.
inline auto PreviewModeFor(bool hovered) -> PreviewMode
{
    return hovered ? PreviewMode::Live : PreviewMode::Still;
}

/// Which previews to redraw, frame by frame.
class PreviewSchedule
{
public:
    /// Seconds between a live preview's frames.
    static constexpr double kLiveInterval = 1.0 / 15.0;
    /// Seconds between a still's redraws while a Number wire moves it.
    static constexpr double kMovedInterval = 0.25;
    /// A preview's guessed cost until it's measured, in ms.
    static constexpr double kFirstCostMs = 1.0;

    /// The previews shown this frame. A new one is drawn at its first turn; one no longer listed is
    /// forgotten.
    void SetWanted(const std::vector<PreviewWant>& wants, double now);
    /// Something upstream of `key` was edited: redraw it at its next turn, at most kLiveInterval
    /// after its last drawing.
    void MarkEdited(const std::string& key, double now);
    /// A Number wire moved one of the settings `key` shows: redraw it at the next tick of a
    /// kMovedInterval clock shared by every preview, so moved previews are drawn together.
    void MarkMoved(const std::string& key, double now);
    /// The previews to draw now, within `budgetMs` of their measured costs, longest waiting first
    /// (a live one before any still). At least one is drawn when any is due, so a costly preview
    /// isn't starved.
    auto TakeTurns(double now, double budgetMs) -> std::vector<std::string>;
    /// The share of a rise in a preview's measured cost that its estimate takes.
    static constexpr double kCostRise = 0.2;

    /// How long `key`'s last drawing took on the GPU, in ms. A drawing's GPU time also counts
    /// the lanes' and editor's work the GPU slotted in between, so the estimate takes a cheaper
    /// drawing at once and a dearer one only a fifth of the way: it stays near the preview's own
    /// cost, so previews due together fit the budget together.
    void RecordCost(const std::string& key, double ms);
    /// `key`'s estimated cost in ms (RecordCost), or kFirstCostMs before it's measured.
    [[nodiscard]] auto CostOf(const std::string& key) const -> double;

    [[nodiscard]] auto Wants(const std::string& key) const -> bool
    {
        return m_entries.contains(key);
    }

private:
    static constexpr double kNever = -std::numeric_limits<double>::infinity();

    struct Entry {
        PreviewMode mode{PreviewMode::Still};
        double refreshSeconds{0.0}; //!< PreviewWant::refreshSeconds.
        bool edited{true};
        bool moved{false};
        double staleSince{0.0}; //!< When it was first marked since its last drawing.
        double drawnAt{kNever};
        double costMs{kFirstCostMs};
        bool measured{false}; //!< Whether costMs is from RecordCost yet.
    };

    /// Since when `entry` has been due, or infinity while it isn't.
    static auto DueSince(const Entry& entry, double now) -> double;
    static void MarkStale(Entry& entry, double now);

    std::map<std::string, Entry> m_entries;
};

} // namespace gv::thumbnails
