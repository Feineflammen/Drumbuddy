#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace drumbuddy {

struct KitLayoutItem {
    std::string instrumentId;
    std::filesystem::path image;
    std::optional<std::filesystem::path> activeImage;
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
    int z = 0;
};

struct KitLayout {
    double canvasWidth = 1;
    double canvasHeight = 1;
    std::optional<std::filesystem::path> background;
    std::vector<KitLayoutItem> instruments;
};

// A missing layout.json is a supported state and returns std::nullopt. A
// present but invalid layout throws, so the UI can report the reason and use
// its native fallback drawing without affecting kit playback.
std::optional<KitLayout> loadKitLayout(const std::filesystem::path& kitManifest);

} // namespace drumbuddy
