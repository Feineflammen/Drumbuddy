#include "core/engine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace drumbuddy {

double normalizedToDb(double value) noexcept {
    if (!std::isfinite(value)) return kDefaultMasterDb;
    return kMinMasterDb + std::clamp(value, 0.0, 1.0) * (kMaxMasterDb - kMinMasterDb);
}

double dbToNormalized(double db) noexcept {
    if (!std::isfinite(db)) db = kDefaultMasterDb;
    return (std::clamp(db, kMinMasterDb, kMaxMasterDb) - kMinMasterDb) /
           (kMaxMasterDb - kMinMasterDb);
}

Engine::Engine() {
    constexpr double pi = 3.14159265358979323846;
    double phase = 0.0;
    for (std::size_t i = 0; i < testSample_.size(); ++i) {
        const double t = static_cast<double>(i) / kTestSampleRate;
        const double frequency = 55.0 + 95.0 * std::exp(-t * 45.0);
        const double attack = std::min(1.0, t / 0.0005);
        const double tail = std::min(1.0, static_cast<double>(testSample_.size() - 1 - i) / 480.0);
        testSample_[i] = static_cast<float>(0.5 * std::sin(phase) * std::exp(-t * 14.0) * attack * tail);
        phase += 2.0 * pi * frequency / kTestSampleRate;
    }
    setMasterDb(kDefaultMasterDb);
}

bool Engine::prepare(double sampleRate) noexcept {
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 384000.0) return false;
    step_ = kTestSampleRate / sampleRate;
    sampleRate_ = sampleRate;
    updateSettings();
    panic();
    return true;
}

void Engine::setMasterDb(double db) noexcept {
    if (!std::isfinite(db)) return;
    targetGain_ = std::pow(10.0, std::clamp(db, kMinMasterDb, kMaxMasterDb) / 20.0);
    if (!activeVoices()) gain_ = targetGain_;
}

double Engine::randomUnit() noexcept {
    random_ ^= random_ >> 12; random_ ^= random_ << 25; random_ ^= random_ >> 27;
    return static_cast<double>((random_ * 2685821657736338717ULL) >> 11) / 9007199254740992.0;
}

void Engine::fadeInstrument(std::size_t instrument, double milliseconds) noexcept {
    const auto frames = std::max(1u, static_cast<unsigned>(std::lround(milliseconds * sampleRate_ / 1000.0)));
    for (auto& voice : voices_) if (voice.active && voice.instrument == instrument && !voice.fadeLength) {
        voice.fadeLength = frames; voice.fadePosition = 0;
    }
}

