// The shader that runs built-in effects, and the walk through a branch's steps (effects, ISF
// shaders, Blends, Cameras, fields, Images, Texts) on a lane, each step its own profiler zone. An
// ISF shader's or a Blend's picture inputs after the first are drawn from their own paths just
// before it.

#include "engine/VideoChain.hpp"

#include "common/Profiler.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/FullScreenShader.hpp"
#include "engine/NodeCostMeter.hpp"
#include "engine/NodeCosts.hpp"
#include "engine/StepPictures.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace gv::engine {

namespace {

// The effect chain: every pass in order, each running its node type's shader (NodeDef::shader).
auto ChainShader() -> std::string
{
    std::string source = R"GLSL(#version 330 core
uniform sampler2D uVideo;
uniform int uCount;
uniform int uType[16];
uniform vec4 uParam[16];
uniform vec4 uMore[16];
uniform int uFlag[16];
uniform bool uKeepsAlpha;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    const vec3 lumaWeights = vec3(0.299, 0.587, 0.114);
    vec4 texel = texture(uVideo, vUv);
    vec3 color = texel.rgb;
    float alpha = uKeepsAlpha ? texel.a : 1.0;
    for (int i = 0; i < uCount; ++i)
    {
        vec4 param = uParam[i];
        vec4 more = uMore[i];
        bool flag = uFlag[i] != 0;
)GLSL";
    const char* keyword = "if";
    for (const auto& def : model::NodeDefs())
    {
        if (def.shader == nullptr)
            continue;
        source += std::string("        ") + keyword + " (uType[i] == " + std::to_string(static_cast<int>(def.type)) + ")\n        {\n            " +
                  def.shader + "\n        }\n";
        keyword = "else if";
    }
    source += R"GLSL(    }
    fragColor = vec4(clamp(color, 0.0, 1.0), alpha);
}
)GLSL";
    return source;
}

constexpr const char* kCompositeShader = R"GLSL(#version 330 core
uniform sampler2D uTexture;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    fragColor = texture(uTexture, vUv);
}
)GLSL";

// An Image node's picture, placed on the canvas (ImagePlacement); outside it, transparent black.
// The image's top row is at v = 0, so rows are read upside down.
constexpr const char* kImageShader = R"GLSL(#version 330 core
uniform sampler2D uImage;
uniform vec4 uPlacement;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec2 uv = vUv * uPlacement.xy + uPlacement.zw;
    bool outside = any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)));
    fragColor = outside ? vec4(0.0) : texture(uImage, vec2(uv.x, 1.0 - uv.y));
}
)GLSL";

// One line of a Text node: a quad on the frame (uQuad: left, bottom, right, top, 0..1) showing its
// part of the letters' mask (uPart: the same sides, from the mask's top row).
constexpr const char* kTextVertexShader = R"GLSL(#version 330 core
uniform vec4 uQuad;
uniform vec4 uPart;
out vec2 vUv;
void main()
{
    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    vUv = mix(uPart.xy, uPart.zw, corner);
    gl_Position = vec4(mix(uQuad.xy, uQuad.zw, corner) * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// Black where there's no ink, so a shader that ignores transparency sees letters and not a block.
constexpr const char* kTextShader = R"GLSL(#version 330 core
uniform sampler2D uMask;
uniform vec3 uColour;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    float ink = texture(uMask, vUv).r;
    fragColor = ink > 0.0 ? vec4(uColour, ink) : vec4(0.0);
}
)GLSL";

// What a Feedback kept, limited to 0..1: a loop that adds more each frame stops at white, and fades
// again once it adds less. A pixel that isn't a number, from dividing by zero in some shader, would
// never leave the loop: it's black.
constexpr const char* kFeedbackShader = R"GLSL(#version 330 core
uniform sampler2D uPicture;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec4 kept = texture(uPicture, vUv);
    bool isNumber = !any(isnan(kept));
    fragColor = isNumber ? clamp(kept, 0.0, 1.0) : vec4(0.0);
}
)GLSL";

