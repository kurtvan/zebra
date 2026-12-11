#include "thumbnails/ShaderPreview.hpp"

#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <variant>

namespace gv::thumbnails {

auto TestPicture(int width, int height) -> std::vector<std::uint8_t>
{
    static constexpr std::uint8_t kBars[7][3] = {{235, 235, 235}, {235, 235, 16}, {16, 235, 235}, {16, 235, 16}, {235, 16, 235}, {235, 16, 16}, {16, 16, 235}};
    std::vector<std::uint8_t> pixels;
    pixels.reserve(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y)
    {
        const double v = (y + 0.5) / height; // 0 at the bottom
        for (int x = 0; x < width; ++x)
        {
            const double u = (x + 0.5) / width;
            const auto* bar = kBars[std::min(6, static_cast<int>(u * 7.0))];
            const double ring = std::abs(std::hypot((u - 0.5) * width / height, v - 0.5) - 0.3);
            for (int c = 0; c < 3; ++c)
                pixels.push_back(ring < 0.03 ? 255 : static_cast<std::uint8_t>(bar[c] * (0.25 + 0.75 * v)));
            pixels.push_back(255);
        }
    }
    return pixels;
}

ShaderPreview::ShaderPreview(const std::filesystem::path& file, int width, int height)
    : m_width(width)
    , m_height(height)
{
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open())
    {
        m_error = "The file can't be opened.";
        return;
    }
    std::stringstream text;
    text << in.rdbuf();
    auto parsed = isf::ParseIsf(text.str());
    if (const auto* error = std::get_if<isf::IsfError>(&parsed))
    {
        m_error = "Line " + std::to_string(error->line) + ": " + error->message;
        return;
    }
    const auto& shader = std::get<isf::IsfShader>(parsed);
    if (m_error = isf::UnsupportedFeature(shader); !m_error.empty())
        return;
    m_program = std::make_unique<isf::IsfProgram>(shader);
    if (!m_program->Ok())
    {
        m_error = m_program->Error();
        return;
    }
    for (const auto& input : shader.inputs)
    {
        if (input.type == isf::InputType::Image)
            m_images.push_back(input.name);
    }
    if (m_images.empty())
        return;
    const auto pixels = TestPicture(width, height);
    gl::GenTextures(1, &m_picture);
    glBindTexture(GL_TEXTURE_2D, m_picture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

ShaderPreview::~ShaderPreview()
{
    if (m_picture != 0)
        gl::DeleteTextures(1, &m_picture);
}

auto ShaderPreview::Render(GLuint fbo, double seconds) -> double
{
    if (!Ok())
        return 0.0;
    std::map<std::string, GLuint> images;
    for (const auto& name : m_images)
        images[name] = m_picture;
    isf::IsfClock clock;
    clock.time = static_cast<float>(seconds);
    clock.timeDelta = static_cast<float>(std::max(0.0, seconds - m_lastSeconds));
    m_lastSeconds = seconds;

    glFinish(); // time this shader alone
    const auto start = std::chrono::steady_clock::now();
    m_buffers.Render(*m_program, std::move(images), {}, clock, fbo, m_width, m_height);
    // Opaque, like the other tiles: a shader's alpha would let the tile's background show through.
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glFinish();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace gv::thumbnails
