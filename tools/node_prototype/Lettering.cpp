// Letters as distances. See Lettering.hpp.

#include "Lettering.hpp"

#include "Trail.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb_truetype.h>
#pragma clang diagnostic pop

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace gv::prototype {

namespace {

constexpr int kAtlasSize = 1024;
constexpr float kLetterPixels = 72.0f;
constexpr int kPadding = 9;
constexpr unsigned char kEdge = 128;
constexpr int kCornerFloats = 10;

const char* const kVertex = R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aWhere; // place in the atlas (x below 0: a plain fill), and weight
layout(location = 2) in vec4 aColour;
uniform mat4 uView;
out vec3 vWhere;
out vec4 vColour;
void main()
{
    vWhere = aWhere;
    vColour = aColour;
    gl_Position = uView * vec4(aAt, 1.0);
}
)";

const char* const kFragment = R"(
in vec3 vWhere;
in vec4 vColour;
out vec4 fragColor;
uniform sampler2D uAtlas;
uniform bool uPixels;
void main()
{
    float cover = 1.0;
    if (vWhere.x >= 0.0 && uPixels)
    {
        // Each dot of the font a clean square: blend only across the one screen pixel between
        // two dots.
        vec2 size = vec2(textureSize(uAtlas, 0));
        vec2 dots = vWhere.xy * size;
        vec2 seam = floor(dots + 0.5);
        dots = seam + clamp((dots - seam) / max(fwidth(dots), 1e-4), -0.5, 0.5);
        cover = texture(uAtlas, dots / size).r;
    }
    else if (vWhere.x >= 0.0)
    {
        float edge = texture(uAtlas, vWhere.xy).r - 0.502 + vWhere.z;
        cover = clamp(edge / max(fwidth(edge), 1e-4) + 0.5, 0.0, 1.0);
    }
    fragColor = vec4(vColour.rgb, vColour.a * cover);
}
)";

auto ReadFile(const char* path) -> std::vector<unsigned char>
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        std::fprintf(stderr, "gv_node_prototype: can't read the font %s\n", path);
        std::exit(1);
    }
    return {std::istreambuf_iterator<char>(file), {}};
}

} // namespace

Lettering::Lettering(const char* fontFile)
    : m_program(kVertex, kFragment)
{
    const std::vector<unsigned char> atlas = LayOutLetters(fontFile);
    glGenTextures(1, &m_smoothAtlas);
    glBindTexture(GL_TEXTURE_2D, m_smoothAtlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasSize, kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE,
                 atlas.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    LoadPixelFont();

    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_corners);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    ReadFloats(0, 3, kCornerFloats, 0, false);
    ReadFloats(1, 3, kCornerFloats, 3, false);
    ReadFloats(2, 4, kCornerFloats, 6, false);
}

/// Packs every letter into one picture, row by row, and notes where each one went.
auto Lettering::LayOutLetters(const char* fontFile) -> std::vector<unsigned char>
{
    const std::vector<unsigned char> file = ReadFile(fontFile);
    stbtt_fontinfo font;
    stbtt_InitFont(&font, file.data(), 0);
    const float scale = stbtt_ScaleForMappingEmToPixels(&font, kLetterPixels);

    std::vector<unsigned char> atlas(kAtlasSize * kAtlasSize, 0);
    Pen pen;
    PlaceLetter(font, scale, kArrow, atlas, pen);
    for (char letter = '!'; letter <= '~'; ++letter)
        PlaceLetter(font, scale, letter, atlas, pen);
    return atlas;
}

void Lettering::PlaceLetter(const stbtt_fontinfo& font,
                            float scale,
                            char letter,
                            std::vector<unsigned char>& atlas,
                            Pen& pen)
{
    constexpr int kSingleArrow = 0x203A;
    constexpr float kShare = 1.0f / kAtlasSize;
    int width = 0;
    int height = 0;
    int left = 0;
    int top = 0;
    unsigned char* distances = stbtt_GetCodepointSDF(
        &font, scale, letter == kArrow ? kSingleArrow : letter, kPadding, kEdge,
        static_cast<float>(kEdge) / kPadding, &width, &height, &left, &top);
    if (distances == nullptr)
        return;

    if (pen.x + width + 1 > kAtlasSize)
        pen = {.y = pen.y + pen.rowHeight + 1};

    for (int row = 0; row < height; ++row)
        std::copy_n(distances + row * width, width,
                    atlas.data() + (pen.y + row) * kAtlasSize + pen.x);
    stbtt_FreeSDF(distances, nullptr);

    m_smooth[static_cast<std::size_t>(letter)] = {
        .left = static_cast<float>(left) / kLetterPixels,
        .top = static_cast<float>(-top) / kLetterPixels,
        .width = static_cast<float>(width) / kLetterPixels,
        .height = static_cast<float>(height) / kLetterPixels,
        .u0 = static_cast<float>(pen.x) * kShare,
        .v0 = static_cast<float>(pen.y) * kShare,
        .u1 = static_cast<float>(pen.x + width) * kShare,
        .v1 = static_cast<float>(pen.y + height) * kShare};
    pen.x += width + 1;
    pen.rowHeight = std::max(pen.rowHeight, height);
}