// A picture made much smaller: 4 x 4 samples spread over what each pixel covers. See-through
// samples weigh less, so an edge keeps the colour of its solid side.
constexpr const char* kSmallShader = R"GLSL(#version 330 core
uniform sampler2D uPicture;
uniform bool uOpaque;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec2 pixel = vec2(dFdx(vUv.x), dFdy(vUv.y));
    vec4 sum = vec4(0.0);
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            vec2 offset = (vec2(x, y) + 0.5) / 4.0 - 0.5;
            vec4 texel = texture(uPicture, vUv + offset * pixel);
            float alpha = uOpaque ? 1.0 : clamp(texel.a, 0.0, 1.0);
            sum += vec4(texel.rgb * alpha, alpha);
        }
    }
    fragColor = vec4(sum.rgb / max(sum.a, 0.0001), sum.a / 16.0);
}
)GLSL";

/// The chain shader's uniform arrays for up to kMaxPasses passes, in order.
struct ChainUniforms {
    int count{0};
    std::array<GLint, VideoChain::kMaxPasses> types{};
    std::array<GLfloat, VideoChain::kMaxPasses * 4> params{}; //!< uParam: a, b, more[0], more[1].
    std::array<GLfloat, VideoChain::kMaxPasses * 4> more{};   //!< uMore: more[2..5].
    std::array<GLint, VideoChain::kMaxPasses> flags{};
};

auto PackChainUniforms(const std::vector<EffectPass>& passes) -> ChainUniforms
{
    ChainUniforms uniforms;
    uniforms.count = std::min(static_cast<int>(passes.size()), VideoChain::kMaxPasses);

    for (size_t i = 0; i < static_cast<size_t>(uniforms.count); ++i)
    {
        const EffectPass& pass = passes[i];
        const std::array<float, 4> param = {pass.a, pass.b, pass.more[0], pass.more[1]};
        std::copy(param.begin(), param.end(), uniforms.params.begin() + i * 4);
        std::copy(pass.more.begin() + 2, pass.more.end(), uniforms.more.begin() + i * 4);
        uniforms.types[i] = static_cast<GLint>(pass.type);
        uniforms.flags[i] = pass.flag ? 1 : 0;
    }

    return uniforms;
}

} // namespace

VideoChain::VideoChain()
{
    m_chainProgram = LinkFullScreenShader(ChainShader().c_str());
    m_videoLocation = glGetUniformLocation(m_chainProgram, "uVideo");
    m_countLocation = glGetUniformLocation(m_chainProgram, "uCount");
    m_typeLocation = glGetUniformLocation(m_chainProgram, "uType[0]");
    m_paramLocation = glGetUniformLocation(m_chainProgram, "uParam[0]");
    m_moreLocation = glGetUniformLocation(m_chainProgram, "uMore[0]");
    m_flagLocation = glGetUniformLocation(m_chainProgram, "uFlag[0]");
    m_keepsAlphaLocation = glGetUniformLocation(m_chainProgram, "uKeepsAlpha");
    m_compositeProgram = LinkFullScreenShader(kCompositeShader);
    m_compositeTextureLocation = glGetUniformLocation(m_compositeProgram, "uTexture");
    m_smallProgram = LinkFullScreenShader(kSmallShader);
    m_smallPictureLocation = glGetUniformLocation(m_smallProgram, "uPicture");
    m_smallOpaqueLocation = glGetUniformLocation(m_smallProgram, "uOpaque");
    m_imageProgram = LinkFullScreenShader(kImageShader);
    m_imageTextureLocation = glGetUniformLocation(m_imageProgram, "uImage");
    m_imagePlacementLocation = glGetUniformLocation(m_imageProgram, "uPlacement");
    m_textProgram = LinkShader(kTextVertexShader, kTextShader);
    m_textMaskLocation = glGetUniformLocation(m_textProgram, "uMask");
    m_textQuadLocation = glGetUniformLocation(m_textProgram, "uQuad");
    m_textPartLocation = glGetUniformLocation(m_textProgram, "uPart");
    m_textColourLocation = glGetUniformLocation(m_textProgram, "uColour");
    m_feedbackProgram = LinkFullScreenShader(kFeedbackShader);
    m_feedbackPictureLocation = glGetUniformLocation(m_feedbackProgram, "uPicture");
    gl::GenVertexArrays(1, &m_vao);
}

