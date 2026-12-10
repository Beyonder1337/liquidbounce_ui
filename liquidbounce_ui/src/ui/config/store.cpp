#include "store.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include <windows.h>

#include "../common/callback.h"
#include "snapshot.h"

namespace ui::config
{
    namespace
    {
        using clock = std::chrono::steady_clock;

        constexpr std::size_t maximum_config_size = 16 * 1024 * 1024;

        std::filesystem::path     config_directory     = {};
        std::filesystem::path     selected_config_file = {};
        std::vector<config_entry> config_entries       = {};
        std::string               directory_error      = {};
        std::string               operation_error      = {};
        clock::time_point         refreshed_at         = {};
        std::uint64_t             next_entry_id        = 1;
        std::uint64_t             temporary_sequence   = 0;

        class file_handle
        {
        public:
            explicit file_handle(HANDLE handle, bool remove_on_close = false) : m_handle(handle), m_remove_on_close(remove_on_close)
            {
                if (m_handle == INVALID_HANDLE_VALUE)
                {
                    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot open configuration");
                }
            }

            ~file_handle()
            {
                if (m_remove_on_close)
                {
                    FILE_DISPOSITION_INFO disposition = {TRUE};
                    SetFileInformationByHandle(m_handle, FileDispositionInfo, &disposition, sizeof(disposition));
                }
                CloseHandle(m_handle);
            }

            file_handle(const file_handle&)            = delete;
            file_handle& operator=(const file_handle&) = delete;

            HANDLE get() const
            {
                return m_handle;
            }

            void replace(const std::filesystem::path& target)
            {
                const std::wstring name      = std::filesystem::absolute(target).native();
                const std::size_t  name_size = name.size() * sizeof(wchar_t);
                if (name_size > std::numeric_limits<DWORD>::max() - sizeof(FILE_RENAME_INFO))
                {
                    throw std::runtime_error("Configuration path is too long");
                }
                std::vector<std::byte> storage = std::vector<std::byte>(sizeof(FILE_RENAME_INFO) + name_size);
                FILE_RENAME_INFO*      rename  = reinterpret_cast<FILE_RENAME_INFO*>(storage.data());
                rename->ReplaceIfExists        = TRUE;
                rename->FileNameLength         = static_cast<DWORD>(name_size);
                std::memcpy(rename->FileName, name.data(), name_size);
                if (!SetFileInformationByHandle(m_handle, FileRenameInfo, rename, static_cast<DWORD>(storage.size())))
                {
                    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot replace configuration");
                }
                m_remove_on_close = false;
            }

        private:
            HANDLE m_handle          = INVALID_HANDLE_VALUE;
            bool   m_remove_on_close = false;
        };

        file_handle create_temporary()
        {
            for (int attempt = 0; attempt < 16; ++attempt)
            {
                const std::filesystem::path path   = config_directory / (".config." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(clock::now().time_since_epoch().count()) + "." + std::to_string(++temporary_sequence) + ".tmp");
                const HANDLE                handle = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
                if (handle != INVALID_HANDLE_VALUE)
                {
                    return file_handle(handle, true);
                }
                const DWORD error = GetLastError();
                if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
                {
                    throw std::system_error(static_cast<int>(error), std::system_category(), "Cannot create temporary configuration");
                }
            }
            throw std::runtime_error("Cannot create a unique temporary configuration");
        }

        std::string read_configuration(const std::filesystem::path& path)
        {
            const file_handle          input       = file_handle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
            BY_HANDLE_FILE_INFORMATION information = {};
            if (!GetFileInformationByHandle(input.get(), &information))
            {
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot inspect configuration");
            }
            const std::uint64_t size = (static_cast<std::uint64_t>(information.nFileSizeHigh) << 32) | information.nFileSizeLow;
            if (GetFileType(input.get()) != FILE_TYPE_DISK || (information.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0 || size > maximum_config_size)
            {
                throw std::runtime_error("Configuration is not a regular JSON file or is too large");
            }
            std::string contents = {};
            contents.reserve(static_cast<std::size_t>(size));
            std::array<char, 65536> buffer = {};
            for (;;)
            {
                DWORD count = 0;
                if (!ReadFile(input.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
                {
                    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot read configuration");
                }
                if (count == 0)
                {
                    return contents;
                }
                if (count > maximum_config_size - contents.size())
                {
                    throw std::runtime_error("Configuration exceeds the 16 MiB size limit");
                }
                contents.append(buffer.data(), count);
            }
        }

        std::string lowercase(std::string value)
        {
            std::ranges::transform(value, value.begin(), [](unsigned char character)
            {
                return static_cast<char>(std::tolower(character));
            });
            return value;
        }

        std::string utf8_name(const std::filesystem::path& path)
        {
            const std::u8string name = path.u8string();
            return std::string(name.begin(), name.end());
        }

        bool is_json_file(const std::filesystem::path& filename)
        {
            return lowercase(utf8_name(filename.extension())) == ".json";
        }

        std::filesystem::path config_filename(std::string_view input)
        {
            const std::size_t first = input.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos)
            {
                throw std::runtime_error("Enter a configuration name");
            }
            input = input.substr(first, input.find_last_not_of(" \t\r\n") - first + 1);
            if (input.size() >= 5 && lowercase(std::string(input.substr(input.size() - 5))) == ".json")
            {
                input.remove_suffix(5);
            }
            if (input.empty() || input.back() == '.' || input.back() == ' ' || input.find_first_of("<>:\"/\\|?*") != std::string_view::npos || std::ranges::any_of(input, [](unsigned char character)
            {
                return character < 32;
            }))
            {
                throw std::runtime_error("Invalid configuration name");
            }
            const std::string base = lowercase(std::string(input.substr(0, input.find('.'))));
            if (base == "con" || base == "prn" || base == "aux" || base == "nul" || (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) && base.back() >= '1' && base.back() <= '9'))
            {
                throw std::runtime_error("This file name is reserved by Windows");
            }
            std::filesystem::path result  = std::u8string(input.begin(), input.end());
            result                       += L".json";
            if (result.native().size() > 255)
            {
                throw std::runtime_error("Configuration name is too long");
            }
            return result;
        }
    }

