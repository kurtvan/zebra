#pragma once

#include "isf/IsfBuffers.hpp"
#include "isf/IsfProgram.hpp"

#include <OpenGL/gl3.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// The built-in picture filter shaders preview over: colour bars fading to dark, with a white ring. Bottom-up RGBA.
auto TestPicture(int width, int height) -> std::vector<std::uint8_t>;

/// An ISF shader file drawn small for a Library tile, with its inputs at their defaults. Its image inputs
/// (a filter's inputImage, a transition's start and end) get TestPicture(). Created, used and destroyed on one
/// thread with its context current.
class ShaderPreview
{
public:
    /// Reads and compiles `file`; see Ok() and Error().
    ShaderPreview(const std::filesystem::path& file, int width, int height);
    ~ShaderPreview();

    ShaderPreview(const ShaderPreview&) = delete;
    auto operator=(const ShaderPreview&) -> ShaderPreview& = delete;

    [[nodiscard]] auto Ok() const -> bool { return m_program != nullptr && m_program->Ok(); }

    /// Why it can't be drawn, in plain words, when !Ok().
    [[nodiscard]] auto Error() const -> const std::string& { return m_error; }

    /// Draws the shader at `seconds` over all of `fbo` and waits for it. Returns how long that took, in ms.
    auto Render(GLuint fbo, double seconds) -> double;

private:
    std::unique_ptr<isf::IsfProgram> m_program;
    isf::IsfBuffers m_buffers;
    std::vector<std::string> m_images; //!< Image inputs, given the test picture.
    GLuint m_picture{0};
    int m_width{0};
    int m_height{0};
    double m_lastSeconds{0.0};
    std::string m_error;
};

} // namespace gv::thumbnails