VideoChain::~VideoChain()
{
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteProgram(m_chainProgram);
    gl::DeleteProgram(m_compositeProgram);
    gl::DeleteProgram(m_smallProgram);
    gl::DeleteProgram(m_imageProgram);
    gl::DeleteProgram(m_textProgram);
    gl::DeleteProgram(m_feedbackProgram);
}

void VideoChain::Run(GLuint video,
                     const std::vector<EffectPass>& passes,
                     GLuint fbo,
                     int width,
                     int height,
                     bool keepsAlpha)
{
    const ChainUniforms uniforms = PackChainUniforms(passes);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(m_chainProgram);
    glUniform1i(m_videoLocation, 0);
    glUniform1i(m_countLocation, uniforms.count);
    glUniform1i(m_keepsAlphaLocation, keepsAlpha ? 1 : 0);

    if (uniforms.count > 0)
    {
        glUniform1iv(m_typeLocation, uniforms.count, uniforms.types.data());
        glUniform4fv(m_paramLocation, uniforms.count, uniforms.params.data());
        glUniform4fv(m_moreLocation, uniforms.count, uniforms.more.data());
        glUniform1iv(m_flagLocation, uniforms.count, uniforms.flags.data());
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, video);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto CompileIsf(IsfPrograms& programs, const std::shared_ptr<const isf::IsfShader>& shader,
                const std::shared_ptr<const isf::IsfShader>& lastGood) -> std::string
{
    if (programs.contains(shader))
        return {};
    auto program = std::make_shared<isf::IsfProgram>(*shader);
    std::string error = program->Ok() ? std::string() : program->Error().empty() ? "it didn't compile" : program->Error();
    if (!program->Ok() && lastGood != nullptr)
    {
        if (const auto good = programs.find(lastGood); good != programs.end() && good->second->Ok())
            program = good->second;
    }
    programs.emplace(shader, std::move(program));
    return error;
}

namespace {

/// False for an ISF shader without a working program.
auto CanDraw(const VideoStep& step, const IsfPrograms& programs) -> bool
{
    if (!step.isf)
        return true;

    const auto program = programs.find(step.isf->shader);
    return program != programs.end() && program->second->Ok();
}

void ClearToTransparent(GLuint fbo)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/// The steps that draw: an ISF shader without a working program is left out. `plain` (the video
/// as it is, opaque as the effects make it) goes first when none is left, or when an opaque
/// branch starts with an ISF shader.
auto StepsToDraw(const std::vector<VideoStep>& steps,
                 const IsfPrograms& programs,
                 bool opaque,
                 const VideoStep* plain) -> std::vector<const VideoStep*>
{
    std::vector<const VideoStep*> drawn;

    for (const auto& step : steps)
    {
        if (CanDraw(step, programs))
            drawn.push_back(&step);
    }

    const bool needsPlain = drawn.empty() || (opaque && drawn.front()->isf);
    if (needsPlain)
        drawn.insert(drawn.begin(), plain);

    return drawn;
}

} // namespace

void VideoChain::RunSteps(GLuint video,
                          const std::vector<VideoStep>& steps,
                          const IsfPrograms& programs,
                          IsfNodeBuffers& buffers,
                          const isf::IsfClock& clock,
                          RenderTarget target,
                          RenderTarget scratch,
                          int width,
                          int height,
                          bool opaque)
{
    const VideoStep plain;
    const std::vector<const VideoStep*> drawn = StepsToDraw(steps, programs, opaque, &plain);
    const StepContext context{programs, buffers, clock, width, height};
    GLuint input = video;

    for (size_t i = 0; i < drawn.size(); ++i)
    {
        // Alternate so that the last step lands in `target`.
        const bool landsInTarget = (drawn.size() - 1 - i) % 2 == 0;
        const RenderTarget out = landsInTarget ? target : scratch;

        const PictureAlpha inputAlpha = i == 0 ? PictureAlpha::Opaque : PictureAlpha::SeeThrough;

        DrawStep(*drawn[i], input, inputAlpha, out.fbo, context);
        CopyStepPictures(*drawn[i], input, out.texture, context);
        input = out.texture;
    }
}

void VideoChain::CopyStepPictures(const VideoStep& step,
                                  GLuint input,
                                  GLuint output,
                                  const StepContext& context)
{
    if (m_pictures == nullptr || !m_pictures->WantsAny())
        return;

    const std::vector<std::string> nodes = StepNodes(step);

    if (nodes.empty())
        return; // the video as it is, which no node drew

    // Effects in one pass only leave the last one's picture behind.
    for (size_t i = 0; i + 1 < nodes.size(); ++i)
    {
        if (m_pictures->Wants(nodes[i]))
            CopyFusedEffect(step, i, input, context);
    }

    m_pictures->Copy(nodes.back(), output, PictureAlpha::SeeThrough);
}

void VideoChain::CopyFusedEffect(const VideoStep& step,
                                 size_t index,
                                 GLuint input,
                                 const StepContext& context)
{
    const auto end = step.effects.begin() + static_cast<std::ptrdiff_t>(index) + 1;
    const std::vector<EffectPass> upToIt(step.effects.begin(), end);
    const size_t takenBefore = ImageTargets().Taken();
    const RenderTarget picture = ImageTargets().Take(context.width, context.height);

    Run(input, upToIt, picture.fbo, context.width, context.height, step.keepsAlpha);
    m_pictures->Copy(step.effectNodes[index], picture.texture, PictureAlpha::SeeThrough);
    ImageTargets().GiveBackTo(takenBefore);
}

void VideoChain::DrawStep(const VideoStep& step,
                          GLuint input,
                          PictureAlpha inputAlpha,
                          GLuint fbo,
                          const StepContext& context)
{
    if (step.isf)
        return DrawIsfStep(step, input, fbo, context);

    if (step.blend)
        return DrawBlendStep(step, {input, inputAlpha}, fbo, context);

    if (step.camera)
        return DrawCameraStep(step, fbo, context);

    const NodeCostMeter::Step cost(m_costs, "Lane step", step);

    if (step.field)
        return DrawFieldStep(*step.field, fbo, context);

    if (step.image)
        return DrawImageStep(*step.image, fbo, context);

    if (step.text)
        return DrawTextStep(*step.text, fbo, context);

    if (step.feedback)
        return DrawFeedbackStep(*step.feedback, fbo, context);

    if (step.place)
        return DrawPlaceStep(*step.place, input, inputAlpha, fbo, context);

    if (step.push)
        return DrawPushStep(*step.push, input, inputAlpha, fbo, context);

    GV_ZONE("Lane step: effects");
    Run(input, step.effects, fbo, context.width, context.height, step.keepsAlpha);
}

void VideoChain::DrawIsfStep(const VideoStep& step,
                             GLuint input,
                             GLuint fbo,
                             const StepContext& context)
{
    const IsfStep& isf = *step.isf;
    isf::IsfBuffers& buffers = context.buffers[isf.node];
    const size_t takenBefore = ImageTargets().Taken();
    std::map<std::string, GLuint> images;

    // Before the shader's own timing starts: their steps are timed as nodes of their own, and GPU
    // timers can't nest. Drawn this frame already, the shader shows that picture and reads none.
    if (!buffers.HasDrawn(context.clock))
        images = DrawImageInputs(isf, input, context);

    {
        const NodeCostMeter::Step cost(m_costs, "Lane step", step);
        profiler::Zone zone("Lane step: ISF shader");
        zone.Describe(isf.node);

        buffers.Render(*context.programs.at(isf.shader), std::move(images), isf.values,
                       context.clock, fbo, context.width, context.height, isf.divisor);
    }

    // Drawn: its inputs' targets are free for the next shader's.
    ImageTargets().GiveBackTo(takenBefore);
}

void VideoChain::DrawBlendStep(const VideoStep& step,
                               PictureBlender::Picture input,
                               GLuint fbo,
                               const StepContext& context)
{
    const BlendStep& blend = *step.blend;
    const bool startsPicture = blend.images.size() == 2;
    const size_t takenBefore = ImageTargets().Taken();

    // Before the Blend's own timing starts: their steps are timed as nodes of their own, and GPU
    // timers can't nest.
    const PictureBlender::Picture a =
        startsPicture ? PictureOfBranch(blend.images.front(), context) : input;
    const PictureBlender::Picture b = PictureOfBranch(blend.images.back(), context);

    {
        const NodeCostMeter::Step cost(m_costs, "Lane step", step);
        profiler::Zone zone("Lane step: blend");
        zone.Describe(blend.node);

        m_blender.Draw(a, b, blend.settings, fbo, context.width, context.height);
    }

    ImageTargets().GiveBackTo(takenBefore);
}

auto VideoChain::PictureOfBranch(const ImageBranch& branch, const StepContext& context)
    -> PictureBlender::Picture
{
    if (branch.feed == Feed::Nothing)
        return {};

    const bool drawsSteps = !branch.steps.empty();

    if (drawsSteps)
        return {DrawImageBranch(branch, context), PictureAlpha::SeeThrough};

    return {TextureFeeding(branch), PictureAlpha::Opaque};
}

auto VideoChain::DrawImageInputs(const IsfStep& isf, GLuint input, const StepContext& context)
    -> std::map<std::string, GLuint>
{
    std::map<std::string, GLuint> images;
    const auto inputs = model::IsfImageInputs(*isf.shader);

    if (!inputs.empty())
        images[inputs.front()->name] = input;

    for (const ImageBranch& branch : isf.images)
        images[branch.input] = DrawImageBranch(branch, context);

    return images;
}

auto VideoChain::DrawImageBranch(const ImageBranch& branch, const StepContext& context) -> GLuint
{
    const bool startsPicture = StartsPicture(branch.steps);
    const bool readsPreset = branch.feed == Feed::Step;
    const GLuint start = startsPicture ? 0 : TextureFeeding(branch);
    const bool videoAsItIs = start != 0 && !readsPreset && branch.steps.empty();

    if (videoAsItIs)
        return start;

    const RenderTarget picture = ImageTargets().Take(context.width, context.height);
    DrawBranchInto(branch, picture, context);
    return picture.texture;
}

void VideoChain::DrawBranchInto(const ImageBranch& branch,
                                RenderTarget picture,
                                const StepContext& context)
{
    const bool startsPicture = StartsPicture(branch.steps);
    const bool readsPreset = branch.feed == Feed::Step;
    const GLuint start = startsPicture ? 0 : TextureFeeding(branch);
    const bool drawsStart = startsPicture && CanDraw(branch.steps.front(), context.programs);

    // As the web player does: an input with nothing to show reads transparent black.
    if (start == 0 && !drawsStart)
        return ClearToTransparent(picture.fbo);

    // Steps inside may be ISF shaders with image inputs of their own: they take targets after these.
    // A shader reading a preset's frame reads an opaque copy, one more step (StepsToDraw).
    const bool copiesFrame = readsPreset && !branch.steps.empty() && branch.steps.front().isf;
    const bool needsScratch = branch.steps.size() > 1 || copiesFrame;
    const RenderTarget scratch =
        needsScratch ? ImageTargets().Take(context.width, context.height) : RenderTarget{};
    RunSteps(start, branch.steps, context.programs, context.buffers, context.clock, picture,
             scratch, context.width, context.height, readsPreset);
}

auto VideoChain::DrawMaterialPicture(const ImageBranch& branch, const StepContext& context)
    -> GLuint
{
    const auto drawn = m_materialPictures.find(branch.materialPicture);

    if (drawn != m_materialPictures.end())
        return drawn->second;

    const RenderTarget picture = m_materialTargets.Take(context.width, context.height);
    const size_t takenBefore = ImageTargets().Taken();
    DrawBranchInto(branch, picture, context);
    ImageTargets().GiveBackTo(takenBefore);

    glBindTexture(GL_TEXTURE_2D, picture.texture);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);

    m_materialPictures[branch.materialPicture] = picture.texture;
    return picture.texture;
}

