// The small pictures the canvas shows of each node's own output, shared by the engine's lanes: the
// app asks for some, the live lane copies them out of the frame it's drawing (StepPictures), and
// the app shows each one once the GPU has finished it. A node keeps its last picture while its
// scene isn't live.
#pragma once

#include "engine/ParticleCopies.hpp"

#include <OpenGL/gl3.h>

#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gv::engine {

/// The source of the scene's finished picture, which the Viewport shows. No node has this id.
inline constexpr const char* kFinishedPicture = "<finished picture>";

/// One picture to copy: `node`'s, which is what node `source` draws (itself, but for a switcher),
/// or kFinishedPicture.
struct PictureAsk {
    std::string node;
    std::string source;
    /// The prepared scene that draws it: during a fade two draw the same scene. 0: any.
    std::uint64_t instance{0};

    auto operator==(const PictureAsk&) const -> bool = default;
};

/// The pictures to copy from a scene's next frame, and the show they're of.
struct AskedPictures {
    std::uint64_t show{0};
    std::vector<PictureAsk> asks;
};

/// A node's last picture: the whole canvas in kWidth x kHeight pixels, bottom-up, straight alpha.
struct NodePicture {
    GLuint texture{0};        //!< 0: it has none yet.
    float aspect{16.f / 9.f}; //!< The canvas's width over its height when it was drawn.
    bool seeThrough{false};   //!< Its alpha means something: some of it may be transparent.
    std::string file;         //!< A preset's: the file it was drawn with.
};

/// A copy a lane has drawn, waiting for the GPU.
struct CopiedPicture {
    std::string node;
    NodePicture picture;
};

/// Everything here may be called from any thread; what needs a GL context sharing with the lanes'
/// says so.
class NodePictures
{
public:
    static constexpr int kWidth = 256;
    static constexpr int kHeight = 144;
    /// Beyond this many, the ones drawn longest ago go: about 150 kB each.
    static constexpr size_t kMostPictures = 256;

    /// A scene and one of its nodes, by id.
    using Key = std::pair<std::string, std::string>;

    NodePictures() = default;
    NodePictures(const NodePictures&) = delete;
    auto operator=(const NodePictures&) -> NodePictures& = delete;

    // The app's side.

    /// Asks for these pictures of `scene`, from its next live frame. Asks for another scene that
    /// no frame has answered yet are dropped.
    void Ask(const std::string& scene, const std::vector<PictureAsk>& asks);
    /// Shows the copies the GPU has finished, without waiting for the others. Needs a context.
    void ShowFinished();
    [[nodiscard]] auto Get(const std::string& scene, const std::string& node) const -> NodePicture;
    /// Forgets the pictures of nodes that aren't in `nodes` (deleted, so their ids may be reused).
    void KeepOnly(const std::set<Key>& nodes);
    /// Forgets every picture and ask: another show, whose scenes may have the same ids.
    void StartNewShow();
    /// Frees every texture, once no lane draws any more. Needs a context.
    void DeleteTextures();

    /// The dots of Particles nodes, copied the same way. ShowFinished, StartNewShow and
    /// DeleteTextures are for these too.
    auto Dots() -> ParticleCopies&
    {
        return m_dots;
    }

    // A lane's side.

    /// The pictures asked for of `scene` as `instance` draws it (0: whoever does), which this frame
    /// answers.
    auto TakeAsks(const std::string& scene, std::uint64_t instance = 0) -> AskedPictures;
    /// A texture to draw a copy into, not on screen any more. Needs a context.
    auto TakeTexture() -> GLuint;
    /// Hands over a frame's copies, shown once `fence` (taken over) is signalled. Those of an
    /// earlier show are dropped.
    void Publish(const std::string& scene,
                 std::uint64_t show,
                 std::vector<CopiedPicture> copies,
                 GLsync fence);

private:
    using Clock = std::chrono::steady_clock;

    struct Shown {
        NodePicture picture;
        std::uint64_t order{0}; //!< Higher: shown later.
    };
    struct Batch {
        std::string scene;
        std::vector<CopiedPicture> copies;
        GLsync fence{nullptr};
    };
    /// A texture nothing shows any more, free to draw into once the editor's last frame with it is
    /// surely done.
    struct Spare {
        GLuint texture{0};
        Clock::time_point since;
    };

    // The caller holds m_mutex.
    void Show(const std::string& scene, CopiedPicture copy);
    void ForgetOldest();
    void Retire(GLuint texture);

    ParticleCopies m_dots;
    mutable std::mutex m_mutex;
    std::uint64_t m_show{0};
    std::string m_askedScene;
    std::map<std::string, PictureAsk> m_asks;  //!< By node.
    std::deque<Batch> m_copied;                //!< Oldest first.
    std::map<Key, Shown> m_shown;
    std::uint64_t m_shownCount{0};
    std::deque<Spare> m_spares; //!< Oldest first.
};

} // namespace gv::engine
