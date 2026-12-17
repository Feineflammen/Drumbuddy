#pragma once
#include "core/player_state.h"
#include "vst3/parameters.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace drumbuddy::vst3 {
class Processor final : public Steinberg::Vst::AudioEffect {
public:
    Processor();
    ~Processor() override;
    static Steinberg::FUnknown* createInstance(void*);
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement*, Steinberg::int32,
        Steinberg::Vst::SpeakerArrangement*, Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup&) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData&) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) override;
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    void requestKit(const PlayerState&, bool restoring = false);
    PlayerState snapshotState();
    std::string statusJson();
private:
    struct Bank { std::unique_ptr<Playback> playback; PlayerState state, base; std::uint64_t serial = 0; };
    template<class Sample> Steinberg::tresult render(Steinberg::Vst::ProcessData&);
    void workerLoop();
    void stopWorker();
    void adoptReady() noexcept;
    void applyParameter(std::size_t, double) noexcept;
    void applyInstrument(std::size_t) noexcept;
    void restoreParameters(const PlayerState&, const Kit*) noexcept;
    Engine engine_;
    std::array<std::atomic<double>, kParamCount> values_{};
    std::array<std::atomic<int>, kMaxInstruments> midiNotes_{}, stopNotes_{}, voiceLimits_{};
    std::array<std::atomic<bool>, kMaxInstruments> customVelocity_{};
    std::array<std::atomic<double>,kMaxInstruments> meters_{};
    std::array<std::atomic<unsigned>,kMaxInstruments> instrumentActivity_{};
    Bank* current_ = nullptr;
    std::atomic<Bank*> ready_{nullptr}, retired_{nullptr};
    std::atomic<std::uint64_t> requestedSerial_{0}, activeSerial_{0};
    std::atomic<bool> stopping_{false};
    std::atomic<double> tailSeconds_{0.5};
    std::atomic<double> sampleRate_{0}, masterPeak_{0};
    std::atomic<unsigned> activity_{0}, lastNote_{0}, lastVelocity_{0};
    std::atomic<unsigned> activeVoices_{0};
    std::atomic<bool> lastFromHost_{false};
    std::atomic<unsigned> audition_{0};
    std::atomic<bool> auxDirty_{false};
    std::atomic<int> lastArt_{-1}, lastLayer_{-1}, lastRR_{-1};
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable wake_;
    PlayerState requested_, saved_, base_;
    bool hasRequest_ = false, restoreRequest_ = false;
    std::uint64_t savedSerial_ = 0;
    std::string status_ = "Hosttest: MIDI-Note 36. KIT LADEN fuer DrumBuddy-Kits.", kitInfo_ = "[]", kitName_;
    std::size_t kitWavs_ = 0;
};
}
