// Letters as distances. See Lettering.hpp.

#include "Lettering.hpp"

#include "Trail.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb_truetype.h>
#pragma clang diagnostic pop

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
void main()
{
    float cover = 1.0;
    if (vWhere.x >= 0.0)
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
    glGenTextures(1, &m_atlas);
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasSize, kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE,
                 atlas.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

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
    int x = 1;
    int y = 1;
    int rowHeight = 0;
    for (int code = 1; code < 127; code = code == 1 ? ' ' + 1 : code + 1)
    {
        constexpr int kSingleArrow = 0x203A;
        int width = 0;
        int height = 0;
        int left = 0;
        int top = 0;
        unsigned char* distances = stbtt_GetCodepointSDF(
            &font, scale, code == 1 ? kSingleArrow : code, kPadding, kEdge,
            static_cast<float>(kEdge) / kPadding, &width, &height, &left, &top);
        if (distances == nullptr)
            continue;

        if (x + width + 1 > kAtlasSize)
        {
            x = 1;
            y += rowHeight + 1;
            rowHeight = 0;
        }
        for (int row = 0; row < height; ++row)
            std::copy_n(distances + row * width, width, atlas.data() + (y + row) * kAtlasSize + x);
        stbtt_FreeSDF(distances, nullptr);

        constexpr float kShare = 1.0f / kAtlasSize;
        m_letters[static_cast<std::size_t>(code)] = {static_cast<float>(left) / kLetterPixels,
                                                     static_cast<float>(-top) / kLetterPixels,
                                                     static_cast<float>(width) / kLetterPixels,
                                                     static_cast<float>(height) / kLetterPixels,
                                                     static_cast<float>(x) * kShare,
                                                     static_cast<float>(y) * kShare,
                                                     static_cast<float>(x + width) * kShare,
                                                     static_cast<float>(y + height) * kShare};
        x += width + 1;
        rowHeight = std::max(rowHeight, height);
    }
    return atlas;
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

    float pen = at.x;
    for (const char character : text)
    {
        const Letter& letter = m_letters[static_cast<std::size_t>(character) & 127U];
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
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_waiting.size() * sizeof(float)),
                 m_waiting.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_waiting.size() / kCornerFloats));
    m_waiting.clear();
}

} // namespace gv::prototype
