// When a Text node's letters are drawn again, and their mask's texture.

#include "engine/TextPicture.hpp"

#include "common/metrics/GlObjects.hpp"

#include <chrono>

namespace gv::engine {

namespace {

/// How long the lines stay put before their letters are drawn at exactly their size.
constexpr double kSettleSeconds = 0.2;

/// Letters still growing are drawn again once they're this much bigger than their mask.
constexpr float kMostEnlarged = 1.25f;

/// Halvings of the mask kept for drawing it smaller. More would mix neighbouring lines.
constexpr GLint kSmallestLevel = 2;

} // namespace

TextPicture::~TextPicture()
{
    if (m_texture != 0)
        gl::DeleteTextures(1, &m_texture);
}

auto TextPicture::DrawMask(const Letters& letters) -> TextMask
{
    const auto font = FontToDrawWith(letters.font);
    return font != nullptr ? DrawTextMask(*font, letters.text, letters.pixelsPerEm) : TextMask{};
}

auto TextPicture::LettersOf(const model::TextParams& look, int width) -> Letters
{
    return {look.text, look.font, look.size * static_cast<float>(width)};
}

void TextPicture::DrawLettersNow(const model::TextParams& look, int width)
{
    m_letters = LettersOf(look, width);
    UploadMask(DrawMask(m_letters));
}

void TextPicture::KeepLettersReady(const model::TextParams& look, int width)
{
    TakeFinishedMask();

    // Every tick asks this: don't copy the words just to find nothing changed.
    const bool isAsked = look.text == m_letters.text && look.font == m_letters.font &&
                         look.size * static_cast<float>(width) == m_letters.pixelsPerEm;

    if (isAsked)
        return;

    Letters wanted = LettersOf(look, width);

    if (NeedsDrawing(wanted, true))
        StartDrawing(std::move(wanted));
}

auto TextPicture::PlaceLines(const model::TextParams& look,
                             double seconds,
                             int width,
                             int height,
                             bool waitForLetters) -> std::vector<TextQuad>
{
    TakeFinishedMask();

    const Letters wanted = LettersOf(look, width);
    const bool settled = HasSettled(look, seconds, width, height);

    if (NeedsDrawing(wanted, settled))
        StartDrawing(wanted);

    if (waitForLetters && m_drawing.valid())
        UploadMask(m_drawing.get());

    if (m_texture == 0)
        return {};

    return PlaceTextLines(look, m_mask, width, height, settled);
}

auto TextPicture::HasSettled(const model::TextParams& look, double seconds, int width, int height)
    -> bool
{
    Place place{look, width, height};

    // Its words and colour don't move it.
    place.look.text.clear();
    place.look.red = place.look.green = place.look.blue = 0.0f;

    const bool moved = m_place && *m_place != place;
    m_place = std::move(place);

    if (moved)
    {
        m_moving = true;
        m_movedAt = seconds;
    }

    // The clock can start over between two frames.
    const bool stillMoving =
        m_moving && seconds >= m_movedAt && seconds - m_movedAt < kSettleSeconds;
    m_moving = stillMoving;
    return !stillMoving;
}

auto TextPicture::NeedsDrawing(const Letters& wanted, bool settled) const -> bool
{
    const bool hasInk = wanted.pixelsPerEm > 0.0f;

    if (!hasInk || m_drawing.valid() || wanted == m_letters)
        return false;

    const bool newLetters = wanted.text != m_letters.text || wanted.font != m_letters.font;
    const bool outgrown = wanted.pixelsPerEm > m_letters.pixelsPerEm * kMostEnlarged;

    return newLetters || outgrown || settled;
}

void TextPicture::StartDrawing(Letters letters)
{
    m_letters = letters;
    m_drawing = std::async(std::launch::async,
                           [letters = std::move(letters)] { return DrawMask(letters); });
}

void TextPicture::TakeFinishedMask()
{
    const bool finished = m_drawing.valid() &&
                          m_drawing.wait_for(std::chrono::seconds(0)) == std::future_status::ready;

    if (finished)
        UploadMask(m_drawing.get());
}

void TextPicture::UploadMask(TextMask mask)
{
    m_mask = std::move(mask);

    if (m_texture == 0)
        gl::GenTextures(1, &m_texture);

    // Text with no ink has no pixels, and no lines to draw them with.
    if (m_mask.coverage.empty())
        return;

    glBindTexture(GL_TEXTURE_2D, m_texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, m_mask.width, m_mask.height, 0, GL_RED, GL_UNSIGNED_BYTE,
                 m_mask.coverage.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, kSmallestLevel);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_mask.coverage = {};
}

} // namespace gv::engine
