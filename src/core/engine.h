#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "core/kit.h"

namespace drumbuddy {

inline constexpr double kMinMasterDb = -96.0;
inline constexpr double kMaxMasterDb = 12.0;
inline constexpr double kDefaultMasterDb = -12.0;
inline constexpr std::size_t kMaxVoices = 128;
inline constexpr std::size_t kOutputBuses = 7;
inline constexpr std::size_t kTestSampleFrames = 24000;
inline constexpr double kTestSampleRate = 48000.0;

double normalizedToDb(double value) noexcept;
double dbToNormalized(double db) noexcept;

struct InstrumentSettings {
    double gain = 0, pan = 0, tune = 0, decay = 0; // decay seconds to -60dB, 0 = natural
    bool mute = false, solo = false;
    int output = 0;
    double velocityCurve = 0, velocityStrength = 0, variation = 0;
    std::array<int, 3> velocityBoundaries{32, 64, 96};
    bool customVelocity = false;
    int midiNote = -1, stopNote = -1, voiceLimit = 8;
};
struct Playback {
    explicit Playback(std::unique_ptr<Kit> source) : kit(std::move(source)), counters(kit->layers.size(), 0), last(kit->layers.size(), -1) {}
    std::unique_ptr<Kit> kit;
    std::vector<std::size_t> counters;
    std::vector<int> last;
};
struct Selection {
    int articulation = -1, layer = -1, sample = -1;
    std::uint64_t choked = 0;
};

// Initial host-test engine. MIDI note 36 explicitly plays an embedded synthetic
// kick; this test route is NOT a default or inferred mapping for DrumBuddy kits.
// No SDK, audio-device or filesystem dependency. All storage is prepared here.
class Engine final {
public:
    Engine();
    bool prepare(double sampleRate) noexcept;
    void setMasterDb(double db) noexcept;
    void noteOn(int channel, int note, int velocity) noexcept;
    void panic() noexcept;
    std::array<double, 2> nextFrame() noexcept;
    std::array<std::array<double, 2>, kOutputBuses> nextFrameBuses() noexcept;
    std::size_t activeVoices() const noexcept;
    const std::array<double,kMaxInstruments>& meters() const noexcept { return meters_; }
    // Prepared playback and samples remain owned by the non-audio loader.
    void activate(Playback* playback, bool testTone = false) noexcept;
    void setInstrument(std::size_t index, const InstrumentSettings& settings) noexcept;
    void setVelocityCurve(int curve) noexcept { curve_ = curve; }
    void setRoundRobinMode(int mode) noexcept { rrMode_ = mode == 1 ? 1 : 0; }
    void setGlobalTune(double semitones) noexcept;
    Selection lastSelection() const noexcept { return selection_; }

private:
    struct Voice {
        double position = 0.0;
        std::uint64_t age = 0;
        bool active = false;
        const SampleData* sample = nullptr;
        std::size_t instrument = 0;
        int choke = -1;
        std::uint64_t elapsed = 0;
        std::uint32_t fadePosition = 0, fadeLength = 0;
        double lastLeft = 0, lastRight = 0;
        double gainVariation = 1, rateVariation = 1, velocityGain = 1;
        int output = 0;
    };
    std::array<float, kTestSampleFrames> testSample_{};
    std::array<Voice, kMaxVoices> voices_{};
    double step_ = 1.0;
    double gain_ = 1.0, targetGain_ = 1.0;
    std::uint64_t age_ = 0;
    Playback* playback_ = nullptr;
    bool testTone_ = true;
    double sampleRate_ = 48000, globalTune_ = 0;
    int curve_ = 0, rrMode_ = 0;
    std::uint64_t random_ = 0x9e3779b97f4a7c15ULL;
    std::array<InstrumentSettings, kMaxInstruments> settings_{};
    std::array<double, kMaxInstruments> rates_{}, leftGains_{}, rightGains_{}, targetLeftGains_{}, targetRightGains_{}, decays_{};
    std::array<int, 16 * 128> routes_{};
    std::array<double,kMaxInstruments> meters_{};
    std::array<std::array<double,2>,kOutputBuses> stealTails_{};
    std::array<std::uint32_t,kOutputBuses> stealRemaining_{};
    Selection selection_{};
    void updateSettings() noexcept;
    void rebuildRoutes() noexcept;
    double randomUnit() noexcept;
    void fadeInstrument(std::size_t instrument, double milliseconds) noexcept;
};

} // namespace drumbuddy
