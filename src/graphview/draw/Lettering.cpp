// Borrows a font and draws with it. See Lettering.hpp.

#include "graphview/draw/Lettering.hpp"

#include "graphview/Trail.hpp"

#include <imgui.h>

namespace gv::graphview {

namespace {

constexpr int kCornerFloats = 9;

const char* const kVertex = R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec2 aWhere; // in the atlas. x below 0: a plain fill
layout(location = 2) in vec4 aColour;
uniform mat4 uView;
out vec2 vWhere;
out vec4 vColour;
void main()
{
    vWhere = aWhere;
    vColour = aColour;
    gl_Position = uView * vec4(aAt, 1.0);
}
)";

const char* const kFragment = R"(
in vec2 vWhere;
in vec4 vColour;
out vec4 fragColor;
uniform sampler2D uAtlas;
void main()
{
    float cover = 1.0;
    if (vWhere.x >= 0.0)
    {
        // Each dot of the font a clean square: blend only across the one screen pixel between
        // two dots.
        vec2 size = vec2(textureSize(uAtlas, 0));
        vec2 dots = vWhere * size;
        vec2 seam = floor(dots + 0.5);
        dots = seam + clamp((dots - seam) / max(fwidth(dots), 1e-4), -0.5, 0.5);
        cover = texture(uAtlas, dots / size).r;
    }
    fragColor = vec4(vColour.rgb, vColour.a * cover);
}
)";

} // namespace

Lettering::Lettering()
    : m_program(kVertex, kFragment)
{
    LoadFont();

    glGenVertexArrays(1, &m_shape);
    glGenBuffers(1, &m_corners);
    glBindVertexArray(m_shape);
    glBindBuffer(GL_ARRAY_BUFFER, m_corners);
    ReadFloats(0, 3, kCornerFloats, 0, false);
    ReadFloats(1, 2, kCornerFloats, 3, false);
    ReadFloats(2, 4, kCornerFloats, 5, false);
}

/// Dear ImGui's own 13-pixel font. Only its letters are borrowed: nothing here draws with Dear
/// ImGui.
void Lettering::LoadFont()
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
        m_letters[static_cast<std::size_t>(as)] = {.left = glyph->X0 * kDot,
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

    glGenTextures(1, &m_atlas);
    glBindTexture(GL_TEXTURE_2D, m_atlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ImGui::DestroyContext(context);
}

void Lettering::AddCorner(Vec3 at, float u, float v, const TextStyle& style)
{
    m_waiting.insert(m_waiting.end(), {at.x, at.y, at.z, u, v, style.colour.x, style.colour.y,
                                       style.colour.z, style.strength});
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

} // namespace gv::graphview
