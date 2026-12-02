#include "viewer/platform/UserSettings.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

namespace viewer::platform {
namespace {

constexpr std::string_view kLastDirectoryKey = "last_svg_directory=";

std::string pathToUtf8(const std::filesystem::path& path) {
    const std::u8string value = path.u8string();
    return {reinterpret_cast<const char*>(value.data()), value.size()};
}

std::filesystem::path pathFromUtf8(std::string_view value) {
    return std::filesystem::path(std::u8string(
        reinterpret_cast<const char8_t*>(value.data()),
        reinterpret_cast<const char8_t*>(value.data()) + value.size()));
}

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
                pathFromUtf8(std::string_view(line).substr(kLastDirectoryKey.size()));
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
    stream << kLastDirectoryKey << pathToUtf8(settings.lastSvgDirectory) << '\n';
}

}  // namespace viewer::platform
