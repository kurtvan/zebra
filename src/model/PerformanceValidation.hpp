#pragma once

// Show files: the loader's graph check, shared by ParsePerformance. The public checks (Validate, CheckFiles) are
// declared in PerformanceJson.hpp; all of them are defined in PerformanceValidation.cpp.

#include "model/Performance.hpp"
#include "model/PerformanceJson.hpp"

#include <string>
#include <vector>

namespace gv::model {

/// Follows each scene's wires (FollowWires). A damaged or hand-edited graph that breaks a rule loads unfinished: its
/// nodes, with nothing wired, and a warning per problem. `paths` (each scene's JSON path) runs parallel to the scenes.
void FollowSceneWires(Performance& performance, const std::vector<std::string>& paths, std::vector<Issue>& issues);

} // namespace gv::model
