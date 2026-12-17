#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace drumbuddy {
struct SampleData {
    std::uint32_t sampleRate = 0;
    int channels = 0, bits = 0;
    bool floating = false;
    std::vector<float> pcm; // interleaved; immutable after preparation
    std::size_t frames() const noexcept { return pcm.size() / static_cast<std::size_t>(channels); }
};
std::vector<std::uint8_t> readFile(const std::filesystem::path& path, std::uint64_t maxBytes);
SampleData decodeWav(const std::vector<std::uint8_t>& bytes, bool kitProfile = false);
std::string sha256(const std::vector<std::uint8_t>& bytes);
}