auto VideoChain::DrawMaterialPictures(const CameraStep& camera, const StepContext& context)
    -> scene3d::PictureTextures
{
    scene3d::PictureTextures pictures;

    for (const ImageBranch& branch : camera.images)
    {
        // With nothing to show, its objects have their plain colour.
        if (branch.feed != Feed::Nothing)
            pictures[branch.input] = DrawMaterialPicture(branch, context);
    }
    return pictures;
}

auto VideoChain::TextureFeeding(const ImageBranch& branch) const -> GLuint
{
    if (branch.feed == Feed::Video)
        return FrameOf(m_videos, branch.source);

    const auto step = static_cast<size_t>(branch.step);
    const bool hasFrame = branch.feed == Feed::Step && step < m_presetFrames.size();

    return hasFrame ? m_presetFrames[step] : 0;
}

void VideoChain::MoveParticles(const scene3d::Scene& scene, const StepContext& context)
{
    for (const scene3d::ParticleStream& stream : scene.particles)
        context.buffers.particles[stream.nodeId].Advance(stream, context.clock.timeDelta,
                                                         context.clock.frame);
}

void VideoChain::DrawCameraStep(const VideoStep& step, GLuint fbo, const StepContext& context)
{
    const CameraStep& camera = *step.camera;
    scene3d::CameraRenderer& renderer = context.buffers.cameras[camera.node];

    // Before the Camera's own timing starts: their steps are timed as nodes of their own, and GPU
    // timers can't nest.
    renderer.ShowPictures(DrawMaterialPictures(camera, context));

    const NodeCostMeter::Step cost(m_costs, "Lane step", step);
    profiler::Zone zone("Lane step: 3D camera");
    zone.Describe(camera.node);

    MoveParticles(camera.scene, context);
    renderer.DrawParticlesFrom(&context.buffers.particles);
    renderer.Draw(camera.scene, context.clock.timeDelta, context.clock.frame, fbo, context.width,
                  context.height, camera.divisor);
}

