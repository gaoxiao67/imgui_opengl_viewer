#include "viewer/platform/UserSettings.h"
#include "viewer/core/PathText.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

namespace viewer::platform {
namespace {

constexpr std::string_view kLastDirectoryKey = "last_svg_directory=";

}  // namespace

std::filesystem::path UserSettingsStore::settingsPath() const {
    if (const char* appData = std::getenv("APPDATA"); appData != nullptr && *appData != '\0') {
        return std::filesystem::path(appData) / "imgui_opengl_viewer" / "settings.ini";
    }

    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".config" / "imgui_opengl_viewer" / "settings.ini";
    }
    return std::filesystem::current_path() / "viewer-settings.ini";
}

UserSettings UserSettingsStore::load() const {
    UserSettings settings;
    std::ifstream stream(settingsPath());
    std::string line;
    while (std::getline(stream, line)) {
        if (line.starts_with(kLastDirectoryKey)) {
            settings.lastSvgDirectory =
                core::pathFromUtf8(std::string_view(line).substr(kLastDirectoryKey.size()));
            break;
        }
    }
    return settings;
}

void UserSettingsStore::save(const UserSettings& settings) const {
    const std::filesystem::path file = settingsPath();
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) {
        return;
    }

    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return;
    }
    stream << kLastDirectoryKey << core::pathToUtf8(settings.lastSvgDirectory) << '\n';
}

}  // namespace viewer::platform
