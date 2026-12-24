// Reading font files with stb_truetype, each kept in memory once read.

#include "engine/TextFont.hpp"

#include "common/paths.hpp"

#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

namespace gv::engine {

struct TextFont::Data {
    std::vector<unsigned char> bytes; //!< `info` points into them.
    stbtt_fontinfo info{};
    float emsPerUnit{0.0f};
};

namespace {

/// The big-endian number of `count` bytes at `at`.
auto ReadNumber(const std::vector<unsigned char>& bytes, size_t at, size_t count) -> size_t
{
    size_t number = 0;

    for (size_t i = 0; i < count; ++i)
        number = (number << 8) | bytes[at + i];

    return number;
}

/// True if every table the font at `start` lists is inside `bytes`: stb_truetype reads them
/// without checking, so a file cut short would be read past its end.
auto HasWholeTables(const std::vector<unsigned char>& bytes, size_t start) -> bool
{
    constexpr size_t kHeaderBytes = 12;
    constexpr size_t kRecordBytes = 16;

    if (start + kHeaderBytes > bytes.size())
        return false;

    const size_t tables = ReadNumber(bytes, start + 4, 2);
    const size_t records = start + kHeaderBytes;

    if (records + tables * kRecordBytes > bytes.size())
        return false;

    for (size_t i = 0; i < tables; ++i)
    {
        const size_t record = records + i * kRecordBytes;
        const size_t offset = ReadNumber(bytes, record + 8, 4);
        const size_t length = ReadNumber(bytes, record + 12, 4);

        if (offset + length > bytes.size())
            return false;
    }

    return true;
}

} // namespace

TextFont::TextFont(std::unique_ptr<Data> data)
    : m_data(std::move(data))
{
}

TextFont::~TextFont() = default;

auto TextFont::Read(std::vector<unsigned char> bytes) -> std::shared_ptr<const TextFont>
{
    constexpr size_t kFewestBytes = 16; // what finding the font in the file reads

    if (bytes.size() < kFewestBytes)
        return nullptr;

    auto data = std::make_unique<Data>();
    data->bytes = std::move(bytes);

    const int start = stbtt_GetFontOffsetForIndex(data->bytes.data(), 0);
    const bool isFont = start >= 0 && HasWholeTables(data->bytes, static_cast<size_t>(start)) &&
                        stbtt_InitFont(&data->info, data->bytes.data(), start) != 0;

    if (!isFont)
        return nullptr;

    data->emsPerUnit = stbtt_ScaleForMappingEmToPixels(&data->info, 1.0f);
    return std::shared_ptr<const TextFont>(new TextFont(std::move(data)));
}

auto TextFont::Ascent() const -> float
{
    int ascent = 0;
    stbtt_GetFontVMetrics(&m_data->info, &ascent, nullptr, nullptr);
    return static_cast<float>(ascent) * m_data->emsPerUnit;
}

auto TextFont::Descent() const -> float
{
    int descent = 0; // below the baseline is negative in the file
    stbtt_GetFontVMetrics(&m_data->info, nullptr, &descent, nullptr);
    return static_cast<float>(-descent) * m_data->emsPerUnit;
}

auto TextFont::LargestGlyph() const -> GlyphSize
{
    int left = 0;
    int bottom = 0;
    int right = 0;
    int top = 0;
    stbtt_GetFontBoundingBox(&m_data->info, &left, &bottom, &right, &top);

    return {static_cast<float>(right - left) * m_data->emsPerUnit,
            static_cast<float>(top - bottom) * m_data->emsPerUnit};
}

auto TextFont::GlyphOf(char32_t character) const -> int
{
    return stbtt_FindGlyphIndex(&m_data->info, static_cast<int>(character));
}

auto TextFont::Advance(int glyph) const -> float
{
    int advance = 0;
    stbtt_GetGlyphHMetrics(&m_data->info, glyph, &advance, nullptr);
    return static_cast<float>(advance) * m_data->emsPerUnit;
}

auto TextFont::Kerning(int left, int right) const -> float
{
    const int units = stbtt_GetGlyphKernAdvance(&m_data->info, left, right);
    return static_cast<float>(units) * m_data->emsPerUnit;
}

auto TextFont::DrawGlyph(int glyph, float pixelsPerEm, float fraction) const -> GlyphBitmap
{
    const stbtt_fontinfo* info = &m_data->info;
    const float scale = m_data->emsPerUnit * pixelsPerEm;
    GlyphBitmap bitmap;

    if (stbtt_IsGlyphEmpty(info, glyph) != 0)
        return bitmap;

    int right = 0;
    int bottom = 0;
    stbtt_GetGlyphBitmapBoxSubpixel(info, glyph, scale, scale, fraction, 0.0f, &bitmap.left,
                                    &bitmap.top, &right, &bottom);
    bitmap.width = right - bitmap.left;
    bitmap.height = bottom - bitmap.top;

    if (bitmap.width <= 0 || bitmap.height <= 0)
        return {};

    bitmap.coverage.resize(static_cast<size_t>(bitmap.width) * bitmap.height);
    stbtt_MakeGlyphBitmapSubpixel(info, bitmap.coverage.data(), bitmap.width, bitmap.height,
                                  bitmap.width, scale, scale, fraction, 0.0f, glyph);
    return bitmap;
}

namespace {

/// What reading one font file gave.
struct FontFile {
    std::filesystem::file_time_type changed;
    std::shared_ptr<const TextFont> font;
    std::string problem;
};

std::mutex g_mutex;
std::map<std::filesystem::path, FontFile> g_files; //!< By path; guarded by g_mutex.

auto ReadFontFile(const std::filesystem::path& path) -> FontFile
{
    std::ifstream stream(path, std::ios::binary);

    if (!stream)
        return {.problem = "file not found"};

    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(stream), {}};
    auto font = TextFont::Read(std::move(bytes));
    const std::string problem = font == nullptr ? "it isn't a font Zebra can read" : "";
    return {.font = std::move(font), .problem = problem};
}

auto FontAt(const std::filesystem::path& path) -> std::shared_ptr<const TextFont>
{
    std::error_code missing;
    const auto changed = std::filesystem::last_write_time(path, missing);

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto known = g_files.find(path);
        const bool isCurrent =
            !missing && known != g_files.end() && known->second.changed == changed;

        if (isCurrent)
            return known->second.font;
    }

    FontFile file = ReadFontFile(path);
    file.changed = changed;

    std::lock_guard<std::mutex> lock(g_mutex);
    g_files[path] = file;
    return file.font;
}

} // namespace

auto FontToDrawWith(const std::filesystem::path& path) -> std::shared_ptr<const TextFont>
{
    auto chosen = path.empty() ? nullptr : FontAt(path);
    return chosen != nullptr ? chosen : FontAt(paths::BundledFont());
}

auto FontProblem(const std::filesystem::path& path) -> std::string
{
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto known = g_files.find(path);
    return known != g_files.end() ? known->second.problem : std::string();
}

} // namespace gv::engine
