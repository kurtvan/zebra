// Draws a picture's path on a lane: built-in effects fused into one pass, ISF shaders (each image
// input after the first drawn from its own path first), Cameras, fields, Images and Texts.
#pragma once

#include "engine/FieldPicture.hpp"
#include "engine/ImageTextures.hpp"
#include "engine/KeptPicture.hpp"
#include "engine/PictureBlender.hpp"
#include "engine/PicturePlacer.hpp"
#include "engine/PicturePusher.hpp"
#include "engine/RenderPlan.hpp"
#include "engine/TargetStack.hpp"
#include "engine/TextPicture.hpp"
#include "isf/IsfBuffers.hpp"
#include "isf/IsfProgram.hpp"
#include "scene3d/CameraRenderer.hpp"
#include "scene3d/FieldSurfacesPass.hpp"
#include "scene3d/ParticlesPass.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gv::engine {

class NodeCostMeter;
class StepPictures;

/// The frame of each video a scene shows, by its Video node's id. One with no frame isn't there.
using VideoTextures = std::map<std::string, GLuint>;

/// The frame of Video node `node`; 0: none.
inline auto FrameOf(const VideoTextures& videos, const std::string& node) -> GLuint
{
    const auto found = videos.find(node);
    return found != videos.end() ? found->second : 0;
}

/// The compiled ISF shaders a lane draws with, by parsed file (IsfStep::shader). Versions of a file that don't
/// compile can share an earlier version's program (CompileIsf).
using IsfPrograms = std::map<std::shared_ptr<const isf::IsfShader>, std::shared_ptr<isf::IsfProgram>>;

/// Compiles `shader` into `programs`, unless it's there already. When it doesn't compile but `lastGood` (an
/// earlier version of the same file) has a working program, `shader` is drawn with that one, so a bad edit
/// keeps the old version on screen. Returns the compiler's message, or "" when it compiled.
auto CompileIsf(IsfPrograms& programs, const std::shared_ptr<const isf::IsfShader>& shader,
                const std::shared_ptr<const isf::IsfShader>& lastGood = nullptr) -> std::string;

/// The buffers of a loaded scene's ISF nodes, by node id (IsfStep::node): made when the scene is prepared, kept
/// while it stays loaded and freed with it. Its Cameras' drawing (meshes, depth, how far they've flown) is kept
/// the same way, by node id (CameraStep::node), and so are each Draw field's and Raymarch's (FieldStep::node) and each Text's letters (TextStep::node).
/// What each Feedback keeps is there too (FeedbackStep::node).
struct IsfNodeBuffers : std::map<std::string, isf::IsfBuffers>
{
    std::map<std::string, scene3d::CameraRenderer> cameras;
    std::map<std::string, FieldPicture> fields;
    scene3d::ParticleSystems particles; //!< Each shared by the Cameras that see it.
    std::map<std::string, TextPicture> texts;
    std::map<std::string, KeptPicture> kept;
    /// Each Push picture's shader, the last that linked. Without one its picture passes through.
    std::map<std::string, std::shared_ptr<PicturePushShader>> pushes;
};

/// Runs a video branch's effects (contrast, saturation, luma gate, mix) in one draw, and composites finished
/// branches over a frame.
///
/// Run writes a straight-alpha image, which projectM then only blends in (patch 0002) or Composite draws on
/// top. The colour passes leave values unclamped; the gate and the end of the chain clamp, so a chain of
/// contrast, saturation, gate and mix is exactly the math of the old feedback blend and overlay shaders.
/// Created, used and destroyed on one lane's thread with its context current.
class VideoChain
{
public:
    static constexpr int kMaxPasses = 16; //!< Passes beyond this are ignored.

    VideoChain();
    ~VideoChain();

    VideoChain(const VideoChain&) = delete;
    auto operator=(const VideoChain&) -> VideoChain& = delete;

    /// Draws `video` (bottom-up GL_TEXTURE_2D) through `passes` into all of `fbo` (width x height), replacing
    /// its contents. The video's own alpha is ignored, unless `keepsAlpha`. Leaves blending off and
    /// framebuffer 0 bound.
    void Run(GLuint video,
             const std::vector<EffectPass>& passes,
             GLuint fbo,
             int width,
             int height,
             bool keepsAlpha = false);

    /// Draws `video` through a branch's `steps` into all of `target` (width x height), ping-ponging through
    /// `scratch` between steps (it may be empty when no step is an ISF shader). An ISF step whose program is
    /// missing from `programs` or didn't compile passes its input through; one that draws runs all its passes
    /// with its node's entry in `buffers` (made if missing). A Camera step draws with its node's entry in `buffers.cameras`, a Draw field or Raymarch with its entry in `buffers.fields`, an Image with its file's texture (DrawImagesFrom). A Blend first in line reads `video` as opaque, as the effects do. With `opaque` (the input is a preset's frame, whose
    /// alpha means nothing), an ISF shader first in line reads it opaque, as the effects do. Leaves framebuffer 0 bound.
    void RunSteps(GLuint video,
                  const std::vector<VideoStep>& steps,
                  const IsfPrograms& programs,
                  IsfNodeBuffers& buffers,
                  const isf::IsfClock& clock,
                  RenderTarget target,
                  RenderTarget scratch,
                  int width,
                  int height,
                  bool opaque = false);

