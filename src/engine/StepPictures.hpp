// Copies the pictures the canvas asked for out of the live frame while a lane draws it: a small
// version of a step's output, taken before a later step draws over it, and handed to the app
// with the frame (NodePictures). A frame nobody asked anything of costs nothing.
#pragma once

#include "engine/NodePictures.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gv::engine {

class VideoChain;

/// Whether a picture's alpha means anything: a preset's, the video's and the finished frame's
/// doesn't.
enum class PictureAlpha
{
    Opaque,
    SeeThrough,
};

/// One lane's copying. Made, used and destroyed on the lane's thread with its context current.
class StepPictures
{
public:
    StepPictures(VideoChain& chain, std::shared_ptr<NodePictures> pictures);
    ~StepPictures();
    StepPictures(const StepPictures&) = delete;
    auto operator=(const StepPictures&) -> StepPictures& = delete;

    /// Before a live frame of `scene`, drawn by `instance`, on a canvas of `aspect`: takes what's
    /// asked of it.
    void StartFrame(const std::string& scene, std::uint64_t instance, float aspect);
    /// Whether this frame still has something to copy.
    [[nodiscard]] auto WantsAny() const -> bool
    {
        return !m_asked.asks.empty();
    }
    /// Whether this frame still has to copy what `source` draws.
    [[nodiscard]] auto Wants(const std::string& source) const -> bool;
    /// Copies `texture`, all of what `source` drew, for the nodes that asked for it, if any did.
    /// The first copy of a frame counts. `file`: a preset's, NodePicture::file. Leaves framebuffer
    /// 0 bound and the viewport changed.
    void Copy(const std::string& source,
              GLuint texture,
              PictureAlpha alpha,
              const std::string& file = {});
    /// After the frame: hands its copies to the app, behind a fence. What wasn't drawn stays
    /// uncopied.
    void FinishFrame();

private:
    void
    CopyFor(const std::string& node, GLuint texture, PictureAlpha alpha, const std::string& file);

    VideoChain& m_chain;
    std::shared_ptr<NodePictures> m_pictures;
    GLuint m_fbo{0};
    std::string m_scene;
    float m_aspect{1.f};
    AskedPictures m_asked; //!< Not copied yet this frame.
    std::vector<CopiedPicture> m_copies;
};

} // namespace gv::engine
