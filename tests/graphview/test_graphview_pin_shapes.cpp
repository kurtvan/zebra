// The shapes of pins in the 3D graph (graphview/PinShapes.hpp): one for each kind of wire, as in
// the 2D graph, and different enough to tell apart in a few big pixels.

#include "graphview/PinShapes.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <string>
#include <vector>

using namespace gv::graphview;

namespace {

constexpr std::array kAll{Carries::Picture, Carries::Number, Carries::Audio, Carries::Object,
                          Carries::Field};

/// Its rows from the top down, with # for a pixel of it.
auto Drawn(Carries carries, int across) -> std::vector<std::string>
{
    std::vector<std::string> rows(static_cast<std::size_t>(across),
                                  std::string(static_cast<std::size_t>(across), '.'));
    for (const PinStrip& strip : StripsOf(carries, across))
    {
        for (int row = strip.bottom; row < strip.top; ++row)
        {
            for (int at = strip.left; at < strip.right; ++at)
                rows.at(static_cast<std::size_t>(across - 1 - row))
                    .at(static_cast<std::size_t>(at)) = '#';
        }
    }
    return rows;
}

auto CountOdd(const std::vector<std::string>& one, const std::vector<std::string>& other) -> int
{
    int odd = 0;
    for (std::size_t row = 0; row < one.size(); ++row)
    {
        for (std::size_t at = 0; at < one[row].size(); ++at)
            odd += one[row][at] != other[row][at] ? 1 : 0;
    }
    return odd;
}

} // namespace

TEST_CASE("3D graph: a pin has the shape of its wire's kind", "[graphview]")
{
    using Rows = std::vector<std::string>;
    CHECK(Drawn(Carries::Picture, 5) == Rows{".###.", "#####", "#####", "#####", ".###."});
    CHECK(Drawn(Carries::Number, 5) == Rows{"..#..", ".###.", "#####", ".###.", "..#.."});
    CHECK(Drawn(Carries::Audio, 5) == Rows{"#####", "#####", "#####", "#####", "#####"});
    CHECK(Drawn(Carries::Object, 5) == Rows{"#....", "###..", "#####", "###..", "#...."});
    CHECK(Drawn(Carries::Field, 5) == Rows{".###.", ".###.", "#####", ".###.", ".###."});
}

TEST_CASE("3D graph: pins of two kinds never look alike, and wires reach them all", "[graphview]")
{
    const int across = GENERATE(5, 7, 9, 11, 13, 15);
    CAPTURE(across);
    for (const Carries one : kAll)
    {
        const std::vector<std::string> drawn = Drawn(one, across);
        const auto middle = static_cast<std::size_t>(across / 2);
        CHECK(drawn[middle] == std::string(static_cast<std::size_t>(across), '#'));
        for (const Carries other : kAll)
        {
            if (one != other)
                CHECK(CountOdd(drawn, Drawn(other, across)) >= 4);
        }
    }
}

TEST_CASE("3D graph: a pin too small for a shape is a square", "[graphview]")
{
    for (const Carries carries : kAll)
        CHECK(Drawn(carries, 3) == std::vector<std::string>(3, "###"));
}
