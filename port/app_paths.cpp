#include "app_paths.h"

#include <libultraship/libultraship.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace ssb64 {

std::string ExternalDataPath(const std::string& rel_path) {
    std::filesystem::path root("E:/BattleShip");
    return rel_path.empty() ? root.string() : (root / rel_path).lexically_normal().string();
}

std::string RealAppBundlePath() {
#if defined(__linux__)
    std::error_code ec;
    std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec && !exe.empty()) {
        return exe.parent_path().string();
    }
#elif defined(_WIN32)
    wchar_t buf[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, buf, MAX_PATH);
    if (len != 0 && len < MAX_PATH) {
        std::filesystem::path exe(buf, buf + len);
        return exe.parent_path().string();
    }
#endif
    return Ship::Context::GetAppBundlePath();
}

std::string LocateExistingFile(const std::string& rel_path) {
    namespace fs = std::filesystem;
    std::error_code ec;

    // noexcept exists(p, ec) throughout — probing a path must never throw
    // (Windows fs::exists can throw on malformed paths, BattleShip issue #58).
    fs::path p1 = fs::path(Ship::Context::GetAppDirectoryPath()) / rel_path;
    if (fs::exists(p1, ec)) {
        return p1.lexically_normal().string();
    }
#ifdef BATTLESHIP_UWP
    ec.clear();
    fs::path usb = ExternalDataPath(rel_path);
    if (fs::exists(usb, ec)) {
        return usb.lexically_normal().string();
    }
#endif
    ec.clear();
    fs::path p2 = fs::path(RealAppBundlePath()) / rel_path;
    if (fs::exists(p2, ec)) {
        return p2.lexically_normal().string();
    }
    return std::string();
}

static bool sHasLauncherDataDir = false;

void UseLauncherDataDir() {
#if !defined(__ANDROID__) && !defined(BATTLESHIP_UWP)
    std::error_code ec;
#if defined(_WIN32)
    // The Windows build is portable: its app-data directory is the working
    // directory (Ship::Context::GetAppDirectoryPath() returns "."). The files
    // the release ships are found from the .exe's own path.
    const wchar_t* data = _wgetenv(L"RECOMPLAUNCHER_DATA");
    if (data == nullptr || *data == L'\0') {
        return;
    }
    std::filesystem::create_directories(data, ec);
    sHasLauncherDataDir = SetCurrentDirectoryW(data) != 0;
#else
    const char* data = std::getenv("RECOMPLAUNCHER_DATA");
    if (data == nullptr || *data == '\0') {
        return;
    }
    std::filesystem::create_directories(data, ec);
    sHasLauncherDataDir = setenv("SHIP_HOME", data, /*overwrite=*/1) == 0;
#endif
    if (sHasLauncherDataDir) {
        std::filesystem::create_directories(Ship::Context::GetPathRelativeToAppDirectory("logs"), ec);
        // Up front, so the launcher's Open Mods Folder button has one to open.
        std::filesystem::create_directories(Ship::Context::GetPathRelativeToAppDirectory("mods"), ec);
    }
#endif
}

bool HasLauncherDataDir() {
    return sHasLauncherDataDir;
}

bool StartedByRecompLauncher() {
    const char* value = std::getenv("RECOMPLAUNCHER");
    return value != nullptr && std::strcmp(value, "1") == 0;
}

} // namespace ssb64
