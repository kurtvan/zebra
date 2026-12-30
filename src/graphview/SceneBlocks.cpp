// Finding things in a scene's blocks (SceneBlocks.hpp).

#include "graphview/SceneBlocks.hpp"

#include <algorithm>

namespace gv::graphview {

auto FindBlock(const BlockLevel& level, std::string_view id) -> const Block*
{
    const auto found = std::ranges::find(level.blocks, id, &Block::id);
    return found != level.blocks.end() ? &*found : nullptr;
}

auto FindRow(const Block& block, std::string_view id) -> const BlockRow*
{
    const auto found = std::ranges::find(block.rows, id, &BlockRow::id);
    return found != block.rows.end() ? &*found : nullptr;
}

auto FindPin(BlockLevel& level, const BlockWireEnd& end) -> BlockPin*
{
    const auto block = std::ranges::find(level.blocks, end.block, &Block::id);

    if (block == level.blocks.end())
        return nullptr;

    const auto isHere = [&](const BlockRow& row) { return row.pin && row.pin->id == end.pin; };
    const auto row = std::ranges::find_if(block->rows, isHere);
    return row != block->rows.end() ? &*row->pin : nullptr;
}

} // namespace gv::graphview
