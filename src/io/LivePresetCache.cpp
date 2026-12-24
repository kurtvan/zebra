// Converting each preset once per version of its file. See LivePresetCache.hpp.

#include "io/LivePresetCache.hpp"

#include <fstream>
#include <iterator>

namespace gv::io {

LivePresetCache::LivePresetCache(model::ConvertPreset convert)
    : m_convert(std::move(convert))
{
}

auto LivePresetCache::Convert(const std::filesystem::path& milkFile) -> model::PresetConversion
{
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(milkFile, error);
    const std::string name = milkFile.filename().string();
    if (error)
        return {"", "Could not read " + name + "."};

    std::lock_guard lock(m_mutex);
    const auto known = m_converted.find(milkFile);
    const bool isCurrent = known != m_converted.end() && known->second.modified == modified;
    if (isCurrent)
        return known->second.conversion;

    if (m_stopping)
        return {"", "The live preview stopped."};

    std::ifstream stream(milkFile, std::ios::binary);
    const std::string milkText{std::istreambuf_iterator<char>(stream), {}};
    const auto conversion = m_convert(milkText);
    m_converted[milkFile] = {modified, conversion};
    return conversion;
}

void LivePresetCache::Stop()
{
    m_stopping = true;
}

} // namespace gv::io
