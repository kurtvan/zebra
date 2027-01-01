// The colour picker's sums (model/Colour.hpp): there and back without drift, grey and black keeping
// what they can't say themselves, and hex codes.

#include "model/Colour.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>
#include <string>

using namespace gv::model;
using Catch::Approx;

namespace {

void CheckSame(const Rgb& a, const Rgb& b)
{
    CHECK(a.red == Approx(b.red).margin(1e-6));
    CHECK(a.green == Approx(b.green).margin(1e-6));
    CHECK(a.blue == Approx(b.blue).margin(1e-6));
}

} // namespace

TEST_CASE("Colour: hue, strength and light make the colours they should", "[colour]")
{
    CheckSame(ToRgb({0.0, 1.0, 1.0}), {1.f, 0.f, 0.f});
    CheckSame(ToRgb({1.0 / 6.0, 1.0, 1.0}), {1.f, 1.f, 0.f});
    CheckSame(ToRgb({1.0 / 3.0, 1.0, 1.0}), {0.f, 1.f, 0.f});
    CheckSame(ToRgb({0.5, 1.0, 1.0}), {0.f, 1.f, 1.f});
    CheckSame(ToRgb({2.0 / 3.0, 1.0, 1.0}), {0.f, 0.f, 1.f});
    CheckSame(ToRgb({1.0, 1.0, 1.0}), {1.f, 0.f, 0.f});
    CheckSame(ToRgb({0.0, 0.5, 0.8}), {0.8f, 0.4f, 0.4f});
    CheckSame(ToRgb({0.7, 0.0, 0.3}), {0.3f, 0.3f, 0.3f});
}

TEST_CASE("Colour: there and back a thousand times is the same colour", "[colour]")
{
    std::mt19937 random(7);
    std::uniform_real_distribution<float> any(0.f, 1.f);

    for (int colour = 0; colour < 200; ++colour)
    {
        const Rgb first{any(random), any(random), any(random)};
        Rgb now = first;
        for (int turn = 0; turn < 1000; ++turn)
            now = ToRgb(ToPicked(now));

        CheckSame(now, first);
    }
}

TEST_CASE("Colour: what's picked stays as it is while the setting is what it makes", "[colour]")
{
    std::mt19937 random(11);
    std::uniform_real_distribution<double> any(0.0, 1.0);

    for (int colour = 0; colour < 1000; ++colour)
    {
        const PickedColour picked{any(random), any(random), any(random)};
        CHECK(FollowColour(picked, ToRgb(picked)) == picked);
    }
    const PickedColour atTheEnd{1.0, 0.4,
                                0.6}; // red again: the strip's end mustn't jump to its start
    CHECK(FollowColour(atTheEnd, ToRgb(atTheEnd)) == atTheEnd);
}

TEST_CASE("Colour: grey keeps its hue, and black its strength too", "[colour]")
{
    const PickedColour held{0.6, 0.7, 0.8};

    const PickedColour grey = FollowColour(held, {0.5f, 0.5f, 0.5f});
    CHECK(grey.hue == held.hue);
    CHECK(grey.strength == 0.0);
    CHECK(grey.light == Approx(0.5));

    const PickedColour black = FollowColour(held, {0.f, 0.f, 0.f});
    CHECK(black.hue == held.hue);
    CHECK(black.strength == held.strength);
    CHECK(black.light == 0.0);

    // Out of black and grey again, the colour is the one it was.
    CheckSame(ToRgb({black.hue, black.strength, held.light}), ToRgb(held));
}

TEST_CASE("Colour: another colour in the setting replaces what's picked", "[colour]")
{
    const PickedColour followed = FollowColour({0.6, 0.7, 0.8}, {0.f, 1.f, 0.f});

    CHECK(followed.hue == Approx(1.0 / 3.0));
    CHECK(followed.strength == Approx(1.0));
    CHECK(followed.light == Approx(1.0));
}

TEST_CASE("Colour: a wired channel doesn't move what's picked", "[colour]")
{
    const PickedColour held{0.6, 0.7, 0.8};
    Rgb now = ToRgb(held);
    now.green = 1.f; // the wire's own setting: the picker never wrote it

    CHECK(FollowColour(held, now, {true, false, true}) == held);
    CHECK_FALSE(FollowColour(held, now) == held);
}

TEST_CASE("Colour: with every channel wired, the picker follows the wires", "[colour]")
{
    const PickedColour followed = FollowColour({0.6, 0.7, 0.8}, {0.f, 1.f, 0.f}, {});

    CHECK(followed.hue == Approx(1.0 / 3.0));
    CHECK(followed.strength == Approx(1.0));
}

TEST_CASE("Colour: hex codes there and back, all of them", "[colour]")
{
    for (int step = 0; step < 256; ++step)
    {
        const float channel = static_cast<float>(step) / 255.f;
        const std::string hex = ToHex({channel, 1.f - channel, 0.f});
        const auto parsed = ParseHex(hex);

        REQUIRE(parsed);
        CHECK(ToHex(*parsed) == hex);
        CHECK(parsed->red == Approx(channel).margin(1e-6));
    }
    CHECK(ToHex({1.f, 0.5f, 0.f}) == "#FF8000");
    CHECK(ToHex({2.f, -1.f, 0.f}) == "#FF0000"); // no digits for more or less than there is
}

TEST_CASE("Colour: a hex code can be typed in several ways, and nonsense isn't one", "[colour]")
{
    const Rgb orange{1.f, 136.f / 255.f, 0.f};
    for (const char* text : {"#FF8800", "ff8800", "  #Ff8800 ", "#F80", "f80"})
    {
        CAPTURE(text);
        const auto parsed = ParseHex(text);
        REQUIRE(parsed);
        CheckSame(*parsed, orange);
    }
    for (const char* text :
         {"", "#", "   ", "#12", "#1234", "#12345", "#1234567", "#GG0000", "red"})
    {
        CAPTURE(text);
        CHECK_FALSE(ParseHex(text));
    }
}
