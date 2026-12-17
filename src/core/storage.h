#pragma once
#include "core/player_state.h"
#include <filesystem>
#include <optional>
#include <vector>

namespace drumbuddy {
struct LibrarySettings { std::vector<std::filesystem::path> roots; };
std::filesystem::path userDataDirectory();
std::filesystem::path defaultLibraryDirectory();
LibrarySettings loadLibrarySettings();
void saveLibrarySettings(const LibrarySettings& settings);
std::optional<std::filesystem::path> findKitById(const std::string& kitId, const LibrarySettings& settings, std::vector<std::string>* duplicates = nullptr);
std::optional<PlayerState> loadBaseMix(const std::string& kitId, bool backup = false);
void saveBaseMix(const PlayerState& state);
}