/// Dear ImGui's own 13-pixel font. Only its letters are borrowed: nothing here draws with Dear
/// ImGui.
void Lettering::LoadPixelFont()
{
    constexpr float kFontPixels = 13.0f;
    constexpr float kAcross = 7.0f;
    constexpr float kDot = kLetterWidth / kAcross; // in shares of a letter's size

    ImGuiContext* context = ImGui::CreateContext();
    ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
    ImFont* font = fonts.AddFontDefaultBitmap();
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    fonts.GetTexDataAsAlpha8(&pixels, &width, &height);

    ImFontBaked* baked = font->GetFontBaked(kFontPixels);
    const auto keep = [&](char as, char letter) {
        const ImFontGlyph* glyph = baked->FindGlyph(static_cast<ImWchar>(letter));
        m_pixel[static_cast<std::size_t>(as)] = {.left = glyph->X0 * kDot,
                                                 .top = (baked->Ascent - glyph->Y0) * kDot,
                                                 .width = (glyph->X1 - glyph->X0) * kDot,
                                                 .height = (glyph->Y1 - glyph->Y0) * kDot,
                                                 .u0 = glyph->U0,
                                                 .v0 = glyph->V0,
                                                 .u1 = glyph->U1,
                                                 .v1 = glyph->V1};
    };
    keep(kArrow, '>');
    for (char letter = '!'; letter <= '~'; ++letter)
        keep(letter, letter);

    glGenTextures(1, &m_pixelAtlas);
    glBindTexture(GL_TEXTURE_2D, m_pixelAtlas);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ImGui::DestroyContext(context);
}

void Lettering::UsePixelFont(bool uses)
{
    m_usesPixels = uses;
}

void Lettering::AddCorner(Vec3 at, float u, float v, const TextStyle& style)
{
    m_waiting.insert(m_waiting.end(), {at.x, at.y, at.z, u, v, style.weight, style.colour.x,
                                       style.colour.y, style.colour.z, style.strength});
}

void Lettering::Write(std::string_view text, Vec3 at, const Mat4& on, const TextStyle& style)
{
    if (style.strength <= 0.01f)
        return;

    const Letters& letters = m_usesPixels ? m_pixel : m_smooth;
    float pen = at.x;
    for (const char character : text)
    {
        const Letter& letter = letters[static_cast<std::size_t>(character) & 127U];
        const float left = pen + letter.left * style.size;
        const float top = at.y + letter.top * style.size;
        const float right = left + letter.width * style.size;
        const float bottom = top - letter.height * style.size;
        pen += kLetterWidth * style.size;
        if (letter.width <= 0.0f)
            continue;

        const Vec3 topLeft = PointAt(on, {left, top, at.z});
        const Vec3 topRight = PointAt(on, {right, top, at.z});
        const Vec3 bottomLeft = PointAt(on, {left, bottom, at.z});
        const Vec3 bottomRight = PointAt(on, {right, bottom, at.z});
        AddCorner(topLeft, letter.u0, letter.v0, style);
        AddCorner(bottomLeft, letter.u0, letter.v1, style);
        AddCorner(topRight, letter.u1, letter.v0, style);
        AddCorner(topRight, letter.u1, letter.v0, style);
        AddCorner(bottomLeft, letter.u0, letter.v1, style);
        AddCorner(bottomRight, letter.u1, letter.v1, style);
    }
}

void Lettering::Fill(float left,
                     float bottom,
                     float right,
                     float top,
                     const Mat4& on,
                     Vec3 colour,
                     float strength)
{
    const TextStyle style{.colour = colour, .strength = strength};
    const Vec3 corners[4] = {{left, top, 0},
                             {left, bottom, 0},
                             {right, top, 0},
                             {right, bottom, 0}};
    for (const int corner : {0, 1, 2, 2, 1, 3})
        AddCorner(PointAt(on, corners[corner]), -1.0f, -1.0f, style);
}

void Lettering::Draw(const Mat4& view)
{
    if (m_waiting.empty())
        return;

    m_program.Use();
    m_program.Set("uView", view);
    m_program.Set("uAtlas", 0);
    m_program.Set("uPixels", m_usesPixels ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_usesPixels ? m_pixelAtlas : m_smoothAtlas);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_waiting.size() * sizeof(float)),
                 m_waiting.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_waiting.size() / kCornerFloats));
    m_waiting.clear();
}

} // namespace gv::prototype