    void init(const std::filesystem::path& directory)
    {
        config_directory = directory;
        config_entries.clear();
        selected_config_file.clear();
        directory_error.clear();
        operation_error.clear();
        refreshed_at  = {};
        next_entry_id = 1;
        refresh(true);
    }

    void refresh(bool force)
    {
        const clock::time_point now = clock::now();
        if (!force && now - refreshed_at < std::chrono::milliseconds(500))
        {
            return;
        }
        refreshed_at = now;
        directory_error.clear();
        try
        {
            std::error_code error = {};
            if (config_directory.empty())
            {
                directory_error = "Configuration directory is unavailable";
                config_entries.clear();
                return;
            }
            std::filesystem::create_directories(config_directory, error);
            if (error)
            {
                directory_error = "Cannot create configs directory: " + error.message();
                config_entries.clear();
                return;
            }
            std::vector<config_entry>                 entries  = {};
            std::filesystem::directory_iterator       iterator = {config_directory, error};
            const std::filesystem::directory_iterator end      = {};
            while (!error && iterator != end)
            {
                const std::filesystem::path filename = iterator->path().filename();
                if (is_json_file(filename) && std::filesystem::is_regular_file(iterator->symlink_status(error)))
                {
                    entries.push_back({utf8_name(filename.stem()), filename});
                }
                if (error)
                {
                    break;
                }
                iterator.increment(error);
            }
            if (error)
            {
                directory_error = "Cannot read configs directory: " + error.message();
                return;
            }
            std::vector<std::pair<std::string, std::size_t>> order = {};
            order.reserve(entries.size());
            for (std::size_t index = 0; index < entries.size(); ++index)
            {
                order.emplace_back(lowercase(entries[index].m_name), index);
            }
            std::ranges::sort(order);
            std::vector<config_entry> sorted = {};
            sorted.reserve(entries.size());
            std::unordered_map<std::filesystem::path, std::uint32_t> previous_ids = {};
            previous_ids.reserve(config_entries.size());
            for (const config_entry& entry : config_entries)
            {
                previous_ids.emplace(entry.m_filename, entry.m_ui_id);
            }
            for (const auto& [name, index] : order)
            {
                const auto previous = previous_ids.find(entries[index].m_filename);
                if (previous != previous_ids.end())
                {
                    entries[index].m_ui_id = previous->second;
                }
                else
                {
                    if (next_entry_id > std::numeric_limits<std::uint32_t>::max())
                    {
                        throw std::runtime_error("Configuration UI identities are exhausted");
                    }
                    entries[index].m_ui_id = static_cast<std::uint32_t>(next_entry_id++);
                }
                sorted.push_back(std::move(entries[index]));
            }
            config_entries = std::move(sorted);
            if (std::ranges::find(config_entries, selected_config_file, &config_entry::m_filename) == config_entries.end())
            {
                selected_config_file.clear();
            }
        }
        catch (const std::exception& error)
        {
            directory_error = "Cannot read configs directory: " + std::string(error.what());
            config_entries.clear();
            selected_config_file.clear();
        }
    }

    const std::vector<config_entry>& entries()
    {
        return config_entries;
    }

    const std::filesystem::path& selected_file()
    {
        return selected_config_file;
    }

    const std::string& last_error()
    {
        return operation_error.empty() ? directory_error : operation_error;
    }

    bool save(std::string_view name)
    {
        operation_error.clear();
        try
        {
            const std::filesystem::path filename = config_filename(name);
            refresh(true);
            if (!directory_error.empty())
            {
                return false;
            }
            const std::string contents = encode_snapshot();
            if (contents.size() > maximum_config_size)
            {
                throw std::runtime_error("Configuration exceeds the 16 MiB size limit");
            }
            const std::filesystem::path target  = config_directory / filename;
            file_handle                 output  = create_temporary();
            std::size_t                 written = 0;
            while (written < contents.size())
            {
                DWORD count = 0;
                if (!WriteFile(output.get(), contents.data() + written, static_cast<DWORD>(contents.size() - written), &count, nullptr) || count == 0)
                {
                    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot write configuration");
                }
                written += count;
            }
            if (!FlushFileBuffers(output.get()))
            {
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot flush configuration");
            }
            output.replace(target);
            refresh(true);
            selected_config_file = filename;
            return true;
        }
        catch (const std::exception& error)
        {
            operation_error = error.what();
            return false;
        }
    }

    bool load(const std::filesystem::path& filename)
    {
        common::callback_scope callbacks = {};
        operation_error.clear();
        try
        {
            if (config_directory.empty() || filename.empty() || filename.has_parent_path() || filename.native().find(L':') != std::wstring::npos || !is_json_file(filename))
            {
                throw std::runtime_error("Invalid configuration file");
            }
            std::istringstream input = std::istringstream(read_configuration(config_directory / filename));
            decode_snapshot(input);
            selected_config_file = filename;
            return true;
        }
        catch (const std::exception& error)
        {
            operation_error = "Cannot load config: " + std::string(error.what());
            return false;
        }
    }
}