void Engine::noteOn(int channel, int note, int velocity) noexcept {
    selection_ = {};
    if (channel < 1 || channel > 16 || note < 0 || note > 127 || velocity < 1 || velocity > 127) return;
    const SampleData* sample = nullptr; int group = -1; std::size_t instrument = 0;
    if (playback_) {
        const auto& kit = *playback_->kit;
        for (std::size_t i = 0; i < kit.instruments.size(); ++i) if (settings_[i].stopNote == note) {
            fadeInstrument(i, 15.0); return;
        }
        const int route = routes_[(channel-1)*128 + note]; if (route < 0) return;
        if (curve_ == 1) velocity = std::clamp(static_cast<int>(std::lround(std::sqrt(velocity/127.0)*127)), 1, 127);
        if (curve_ == 2) velocity = std::clamp(static_cast<int>(std::lround(std::pow(velocity/127.0, 2)*127)), 1, 127);
        const auto& art = kit.articulations[route]; instrument = art.instrument; group = art.choke;
        const auto& setting = settings_[instrument];
        const double exponent = std::pow(2.0, std::clamp(setting.velocityCurve, -1.0, 1.0));
        velocity = std::clamp(static_cast<int>(std::lround(std::pow(velocity / 127.0, exponent) * 127.0)), 1, 127);
        for (std::size_t ordinal = 0; ordinal < art.layers.size(); ++ordinal) {
            const auto layerIndex = art.layers[ordinal]; const auto& layer = kit.layers[layerIndex];
            bool selectedLayer = velocity >= layer.low && velocity <= layer.high;
            if (setting.customVelocity && art.layers.size() >= 2 && art.layers.size() <= 4) {
                const int low = ordinal == 0 ? 1 : setting.velocityBoundaries[ordinal-1];
                const int high = ordinal + 1 == art.layers.size() ? 127 : setting.velocityBoundaries[ordinal]-1;
                selectedLayer = velocity >= low && velocity <= high;
            }
            if (!selectedLayer) continue;
            auto& rr = playback_->counters[layerIndex]; std::size_t sampleIndex = rr;
            if (rrMode_ == 1 && layer.samples.size() > 1) {
                const auto previous = playback_->last[layerIndex];
                sampleIndex = static_cast<std::size_t>(randomUnit() * static_cast<double>(layer.samples.size()-1));
                if (previous >= 0 && sampleIndex >= static_cast<std::size_t>(previous)) ++sampleIndex;
                rr = (sampleIndex + 1) % layer.samples.size();
            } else rr = (rr+1)%layer.samples.size();
            playback_->last[layerIndex] = static_cast<int>(sampleIndex);
            sample = &kit.audio[layer.samples[sampleIndex].data];
            selection_ = {route, static_cast<int>(layerIndex), static_cast<int>(sampleIndex), 0}; break;
        }
        if (!sample) return;
        if (group >= 0) for (auto& voice : voices_) if (voice.active && voice.choke == group) {
            ++selection_.choked;
            if (!voice.fadeLength) { voice.fadeLength = std::max(1u, static_cast<unsigned>(std::floor(kit.groups[group].fadeMs*sampleRate_/1000+0.5))); voice.fadePosition = 0; }
        }
    } else if (!testTone_ || note != 36) return;
    Voice* selected = nullptr;
    std::size_t instrumentVoices = 0;
    if (playback_) for (const auto& voice : voices_) if (voice.active && voice.instrument == instrument) ++instrumentVoices;
    const bool instrumentLimitExceeded = playback_ && instrumentVoices >= static_cast<std::size_t>(std::clamp(settings_[instrument].voiceLimit, 1, 32));
    if (instrumentLimitExceeded)
        for (auto& voice : voices_) if (voice.active && voice.instrument == instrument && (!selected || voice.age < selected->age)) selected = &voice;
    double quietest = std::numeric_limits<double>::max();
    for (auto& voice : voices_) {
        if (!voice.active) { if (!instrumentLimitExceeded) { selected = &voice; break; } continue; }
        if (instrumentLimitExceeded) continue;
        const double frames = voice.sample ? static_cast<double>(voice.sample->frames()) : kTestSampleFrames;
        // Prefer fading/nearly finished voices. Otherwise choose the quietest,
        // protecting the first 50ms of longer samples from repeated stealing.
        const double remaining = frames - voice.position;
        const double score = voice.fadeLength || remaining < 128 ? -1.0 :
            std::max(std::abs(voice.lastLeft), std::abs(voice.lastRight)) + (voice.elapsed < sampleRate_*0.05 && frames > sampleRate_ ? 1000 : 0);
        if (score < quietest || (score == quietest && selected && voice.age < selected->age)) {
            selected = &voice;
            quietest = score;
        }
    }
    if (selected->active) {
        const auto bus=static_cast<std::size_t>(std::clamp(selected->output,0,static_cast<int>(kOutputBuses-1)));stealTails_[bus][0]+=selected->lastLeft;stealTails_[bus][1]+=selected->lastRight;stealRemaining_[bus]=32;
    }
    *selected = Voice{}; selected->age = age_++; selected->active = true;
    selected->sample = sample; selected->instrument = instrument; selected->choke = group;
    if (playback_) {
        const auto& s = settings_[instrument]; const double amount = std::clamp(s.variation, 0.0, 1.0);
        selected->gainVariation = std::pow(10.0, ((randomUnit()*2.0-1.0)*1.5*amount)/20.0);
        selected->rateVariation = std::pow(2.0, ((randomUnit()*2.0-1.0)*10.0*amount)/1200.0);
        selected->velocityGain = (1.0-std::clamp(s.velocityStrength,0.0,1.0)) + std::clamp(s.velocityStrength,0.0,1.0)*(velocity/127.0);
        selected->output = std::clamp(s.output, 0, static_cast<int>(kOutputBuses-1));
    }
}