void VideoChain::DrawFieldStep(const FieldStep& field, GLuint fbo, const StepContext& context)
{
    profiler::Zone zone("Lane step: field");
    zone.Describe(field.node);

    FieldPicture& picture = context.buffers.fields[field.node];
    picture.Fly(field, context.clock.timeDelta, context.clock.frame);
    picture.Draw(field, fbo, context.width, context.height);
}

void VideoChain::DrawImageStep(const ImageStep& image, GLuint fbo, const StepContext& context)
{
    profiler::Zone zone("Lane step: image");
    zone.Describe(image.node);

    const bool hasFile = m_images != nullptr && !image.path.empty();
    const ImageTextures::Texture texture =
        hasFile ? m_images->TextureFor(image.path) : ImageTextures::Texture{};

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, context.width, context.height);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (texture.texture != 0)
    {
        const ImagePlacement placement =
            PlaceImage(image.fit, texture.width, texture.height, context.width, context.height);
        DrawPlacedImage(texture, placement);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VideoChain::DrawPlacedImage(const ImageTextures::Texture& texture,
                                 const ImagePlacement& placement)
{
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(m_imageProgram);
    glUniform1i(m_imageTextureLocation, 0);
    glUniform4f(m_imagePlacementLocation, placement.scaleX, placement.scaleY, placement.offsetX,
                placement.offsetY);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture.texture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

void VideoChain::DrawTextStep(const TextStep& text, GLuint fbo, const StepContext& context)
{
    profiler::Zone zone("Lane step: text");
    zone.Describe(text.node);

    TextPicture& picture = context.buffers.texts[text.node];
    const std::vector<TextQuad> quads = picture.PlaceLines(
        text.look, context.clock.time, context.width, context.height, m_waitsForLetters);

    ClearToTransparent(fbo);

    if (quads.empty())
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, context.width, context.height);
    DrawTextLines(text, picture.Texture(), quads, context);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VideoChain::DrawTextLines(const TextStep& text,
                               GLuint mask,
                               const std::vector<TextQuad>& quads,
                               const StepContext& context)
{
    const auto width = static_cast<float>(context.width);
    const auto height = static_cast<float>(context.height);

    // Lines close enough to overlap keep the ink of both.
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_MAX);
    glUseProgram(m_textProgram);
    glUniform1i(m_textMaskLocation, 0);
    glUniform3f(m_textColourLocation, text.look.red, text.look.green, text.look.blue);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mask);
    glBindVertexArray(m_vao);

    for (const TextQuad& quad : quads)
    {
        glUniform4f(m_textQuadLocation, quad.left / width, quad.bottom / height, quad.right / width,
                    quad.top / height);
        glUniform4f(m_textPartLocation, 0.0f, quad.maskBottom, quad.maskRight, quad.maskTop);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_BLEND);
}

