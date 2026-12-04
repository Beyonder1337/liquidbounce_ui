#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ui::config
{
    struct config_entry
    {
        std::string           m_name     = {};
        std::filesystem::path m_filename = {};
        std::uint32_t         m_ui_id    = 0;
    };

    void                             init(const std::filesystem::path& directory);
    void                             refresh(bool force = false);
    const std::vector<config_entry>& entries();
    const std::filesystem::path&     selected_file();
    const std::string&               last_error();
    bool                             save(std::string_view name);
    bool                             load(const std::filesystem::path& filename);
}
