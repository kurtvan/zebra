// Which of a program's pictures on 3D objects are the same one, worked out when it's compiled, so a
// lane can draw each once a frame (VideoChain) without comparing paths while it renders.

#pragma once

namespace gv::engine {

struct RenderProgram;

/// Numbers the pictures that Materials show in `program` (ImageBranch::materialPicture): two have
/// the same number if their whole paths are the same. The node they come from isn't enough: on the
/// two sides of a switcher's fade, one node can read two videos.
void NumberMaterialPictures(RenderProgram& program);

} // namespace gv::engine
