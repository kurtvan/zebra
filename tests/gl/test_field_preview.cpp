// Field node previews on the GPU (thumbnails/FieldPreviewShaders): a field drawn small in greyscale
// over its own range, read back; and a field that doesn't compile says why.

#include "gl/GlTestContext.hpp"
#include "thumbnails/FieldPreviewShaders.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>

using namespace gv;
using thumbnails::kPreviewHeight;
using thumbnails::kPreviewWidth;

namespace {

/// `job` drawn into a fresh picture, read back as RGBA8; `error` is what Draw said.
auto Draw(thumbnails::FieldPreviewShaders& shaders,
          const thumbnails::FieldPreviewJob& job,
          std::string& error) -> std::vector<std::uint8_t>
{
    const GLuint texture = test::Texture(kPreviewWidth, kPreviewHeight, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    error = shaders.Draw(job, fbo, 0.0);

    std::vector<std::uint8_t> pixels(static_cast<size_t>(kPreviewWidth) * kPreviewHeight * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kPreviewWidth, kPreviewHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return pixels;
}

/// The preview job of field node `node` in `graph`, as the canvas makes it.
auto JobOf(const model::Graph& graph, const std::string& node) -> thumbnails::FieldPreviewJob
{
    const auto program = field::Compile(graph, node);
    REQUIRE(program.error.empty());
    auto uniforms = field::UniformValues(program, graph, {});
    const std::string function = field::FunctionGlsl(program, "gvField");
    return thumbnails::WithRange(
        thumbnails::MakeFieldPreviewJob("scene/" + node, program, function, uniforms));
}

} // namespace

TEST_CASE("field preview: Noise draws a greyscale picture with dark and light in it", "[previews]")
{
    REQUIRE_GL();
    model::Graph graph;
    const std::string noise = model::AddNode(graph, model::NodeType::Noise, 0.f, 0.f);
    thumbnails::FieldPreviewShaders shaders;
    std::string error;
    const auto pixels = Draw(shaders, JobOf(graph, noise), error);
    REQUIRE(error.empty());

    int darkest = 255;
    int lightest = 0;
    bool grey = true;
    for (size_t i = 0; i < pixels.size(); i += 4)
    {
        grey = grey && pixels[i] == pixels[i + 1] && pixels[i] == pixels[i + 2];
        darkest = std::min<int>(darkest, pixels[i]);
        lightest = std::max<int>(lightest, pixels[i]);
    }
    CHECK(grey);
    CHECK(darkest < 40);   // its own range: from about black...
    CHECK(lightest > 215); // ...to about white
    CHECK(pixels[3] == 255);
}

TEST_CASE("field preview: a function that doesn't compile is reported, not drawn", "[previews]")
{
    REQUIRE_GL();
    thumbnails::FieldPreviewShaders shaders;
    std::string error;
    Draw(shaders, {.key = "broken", .function = "vec4 gvField(vec3 p) { return nonsense; }\n"},
         error);
    CHECK_FALSE(error.empty());
}

TEST_CASE("field preview: new settings' values reuse the shader; an unused one is freed",
          "[previews]")
{
    REQUIRE_GL();
    model::Graph graph;
    const std::string noise = model::AddNode(graph, model::NodeType::Noise, 0.f, 0.f);
    thumbnails::FieldPreviewShaders shaders;
    std::string error;
    Draw(shaders, JobOf(graph, noise), error);

    for (float seed : {2.f, 30.f, 400.f})
    {
        model::ParamsOf<model::NoiseParams>(*graph.Find(noise)).seed = seed;
        Draw(shaders, JobOf(graph, noise), error);
    }
    CHECK(shaders.ShaderCount() == 1);

    shaders.ForgetUnused(100.0, 30.0);
    CHECK(shaders.ShaderCount() == 0);
}
