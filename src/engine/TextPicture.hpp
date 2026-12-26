#pragma once

// One Text node's letters on a lane: their mask (engine/TextMask) as a texture, and when to draw
// them again. New text or a new font is drawn at once, on a thread of its own, and so are letters
// that outgrow their mask; a size that has settled is drawn exactly, so they end up sharp.
// VideoChain draws the lines; the scene's buffers keep one of these per node.

#include "engine/TextMask.hpp"
#include "model/Graph.hpp"

#include <OpenGL/gl3.h>

#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace gv::engine {

/// Used and destroyed on one GL thread.
class TextPicture
{
public:
    TextPicture() = default;
    ~TextPicture(); // waits for letters still being drawn
    TextPicture(const TextPicture&) = delete;
    auto operator=(const TextPicture&) -> TextPicture& = delete;

    /// Draws `look`'s letters for a frame `width` wide, and waits for them: before a scene goes
    /// live, never on a live frame.
    void DrawLettersNow(const model::TextParams& look, int width);

    /// Has `look`'s letters drawn on another thread if they aren't yet, for a Text that isn't shown
    /// but may be at any moment. Cheap on a live frame.
    void KeepLettersReady(const model::TextParams& look, int width);

    /// Where `look`'s lines go this frame, `seconds` on the engine's clock, on a `width` x `height`
    /// frame. While new letters are being drawn, the last ones, or with `waitForLetters` the new
    /// ones once they're ready. Empty: nothing to draw.
    auto PlaceLines(const model::TextParams& look,
                    double seconds,
                    int width,
                    int height,
                    bool waitForLetters = false) -> std::vector<TextQuad>;

    /// The letters' coverage, one channel, its top row at v = 0. 0: none yet.
    auto Texture() const -> GLuint
    {
        return m_texture;
    }

private:
    /// What a mask is drawn from.
    struct Letters {
        std::string text;
        std::filesystem::path font;
        float pixelsPerEm{0.0f};

        auto operator==(const Letters&) const -> bool = default;
    };

    /// Everything that places the lines, to tell when they've stopped moving.
    struct Place {
        model::TextParams look;
        int width{0};
        int height{0};

        auto operator==(const Place&) const -> bool = default;
    };

    static auto DrawMask(const Letters& letters) -> TextMask;
    static auto LettersOf(const model::TextParams& look, int width) -> Letters;
    /// True once the lines have stayed where they are for a moment.
    auto HasSettled(const model::TextParams& look, double seconds, int width, int height) -> bool;
    auto NeedsDrawing(const Letters& wanted, bool settled) const -> bool;
    void StartDrawing(Letters letters);
    void TakeFinishedMask();
    void UploadMask(TextMask mask);

    GLuint m_texture{0};
    TextMask m_mask;                 //!< The texture's, its coverage dropped once uploaded.
    Letters m_letters;               //!< What m_mask, or the one being drawn, was asked for.
    std::future<TextMask> m_drawing; //!< Valid while one is being drawn.
    std::optional<Place> m_place;    //!< Last frame's.
    double m_movedAt{0.0};           //!< When m_place last changed.
    bool m_moving{false};
};

} // namespace gv::engine
