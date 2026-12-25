#pragma once

// When the output window is open and on which display: the artist's choice, against the displays
// plugged in now. Pure, so tests can unplug displays; the window itself is behind OutputSurface.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// A display plugged in now.
struct Display {
    std::uint32_t id{0}; //!< Core Graphics' id: may change when it's plugged in again.
    std::string uuid;    //!< Stays the same when it's plugged in again.
    std::string name;    //!< As System Settings calls it.
    int width{0};        //!< In pixels.
    int height{0};
    int x{0}; //!< Where it sits among the other displays, in points.
    int y{0};
    double pixelsPerPoint{1.0};

    auto operator==(const Display&) const -> bool = default;
};

/// The display chosen for the output, as settings.json keeps it.
struct RememberedDisplay {
    std::string uuid;
    std::string name;
    bool nameWasShared{
        false}; //!< Another display had the same name: the name can't tell them apart.

    /// False until one is chosen. (A few displays have no uuid, only a name.)
    auto IsChosen() const -> bool
    {
        return !uuid.empty() || !name.empty();
    }

    auto operator==(const RememberedDisplay&) const -> bool = default;
};

/// `display`, one of `displays`, as settings remember it.
auto Remember(const Display& display, const std::vector<Display>& displays) -> RememberedDisplay;

/// The remembered display among those plugged in, or null. One whose uuid changed (some do on
/// another cable) is still found by its name, unless another display shares or shared it.
auto FindDisplay(const std::vector<Display>& displays, const RememberedDisplay& remembered)
    -> const Display*;

/// Covers a display with the output window.
class OutputSurface
{
public:
    virtual ~OutputSurface() = default;

    /// Covers `display`, in place of the one covered now. False if it couldn't.
    virtual auto Open(const Display& display) -> bool = 0;
    virtual void Close() = 0;

    /// True once the covered display was unplugged, even if it's back: the window has left the
    /// screen for good, and must be opened again.
    virtual auto LostDisplay() const -> bool = 0;
};

enum class OutputState
{
    Off,
    On,
    NoSecondDisplay, //!< Turned on with none chosen, and only the editor's display is there.
    DisplayMissing,  //!< The chosen display isn't plugged in.
    EditorIsThere,   //!< The editor is on the chosen display, and must not be covered.
    Failed,          //!< The window couldn't be opened there.
};

/// `state` in words for the artist, `display` being the chosen display's name.
auto OutputStateText(OutputState state, const std::string& display) -> std::string;

/// Opens and closes the output window as displays come and go and the editor moves.
class OutputControl
{
public:
    explicit OutputControl(OutputSurface& surface)
        : m_surface(surface)
    {
    }

    void TurnOn(bool on)
    {
        m_turnedOn = on;
        m_failedOn.reset();
    }

    auto IsTurnedOn() const -> bool
    {
        return m_turnedOn;
    }

    /// Opens, moves or closes the window to match what's plugged in now. Every frame.
    /// `editorDisplay` is the id of the display the editor is on. With nothing chosen, the
    /// first display without the editor is taken, and `chosen` remembers it. True if the state,
    /// the display covered or `chosen` changed.
    auto Follow(const std::vector<Display>& displays,
                std::uint32_t editorDisplay,
                RememberedDisplay& chosen) -> bool;

    auto State() const -> OutputState
    {
        return m_state;
    }

    /// The display the output is on. Kept while that display is unplugged, so the show isn't
    /// resized twice; none while the output is off.
    auto Covered() const -> const std::optional<Display>&
    {
        return m_covered;
    }

private:
    auto TurnOff() -> bool;
    auto StateWith(const Display* target, std::uint32_t editorDisplay, bool noneChosen) const
        -> OutputState;
    auto Cover(const Display& target) -> bool;
    void Uncover();

    OutputSurface& m_surface;
    bool m_turnedOn{false};
    bool m_isOpen{false};
    OutputState m_state{OutputState::Off};
    std::optional<Display> m_covered;  //!< Covered now, or last.
    std::optional<Display> m_failedOn; //!< Tried again only once something changes.
};

} // namespace gv::app
