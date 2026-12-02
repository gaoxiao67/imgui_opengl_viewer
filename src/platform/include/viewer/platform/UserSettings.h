#pragma once

#include <filesystem>

namespace viewer::platform {

struct UserSettings {
    std::filesystem::path lastSvgDirectory;
};

class UserSettingsStore {
public:
    [[nodiscard]] UserSettings load() const;
    void save(const UserSettings& settings) const;

    [[nodiscard]] std::filesystem::path settingsPath() const;
};

}  // namespace viewer::platform