void VideoChain::DrawFeedbackStep(const FeedbackStep& feedback,
                                  GLuint fbo,
                                  const StepContext& context)
{
    profiler::Zone zone("Lane step: feedback");
    zone.Describe(feedback.node);

    const auto kept = context.buffers.kept.find(feedback.node);
    const GLuint picture = kept != context.buffers.kept.end() ? kept->second.LastFrame() : 0;

    if (picture == 0)
        return ClearToTransparent(fbo);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, context.width, context.height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(m_feedbackProgram);
    glUniform1i(m_feedbackPictureLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VideoChain::KeepPicture(const ImageBranch& branch,
                             const IsfPrograms& programs,
                             IsfNodeBuffers& buffers,
                             const isf::IsfClock& clock,
                             int width,
                             int height)
{
    GV_ZONE("Lane: feedback input");
    const RenderTarget kept = buffers.kept[branch.input].ThisFrame(width, height);

    m_isKeeping = true;
    const size_t takenBefore = m_keptTargets.Taken();
    DrawBranchInto(branch, kept, {programs, buffers, clock, width, height});
    m_keptTargets.GiveBackTo(takenBefore);
    m_isKeeping = false;
}

void VideoChain::DrawPlaceStep(const PlaceStep& place,
                               GLuint input,
                               PictureAlpha inputAlpha,
                               GLuint fbo,
                               const StepContext& context)
{
    profiler::Zone zone("Lane step: place picture");
    zone.Describe(place.node);

    m_placer.Draw(input, inputAlpha, place.settings, fbo, context.width, context.height);
}

void VideoChain::DrawPushStep(const PushStep& push,
                              GLuint input,
                              PictureAlpha inputAlpha,
                              GLuint fbo,
                              const StepContext& context)
{
    profiler::Zone zone("Lane step: push picture");
    zone.Describe(push.node);

    const auto shader = context.buffers.pushes.find(push.node);

    if (shader == context.buffers.pushes.end())
    {
        const bool keepsAlpha = inputAlpha == PictureAlpha::SeeThrough;
        return Run(input, {}, fbo, context.width, context.height, keepsAlpha);
    }

    shader->second->Draw(input, inputAlpha, push, fbo, context.width, context.height);
}

void VideoChain::DrawPicture(GLuint video, const std::vector<VideoStep>& steps, const IsfPrograms& programs, IsfNodeBuffers& buffers,
                             const isf::IsfClock& clock,
                             RenderTarget picture, RenderTarget scratch, GLuint fbo, int width, int height, bool opaque)
{
    RunSteps(video, steps, programs, buffers, clock, picture, scratch, width, height, opaque);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    Composite(picture.texture);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VideoChain::DrawSmall(GLuint picture, bool opaque, GLuint fbo, int width, int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(m_smallProgram);
    glUniform1i(m_smallPictureLocation, 0);
    glUniform1i(m_smallOpaqueLocation, opaque ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VideoChain::Composite(GLuint texture)
{
    glUseProgram(m_compositeProgram);
    glUniform1i(m_compositeTextureLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    // Colour over the frame; the frame's alpha stays as it was.
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

} // namespace gv::engine
