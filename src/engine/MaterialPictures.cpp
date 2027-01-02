// Numbering a program's pictures on 3D objects (MaterialPictures.hpp).

#include "engine/MaterialPictures.hpp"

#include "engine/RenderPlan.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

namespace gv::engine {

namespace {

/// `path`'s place in `paths`, added at the end if it's new.
auto PlaceIn(std::vector<ImageBranch>& paths, const ImageBranch& path) -> int
{
    const auto known = std::ranges::find(paths, path);
    const auto place = std::distance(paths.begin(), known);

    if (known == paths.end())
        paths.push_back(path);

    return static_cast<int>(place);
}

/// Numbers those on `steps`' way by their places in `paths`. The ones inside a path go first: the
/// same paths then still compare as the same.
void Number(std::vector<VideoStep>& steps, std::vector<ImageBranch>& paths)
{
    for (VideoStep& step : steps)
    {
        for (ImageBranch& branch : ImageBranches(step))
        {
            Number(branch.steps, paths);

            if (step.camera)
                branch.materialPicture = PlaceIn(paths, branch);
        }
    }
}

} // namespace

void NumberMaterialPictures(RenderProgram& program)
{
    std::vector<ImageBranch> paths;

    if (program.picture)
        Number(program.picture->steps, paths);

    for (PresetStep& preset : program.steps)
    {
        for (StepInput& input : preset.inputs)
            Number(input.video, paths);
    }

    Number(program.after, paths);

    for (ImageBranch& branch : program.kept)
        Number(branch.steps, paths);
}

} // namespace gv::engine