    /// A scene with no preset: draws `video` (0 for none, as with a generator) through `steps` into `picture`
    /// (RunSteps), then that over black into all of `fbo`, so what effects make see-through shows black. Leaves
    /// framebuffer 0 bound.
    void DrawPicture(GLuint video, const std::vector<VideoStep>& steps, const IsfPrograms& programs, IsfNodeBuffers& buffers,
                     const isf::IsfClock& clock,
                     RenderTarget picture, RenderTarget scratch, GLuint fbo, int width, int height, bool opaque = false);

    /// Draws what Feedback node `branch.input` shows on the next frame into its entry in
    /// `buffers.kept` (made if missing). The pictures on the way are in floats too, but for an ISF
    /// shader's own. Until KeptPicture::EndFrame, its FeedbackSteps show the last frame's.
    void KeepPicture(const ImageBranch& branch,
                     const IsfPrograms& programs,
                     IsfNodeBuffers& buffers,
                     const isf::IsfClock& clock,
                     int width,
                     int height);

    /// Alpha-blends `texture` (straight alpha) over the bound framebuffer's viewport, keeping its alpha.
    void Composite(GLuint texture);

    /// Draws all of `picture` into all of `fbo` (width x height), much smaller, averaging what each
    /// pixel covers so thin lines don't flicker. Straight alpha; `opaque`: its alpha means nothing.
    /// Leaves framebuffer 0 bound.
    void DrawSmall(GLuint picture, bool opaque, GLuint fbo, int width, int height);

    /// Draws Image steps with `images`' textures (null: they draw transparent black).
    void DrawImagesFrom(ImageTextures* images)
    {
        m_images = images;
    }

    /// Whether a frame waits for the Text letters it needs (a render: which frame they change on
    /// can't depend on how fast they're drawn) or shows the last ones meanwhile (live).
    void WaitForLetters(bool wait)
    {
        m_waitsForLetters = wait;
    }

    /// Before drawing a scene's frame: the paths into its steps' ImageBranches start from
    /// `videos`, or from the frames AddPresetFrame gives from then on.
    void StartFrame(VideoTextures videos)
    {
        m_videos = std::move(videos);
        m_presetFrames.clear();
        m_materialPictures.clear();
        m_materialTargets.GiveBackTo(0);
    }

    /// The finished frame of the scene's next preset, in RenderProgram::steps order.
    void AddPresetFrame(GLuint texture)
    {
        m_presetFrames.push_back(texture);
    }

    /// Times each step's nodes on `meter` (null: none), while it measures a frame.
    void MeasureStepsWith(NodeCostMeter* meter)
    {
        m_costs = meter;
    }

    /// Copies each drawn step's picture with `pictures` (null: none), when the canvas asked for it.
    void CopyStepsWith(StepPictures* pictures)
    {
        m_pictures = pictures;
    }

private:
    /// What every step of one RunSteps draws with.
    struct StepContext
    {
        const IsfPrograms& programs;
        IsfNodeBuffers& buffers;
        const isf::IsfClock& clock;
        int width;
        int height;
    };

