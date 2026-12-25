// Text nodes' fonts (engine/TextFont) and letters (engine/TextMask): what's drawn, how big, and
// where its lines go. Fira Mono's numbers: every letter 0.6 em wide, 0.935 em above the baseline
// and 0.265 em below.

#include "engine/TextMask.hpp"

#include "common/paths.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numeric>

using namespace gv;
using Catch::Approx;
using engine::TextMask;

namespace {

auto FiraMono() -> const engine::TextFont&
{
    static const auto font = engine::FontToDrawWith({});
    REQUIRE(font != nullptr);
    return *font;
}

auto Mask(const std::string& text, float pixelsPerEm = 100.0f) -> TextMask
{
    return engine::DrawTextMask(FiraMono(), text, pixelsPerEm);
}

/// A look with no margins, its block at the frame's top left, 100 pixels an em on a frame 1000 wide.
auto TopLeft() -> model::TextParams
{
    model::TextParams look;
    look.size = 0.1f;
    look.anchorX = 0.0f;
    look.anchorY = 1.0f;
    look.marginX = look.marginY = 0.0f;
    look.lineSpacing = 1.5f;
    return look;
}

/// How much ink `mask` holds, in whole pixels.
auto Ink(const TextMask& mask) -> double
{
    return std::accumulate(mask.coverage.begin(), mask.coverage.end(), 0.0) / 255.0;
}

} // namespace

TEST_CASE("text font: Fira Mono's measures, and a file that isn't a font", "[text]")
{
    CHECK(FiraMono().Ascent() == Approx(0.935f).margin(0.001));
    CHECK(FiraMono().Descent() == Approx(0.265f).margin(0.001));
    CHECK(FiraMono().Advance(FiraMono().GlyphOf(U'm')) == Approx(0.6f));

    const std::filesystem::path notFont =
        std::filesystem::path(GV_TEST_FIXTURES_DIR) / "images/quadrants.png";
    CHECK(engine::FontProblem(notFont).empty()); // not tried yet
    CHECK(engine::FontToDrawWith(notFont).get() == &FiraMono());
    CHECK(engine::FontProblem(notFont) == "it isn't a font Zebra can read");

    CHECK(engine::FontToDrawWith("/not/there.ttf").get() == &FiraMono());
    CHECK(engine::FontProblem("/not/there.ttf") == "file not found");
    CHECK(engine::FontProblem({}).empty());
}

TEST_CASE("text font: a file cut short isn't read", "[text]")
{
    std::ifstream stream(paths::BundledFont(), std::ios::binary);
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(stream), {}};
    REQUIRE(engine::TextFont::Read(bytes) != nullptr);

    for (const size_t kept : {bytes.size() / 2, size_t{200}, size_t{20}, size_t{3}, size_t{0}})
    {
        bytes.resize(kept);
        CHECK(engine::TextFont::Read(bytes) == nullptr);
    }
}

TEST_CASE("text mask: one row per line, as long as its letters", "[text]")
{
    const TextMask mask = Mask("abc\n\nd\u00e9f g\r\n");
    REQUIRE(mask.lines.size() == 4);
    CHECK(mask.lines[0].advance == Approx(1.8f));
    CHECK(mask.lines[1].width == 0);
    CHECK(mask.lines[2].advance == Approx(3.0f)); // é is one letter
    CHECK(mask.lines[3].advance == 0.0f);

    // Rows don't touch, and hold every line's ink.
    CHECK(mask.lines[2].maskTop > mask.lines[0].maskTop + mask.lines[0].height);
    CHECK(mask.lines[2].maskTop + mask.lines[2].height <= mask.height);
    CHECK(Ink(mask) == Approx(Ink(Mask("abc")) + Ink(Mask("d\u00e9f g"))).epsilon(0.001));
}

TEST_CASE("text mask: bytes that aren't UTF-8 are drawn as unknown letters", "[text]")
{
    const TextMask mask = Mask("a\xff\xc3");
    CHECK(mask.lines.at(0).advance == Approx(1.8f));
}

TEST_CASE("text mask: letters too big for a mask are drawn smaller", "[text]")
{
    const TextMask mask = Mask(std::string(40, 'm'), 500.0f);
    CHECK(std::max(mask.width, mask.height) <= engine::kMaxTextMaskSide);
    CHECK(mask.width > engine::kMaxTextMaskSide * 9 / 10);
    CHECK(mask.pixelsPerEm < 500.0f);

    CHECK(Mask(std::string(100000, 'm')).lines.empty()); // too long at any size

    std::string manyLines;
    for (int i = 0; i < 100; ++i)
        manyLines += "Hg\n";
    CHECK(Mask(manyLines).height <= engine::kMaxTextMaskSide);
    CHECK(Mask(manyLines).lines.size() == 101);
    CHECK(Mask(std::string(5000, '\n')).lines.empty());
}

TEST_CASE("text lines: placed as CSS lays out font-size 100px, line-height 150px", "[text]")
{
    const TextMask mask = Mask("H\nH");
    const auto quads = engine::PlaceTextLines(TopLeft(), mask, 1000, 500, true);
    REQUIRE(quads.size() == 2);

    // Baselines: half the spare height (150 - 120) / 2, then the ascent: 108.5 px down, then 258.5.
    const float baseline = quads[0].top + static_cast<float>(mask.lines[0].top);
    CHECK(baseline == Approx(500.0f - 108.5f).margin(0.51));
    CHECK(quads[0].top - quads[1].top == Approx(150.0f).margin(1.01));

    // H stands on the baseline, 0.689 em high, inside its 60 px.
    CHECK(quads[0].bottom == Approx(baseline).margin(1.01));
    CHECK(quads[0].top - quads[0].bottom == Approx(68.9f).margin(2.0));
    CHECK(quads[0].left > 0.0f);
    CHECK(quads[0].right < 60.0f);

    // At rest, a mask drawn at this size is copied pixel for pixel.
    CHECK(quads[0].left == std::round(quads[0].left));
    CHECK(quads[0].right - quads[0].left == static_cast<float>(mask.lines[0].width));
}

TEST_CASE("text lines: corner, margins and alignment, as shares of the frame's width", "[text]")
{
    auto look = TopLeft();
    look.anchorX = 1.0f;
    look.anchorY = 0.0f;
    look.marginX = 0.02f;
    look.marginY = 0.03f;
    look.align = model::TextAlign::Right;
    const TextMask mask = Mask("HHH\nH");
    const auto place = [&] { return engine::PlaceTextLines(look, mask, 1000, 500, false); };

    // The block ends 20 px from the right and 30 px from the bottom; both lines end together.
    auto quads = place();
    const float inkInsideLetter = 60.0f - quads[1].right + 920.0f;
    CHECK(quads[0].right == Approx(980.0f - inkInsideLetter).margin(1.0));
    CHECK(quads[1].right == Approx(quads[0].right).margin(1.0));
    CHECK(quads[1].bottom == Approx(30.0f + 150.0f - 108.5f).margin(1.01));

    look.align = model::TextAlign::Left;
    quads = place();
    CHECK(quads[1].left == Approx(quads[0].left).margin(1.0));

    look.align = model::TextAlign::Centre;
    quads = place();
    CHECK(quads[1].left == Approx(quads[0].left + 60.0f).margin(1.0));

    // Half the size: half as big, from the same mask.
    const float width = quads[0].right - quads[0].left;
    look.size = 0.05f;
    quads = place();
    CHECK(quads[0].right - quads[0].left == Approx(width / 2.0f));

    look.size = 0.0f;
    CHECK(place().empty());
}