void Engine::panic() noexcept {
    for (auto& voice : voices_) voice.active = false;
    stealTails_ = {}; stealRemaining_ = {};
}

std::array<std::array<double, 2>, kOutputBuses> Engine::nextFrameBuses() noexcept {
    std::array<std::array<double,2>,kOutputBuses> buses{};
    meters_.fill(0);
    const double smoothing = std::min(1.0, 1.0 / std::max(1.0, sampleRate_ * 0.005));
    gain_ += (targetGain_ - gain_) * smoothing;
    for (std::size_t i=0;i<kMaxInstruments;++i) { leftGains_[i] += (targetLeftGains_[i]-leftGains_[i])*smoothing; rightGains_[i] += (targetRightGains_[i]-rightGains_[i])*smoothing; }
    for (auto& voice : voices_) {
        if (!voice.active) continue;
        const auto index = static_cast<std::size_t>(voice.position);
        const auto frames = voice.sample ? voice.sample->frames() : testSample_.size();
        const auto next = std::min(index + 1, frames - 1);
        const double fraction = voice.position - static_cast<double>(index);
        double l, r;
        if (voice.sample) {
            const auto& s = *voice.sample; auto ch = static_cast<std::size_t>(s.channels);
            const auto previous=index?index-1:index,following=std::min(index+2,frames-1);
            auto cubic=[&](std::size_t channel){const double a=s.pcm[previous*ch+channel],b=s.pcm[index*ch+channel],c=s.pcm[next*ch+channel],d=s.pcm[following*ch+channel],t=fraction;return b+.5*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)));};
            l=cubic(0);auto rc=ch-1;r=cubic(rc);
            auto i = voice.instrument; double env = decays_[i] == 0 ? 1 : std::exp(-decays_[i]*static_cast<double>(voice.elapsed));
            l *= leftGains_[i]*env*voice.gainVariation*voice.velocityGain; r *= rightGains_[i]*env*voice.gainVariation*voice.velocityGain;
            voice.position += s.sampleRate/sampleRate_*rates_[i]*voice.rateVariation;
        } else { l = r = testSample_[index] + (testSample_[next] - testSample_[index])*fraction; voice.position += step_; }
        if (voice.fadeLength) { double fade = 1-double(voice.fadePosition)/voice.fadeLength; l *= fade; r *= fade; if (++voice.fadePosition >= voice.fadeLength) voice.active = false; }
        voice.lastLeft = l; voice.lastRight = r;meters_[voice.instrument]=std::max(meters_[voice.instrument],std::max(std::abs(l),std::abs(r)));buses[static_cast<std::size_t>(voice.output)][0] += l; buses[static_cast<std::size_t>(voice.output)][1] += r; ++voice.elapsed;
        if (voice.position >= static_cast<double>(frames)) voice.active = false;
    }
    for(std::size_t b=0;b<kOutputBuses;++b)if(stealRemaining_[b]){buses[b][0]+=stealTails_[b][0];buses[b][1]+=stealTails_[b][1];--stealRemaining_[b];if(stealRemaining_[b]){stealTails_[b][0]*=double(stealRemaining_[b])/(stealRemaining_[b]+1);stealTails_[b][1]*=double(stealRemaining_[b])/(stealRemaining_[b]+1);}else stealTails_[b]={};}
    for (auto& bus : buses) { bus[0] *= gain_; bus[1] *= gain_; }
    return buses;
}

