// Reads the flags. See Options.hpp.

#include "Options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace gv::prototype {

namespace {

/// The words after the program's name, taken one by one.
class Words
{
public:
    Words(int count, char** words)
        : m_words(words)
        , m_count(count)
    {
    }

    auto IsDone() const -> bool
    {
        return m_next >= m_count;
    }
    auto Next() -> const char*
    {
        return IsDone() ? "0" : m_words[m_next++];
    }
    auto Whole() -> int
    {
        return std::atoi(Next());
    }
    auto Number() -> float
    {
        return static_cast<float>(std::atof(Next()));
    }

private:
    char** m_words;
    int m_count{0};
    int m_next{1};
};

/// The flags for what hands would do before a picture. False: `word` isn't one.
auto ReadGesture(std::string_view word, Words& words, Options& options) -> bool
{
    if (word == "--drag-wire")
    {
        options.wiredNode = words.Whole();
        options.wiredRow = words.Whole();
        options.wireX = words.Number();
        options.wireY = words.Number();
    }
    else if (word == "--zoom")
    {
        options.zoom = std::max(words.Number(), 0.01f);
        options.zoomX = words.Number();
        options.zoomY = words.Number();
    }
    else if (word == "--slide")
    {
        const int node = words.Whole();
        const int row = words.Whole();
        options.slid.push_back({node, row, words.Number()});
    }
    else
        return false;

    return true;
}

/// The flags that pose the graph for a picture. False: `word` isn't one.
auto ReadPose(std::string_view word, Words& words, Options& options) -> bool
{
    if (word == "--level")
        options.level = std::max(words.Whole(), 0);
    else if (word == "--towards")
        options.towards = words.Number();
    else if (word == "--turn")
    {
        options.turnedNode = words.Whole();
        options.turn = words.Number();
        options.tip = words.Number();
    }
    else if (word == "--picked")
        options.picked = words.Whole();
    else if (word == "--turn-all")
        options.quarters = words.Number();
    else if (word == "--lean")
        options.lean = words.Number();
    else
        return false;

    return true;
}

/// The rest. False: `word` isn't one.
auto ReadRun(std::string_view word, Words& words, Options& options) -> bool
{
    if (word == "--snapshot")
        options.snapshot = words.Next();
    else if (word == "--film")
        options.film = words.Next();
    else if (word == "--film-displays")
    {
        options.film = words.Next();
        options.filmsDisplays = true;
    }
    else if (word == "--measure")
        options.measures = true;
    else if (word == "--check-pictures")
        options.checksPictures = true;
    else if (word == "--extra-nodes")
        options.extraNodes = words.Whole();
    else if (word == "--show")
        options.show = words.Next();
    else if (word == "--scene")
        options.scene = words.Whole();
    else if (word == "--displays")
        options.hasDarkDisplays = std::string_view{words.Next()} != "light";
    else if (word == "--pixel")
        options.pixel = std::clamp(words.Number(), kSmallestPixel, kLargestPixel);
    else
        return false;

    return true;
}

/// Films, sliders and wires are the made-up graph's: a show is only looked at.
auto AsksToChangeShow(const Options& options) -> bool
{
    const bool changesGraph = !options.slid.empty() || options.wiredNode >= 0;
    return !options.show.empty() && (changesGraph || !options.film.empty());
}

} // namespace

auto ReadOptions(int count, char** words) -> Options
{
    Options options;
    Words left(count, words);
    while (!left.IsDone())
    {
        const char* word = left.Next();
        if (ReadGesture(word, left, options) || ReadPose(word, left, options) ||
            ReadRun(word, left, options))
            continue;

        std::fprintf(stderr, "gv_node_prototype: unknown flag %s (see README.md)\n", word);
        std::exit(1);
    }

    if (AsksToChangeShow(options))
    {
        std::fprintf(stderr, "gv_node_prototype: --show doesn't go with --film, --film-displays, "
                             "--slide or --drag-wire\n");
        std::exit(1);
    }
    return options;
}

auto DrawnPixelSize(const Options& options, float sharpness) -> int
{
    return std::max(static_cast<int>(std::lround(options.pixel * sharpness)), 1);
}

} // namespace gv::prototype
