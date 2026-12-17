#pragma once
#include "core/json.h"
#include "core/wav.h"
#include <array>
#include <atomic>
#include <memory>

namespace drumbuddy {
inline constexpr std::size_t kMaxInstruments = 128;
struct KitSample { std::string id, file; int rr = 1; std::size_t data = 0; };
struct Layer { std::string id; int low = 1, high = 127; std::vector<KitSample> samples; };
struct Articulation {
    std::string id, name; std::size_t instrument = 0; int note = 0, channel = 0, choke = -1;
    std::vector<std::size_t> layers;
};
struct Instrument {
    std::string id, name; double gain = 0, pan = 0; std::vector<std::size_t> articulations;
};
struct ChokeGroup { std::string id; double fadeMs = 8; };
struct Kit {
    std::string id, name, path; double masterDb = 0;
    int rate = 48000, bits = 24, channels = 2;
    std::vector<Instrument> instruments;
    std::vector<Articulation> articulations;
    std::vector<Layer> layers;
    std::vector<ChokeGroup> groups;
    std::vector<SampleData> audio;
    std::array<int, 16 * 128> routes{};
    double longestSeconds = 0;
    std::uint64_t decodedBytes = 0;
};
// All validation and I/O happens off the audio thread. No partially valid kit.
std::unique_ptr<Kit> loadKit(const std::filesystem::path& path, const std::atomic<bool>* cancel = nullptr);
std::unique_ptr<Kit> parseKit(const Json& manifest);
}