std::array<double, 2> Engine::nextFrame() noexcept { return nextFrameBuses()[0]; }

void Engine::activate(Playback* p, bool testTone) noexcept {
    panic(); playback_ = p; testTone_ = testTone; selection_ = {};
    if (p) { std::fill(p->counters.begin(), p->counters.end(), 0); std::fill(p->last.begin(), p->last.end(), -1); }
    settings_ = {}; rebuildRoutes(); updateSettings();
}
void Engine::setGlobalTune(double tune) noexcept { if (std::isfinite(tune)) { tune=std::clamp(tune,-12.0,12.0); if(tune!=globalTune_) { globalTune_=tune;updateSettings(); } } }
void Engine::setInstrument(std::size_t index, const InstrumentSettings& s) noexcept {
    if (index >= settings_.size() || !std::isfinite(s.gain) || !std::isfinite(s.pan) || !std::isfinite(s.tune) || !std::isfinite(s.decay)) return;
    const auto& old = settings_[index];
    if (s.gain == old.gain && s.pan == old.pan && s.tune == old.tune && s.decay == old.decay && s.mute == old.mute && s.solo == old.solo &&
        s.output==old.output&&s.velocityCurve==old.velocityCurve&&s.velocityStrength==old.velocityStrength&&s.variation==old.variation&&s.velocityBoundaries==old.velocityBoundaries&&s.customVelocity==old.customVelocity&&s.midiNote==old.midiNote&&s.stopNote==old.stopNote&&s.voiceLimit==old.voiceLimit)return;
    settings_[index] = s; updateSettings();
    rebuildRoutes();
}
void Engine::rebuildRoutes() noexcept {
    routes_.fill(-1); if (!playback_) return; routes_ = playback_->kit->routes;
    const auto& kit=*playback_->kit;
    for(std::size_t i=0;i<kit.instruments.size();++i) if(settings_[i].midiNote>=0 && !kit.instruments[i].articulations.empty()) {
        const auto art=kit.instruments[i].articulations.front();
        for(auto& route:routes_)if(route==static_cast<int>(art))route=-1;
        for(int ch=0;ch<16;++ch)routes_[static_cast<std::size_t>(ch*128+settings_[i].midiNote)]=static_cast<int>(art);
    }
}
void Engine::updateSettings() noexcept {
    bool anySolo = false; if (playback_) for (std::size_t i=0;i<playback_->kit->instruments.size();++i) anySolo = anySolo || settings_[i].solo;
    for (std::size_t i=0;i<settings_.size();++i) {
        const auto& s = settings_[i]; double gain = s.gain, pan = s.pan;
        if (playback_ && i < playback_->kit->instruments.size()) { const auto& inst = playback_->kit->instruments[i]; gain += inst.gain + playback_->kit->masterDb; pan = std::clamp(pan + inst.pan, -1.0, 1.0); }
        const double g = s.mute || (anySolo && !s.solo) ? 0 : std::pow(10.0,std::clamp(gain,-192.0,48.0)/20);
        targetLeftGains_[i] = g*(1-std::max(pan,0.0)); targetRightGains_[i] = g*(1+std::min(pan,0.0));
        if(!activeVoices()) { leftGains_[i]=targetLeftGains_[i];rightGains_[i]=targetRightGains_[i]; }
        rates_[i] = std::pow(2.0,(std::clamp(s.tune,-12.0,12.0)+globalTune_)/12);
        decays_[i] = s.decay <= 0 ? 0 : std::log(1000.0)/(std::max(0.01,s.decay)*sampleRate_);
    }
}

std::size_t Engine::activeVoices() const noexcept {
    std::size_t count = 0;
    for (const auto& voice : voices_) if (voice.active) ++count;
    return count;
}

} // namespace drumbuddy
