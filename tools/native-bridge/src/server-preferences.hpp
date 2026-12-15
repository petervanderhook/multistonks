#pragma once
#include <Windows.h>
#include <commdlg.h>
#include "../gameplay/action-json.hpp"
#pragma comment(lib, "comdlg32.lib")
#include <filesystem>
#include <optional>
#include <string>

namespace stonks::game {
// Launcher profiles share bookmarks only. Sharing one server requires
// a user-selected JSON file, never a path supplied by a peer or mod script.
class ServerPreferences {
    struct Handle {
        HANDLE value;
        ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    };
    std::filesystem::path path;
    std::optional<std::string> original;

    std::optional<std::string> Read() const {
        Handle file{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
        if (file.value == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) return std::string{};
            return {};
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(file.value, &info) || info.nNumberOfLinks != 1 ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > Limit) return {};
        std::string bytes(info.nFileSizeLow, '\0');
        DWORD count{};
        if (!ReadFile(file.value, bytes.data(), info.nFileSizeLow, &count, nullptr) ||
            count != info.nFileSizeLow || bytes.find('\0') != std::string::npos ||
            !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
                static_cast<int>(count), nullptr, 0)) return {};
        if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
        if (bytes.empty()) return {};
        return bytes;
    }
public:
    static constexpr std::size_t Limit = 32768;
    std::string Load(const std::filesystem::path& profile) {
        // The launcher creates p/c-<id>. Keep non-launcher dev profiles isolated.
        const auto parent = profile.parent_path();
        path = (parent.filename() == L"p" ? parent : profile) / L"servers.json";
        original = Read();
        return original.value_or("null");
    }
    // 1 = success, 2 = cancelled, -1 = invalid or unavailable.
    static int Share(bool exporting, std::string& data) {
        auto owner = GetActiveWindow();
        if (!owner || owner != GetForegroundWindow()) return -1;
        wchar_t file[MAX_PATH] = L"host.json";
        if (!exporting) file[0] = 0;
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = owner;
        dialog.lpstrFilter = L"Server (*.json)\0*.json\0";
        dialog.lpstrFile = file;
        dialog.nMaxFile = MAX_PATH;
        dialog.lpstrDefExt = L"json";
        dialog.lpstrTitle = exporting ? L"Export host.json" : L"Import server";
        dialog.Flags = OFN_NOCHANGEDIR | OFN_DONTADDTORECENT | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NODEREFERENCELINKS |
            (exporting ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        if (!(exporting ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)))
            return CommDlgExtendedError() ? -1 : 2;
        ServerPreferences shared;
        shared.path = file;
        if (_wcsicmp(shared.path.extension().c_str(), L".json")) return -1;
        shared.original = shared.Read();
        if (!shared.original) return -1;
        if (!exporting) data = *shared.original;
        namespace json = stonks::gameplay::actionjson;
        const auto entry = json::Parse(data);
        if (!entry || !json::ExactKeys(*entry, {"name", "address", "port"}) ||
            !json::String(*entry, "name") || !json::String(*entry, "address") ||
            !json::Integer(*entry, "port")) return -1;
        return (!exporting || shared.Save(data)) ? 1 : -1;
    }
    bool Save(const std::string& data) {
        if (!original || data.empty() || data.size() > Limit) return false;
        auto temp = path;
        temp += L".tmp-" + std::to_wstring(GetCurrentProcessId());
        bool ok = false;
        {
            Handle file{CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                FILE_ATTRIBUTE_NORMAL, nullptr)};
            if (file.value == INVALID_HANDLE_VALUE) return false;
            DWORD count{};
            ok = WriteFile(file.value, data.data(), static_cast<DWORD>(data.size()), &count, nullptr)
                && count == data.size() && FlushFileBuffers(file.value);
        }
        // Preserve external edits, including a host.json created while playing.
        if (!ok || Read() != original || !MoveFileExW(temp.c_str(), path.c_str(),
            MOVEFILE_WRITE_THROUGH | (original->empty() ? 0 : MOVEFILE_REPLACE_EXISTING))) {
            DeleteFileW(temp.c_str());
            return false;
        }
        original = data;
        return true;
    }
};
}