    /// Draws one step from `input` into `fbo`, as its own profiler zone. `inputAlpha`: only a
    /// Blend, a Place picture and a Push picture ask.
    void DrawStep(const VideoStep& step,
                  GLuint input,
                  PictureAlpha inputAlpha,
                  GLuint fbo,
                  const StepContext& context);
    /// The pictures of the nodes of `step`, just drawn from `input` into `output`, for the canvas.
    void CopyStepPictures(const VideoStep& step,
                          GLuint input,
                          GLuint output,
                          const StepContext& context);
    /// The picture of the effect at `index` of a step whose effects run in one pass: draws them up
    /// to it.
    void
    CopyFusedEffect(const VideoStep& step, size_t index, GLuint input, const StepContext& context);
    void DrawIsfStep(const VideoStep& step, GLuint input, GLuint fbo, const StepContext& context);
    void DrawBlendStep(const VideoStep& step,
                       PictureBlender::Picture input,
                       GLuint fbo,
                       const StepContext& context);
    /// `branch`'s picture for a Blend: the video or a preset's frame as it is, opaque, or what its
    /// steps draw.
    auto PictureOfBranch(const ImageBranch& branch, const StepContext& context)
        -> PictureBlender::Picture;
    /// Each image input's texture by name: `input` for the first, the others drawn from their
    /// paths into targets taken from m_imageTargets.
    auto DrawImageInputs(const IsfStep& isf, GLuint input, const StepContext& context)
        -> std::map<std::string, GLuint>;
    /// The texture with `branch`'s picture: drawn into a target of its own, unless it's the video as
    /// it is. Transparent black when it has nothing to show.
    auto DrawImageBranch(const ImageBranch& branch, const StepContext& context) -> GLuint;
    /// Draws `branch`'s picture into all of `picture`: transparent black when it has nothing to
    /// show.
    void
    DrawBranchInto(const ImageBranch& branch, RenderTarget picture, const StepContext& context);
    /// The texture with `branch`'s picture for Materials, with mipmaps: drawn the first time a
    /// frame asks for it.
    auto DrawMaterialPicture(const ImageBranch& branch, const StepContext& context) -> GLuint;
    /// The pictures on the objects of `camera`.
    auto DrawMaterialPictures(const CameraStep& camera, const StepContext& context)
        -> scene3d::PictureTextures;
    /// The video or preset frame `branch` starts from; 0 when there's none.
    [[nodiscard]] auto TextureFeeding(const ImageBranch& branch) const -> GLuint;
    /// Moves the Particles nodes `scene` sees on to this frame, those another Camera hasn't already.
    static void MoveParticles(const scene3d::Scene& scene, const StepContext& context);
    void DrawCameraStep(const VideoStep& step, GLuint fbo, const StepContext& context);
    void DrawFieldStep(const FieldStep& field, GLuint fbo, const StepContext& context);
    /// Clears `fbo` to transparent black, then draws the image on it once its texture is ready.
    void DrawImageStep(const ImageStep& image, GLuint fbo, const StepContext& context);
    void DrawPlacedImage(const ImageTextures::Texture& texture, const ImagePlacement& placement);
    /// Clears `fbo` to transparent black, then draws the text's letters on it, once they're ready.
    void DrawTextStep(const TextStep& text, GLuint fbo, const StepContext& context);
    void DrawTextLines(const TextStep& text,
                       GLuint mask,
                       const std::vector<TextQuad>& quads,
                       const StepContext& context);
    /// What the Feedback kept on the last frame; transparent black when that's nothing.
    void DrawFeedbackStep(const FeedbackStep& feedback, GLuint fbo, const StepContext& context);
    /// Where pictures on the way are drawn: in floats while drawing what a Feedback keeps.
    auto ImageTargets() -> TargetStack&
    {
        return m_isKeeping ? m_keptTargets : m_imageTargets;
    }
    void DrawPlaceStep(const PlaceStep& place,
                       GLuint input,
                       PictureAlpha inputAlpha,
                       GLuint fbo,
                       const StepContext& context);
    void DrawPushStep(const PushStep& push,
                      GLuint input,
                      PictureAlpha inputAlpha,
                      GLuint fbo,
                      const StepContext& context);

    GLuint m_vao{0};
    GLuint m_chainProgram{0};
    GLint m_videoLocation{-1};
    GLint m_countLocation{-1};
    GLint m_typeLocation{-1};
    GLint m_paramLocation{-1};
    GLint m_moreLocation{-1};
    GLint m_flagLocation{-1};
    GLint m_keepsAlphaLocation{-1};
    GLuint m_compositeProgram{0};
    GLint m_compositeTextureLocation{-1};
    GLuint m_smallProgram{0};
    GLint m_smallPictureLocation{-1};
    GLint m_smallOpaqueLocation{-1};
    GLuint m_imageProgram{0};
    GLint m_imageTextureLocation{-1};
    GLint m_imagePlacementLocation{-1};
    GLuint m_textProgram{0};
    GLint m_textMaskLocation{-1};
    GLint m_textQuadLocation{-1};
    GLint m_textPartLocation{-1};
    GLint m_textColourLocation{-1};
    GLuint m_feedbackProgram{0};
    GLint m_feedbackPictureLocation{-1};
    ImageTextures* m_images{nullptr};
    bool m_waitsForLetters{false};
    VideoTextures m_videos;             //!< StartFrame.
    std::vector<GLuint> m_presetFrames; //!< AddPresetFrame.
    PictureBlender m_blender;
    PicturePlacer m_placer;
    TargetStack m_imageTargets; //!< Where the pictures of ImageBranches are drawn.
    TargetStack m_keptTargets{TexelFormat::HalfFloats}; //!< And those KeepPicture draws.
    bool m_isKeeping{false};                            //!< KeepPicture is drawing.
    /// Those drawn since StartFrame, by ImageBranch::materialPicture.
    std::map<int, GLuint> m_materialPictures;
    TargetStack m_materialTargets; //!< What they're drawn in.
    NodeCostMeter* m_costs{nullptr};
    StepPictures* m_pictures{nullptr};
};

} // namespace gv::engine
