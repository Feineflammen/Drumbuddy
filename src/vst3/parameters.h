#pragma once
#include "core/engine.h"
#include "vst3/ids.h"
#include <algorithm>
#include <cmath>

namespace drumbuddy::vst3 {
inline constexpr Steinberg::Vst::ParamID kVelocityCurveId = 0x101, kGlobalTuneId = 0x102, kPanicId = 0x103, kRoundRobinId = 0x104;
inline constexpr Steinberg::Vst::ParamID kInstrumentBase = 0x1000, kInstrumentExtendedBase = 0x2000, kInstrumentAuxBase=0x3000;
inline constexpr std::size_t kGlobalParams = 5, kLegacyInstrumentParams = 6, kExtendedInstrumentParams = 7, kAuxInstrumentParams=3;
inline constexpr std::size_t kInstrumentParams = kLegacyInstrumentParams + kExtendedInstrumentParams+kAuxInstrumentParams;
inline constexpr std::size_t kParamCount = kGlobalParams + kMaxInstruments*kInstrumentParams;
enum InstrumentParam { Gain, Pan, Tune, Decay, Mute, Solo, Output, InstrumentVelocityCurve, VelocityStrength, Boundary1, Boundary2, Boundary3, Variation, MidiNote, StopNote, VoiceLimit };

inline Steinberg::Vst::ParamID paramId(std::size_t index) {
    if(index < kGlobalParams) return static_cast<Steinberg::Vst::ParamID>(kMasterGainId+index);
    const auto relative=index-kGlobalParams, slot=relative/kInstrumentParams, local=relative%kInstrumentParams;
    if(local<kLegacyInstrumentParams)return static_cast<Steinberg::Vst::ParamID>(kInstrumentBase+slot*kLegacyInstrumentParams+local);
    if(local<kLegacyInstrumentParams+kExtendedInstrumentParams)return static_cast<Steinberg::Vst::ParamID>(kInstrumentExtendedBase+slot*kExtendedInstrumentParams+local-kLegacyInstrumentParams);
    return static_cast<Steinberg::Vst::ParamID>(kInstrumentAuxBase+slot*kAuxInstrumentParams+local-kLegacyInstrumentParams-kExtendedInstrumentParams);
}
inline int paramIndex(Steinberg::Vst::ParamID id) {
    if(id>=kMasterGainId && id<kMasterGainId+kGlobalParams)return static_cast<int>(id-kMasterGainId);
    if(id>=kInstrumentBase && id<kInstrumentBase+kMaxInstruments*kLegacyInstrumentParams) {
        const auto r=static_cast<std::size_t>(id-kInstrumentBase);return static_cast<int>(kGlobalParams+(r/kLegacyInstrumentParams)*kInstrumentParams+r%kLegacyInstrumentParams);
    }
    if(id>=kInstrumentExtendedBase && id<kInstrumentExtendedBase+kMaxInstruments*kExtendedInstrumentParams) {
        const auto r=static_cast<std::size_t>(id-kInstrumentExtendedBase);return static_cast<int>(kGlobalParams+(r/kExtendedInstrumentParams)*kInstrumentParams+kLegacyInstrumentParams+r%kExtendedInstrumentParams);
    }
    if(id>=kInstrumentAuxBase&&id<kInstrumentAuxBase+kMaxInstruments*kAuxInstrumentParams){const auto r=static_cast<std::size_t>(id-kInstrumentAuxBase);return static_cast<int>(kGlobalParams+(r/kAuxInstrumentParams)*kInstrumentParams+kLegacyInstrumentParams+kExtendedInstrumentParams+r%kAuxInstrumentParams);}
    return -1;
}
inline double plain(std::size_t index,double v) {
    v=std::clamp(v,0.0,1.0);
    if(index==0)return normalizedToDb(v);if(index==1)return std::round(v*2);if(index==2)return v*24-12;if(index==3)return v;if(index==4)return std::round(v);
    switch((index-kGlobalParams)%kInstrumentParams) {
    case Gain:return v*120-96;case Pan:return v*2-1;case Tune:return v*24-12;case Decay:return v*20;
    case Mute:case Solo:return v>=0.5?1:0;case Output:return std::round(v*static_cast<double>(kOutputBuses-1));
    case InstrumentVelocityCurve:return v*2-1;case VelocityStrength:case Variation:return v;
    case Boundary1:case Boundary2:case Boundary3:return std::round(2+v*125);
    case MidiNote:case StopNote:return std::round(-1+v*128);case VoiceLimit:return std::round(1+v*31);default:return 0;
    }
}
inline double normalized(std::size_t index,double value) {
    if(index==0)return dbToNormalized(value);if(index==1)return std::clamp(value/2,0.0,1.0);if(index==2)return std::clamp((value+12)/24,0.0,1.0);if(index==3)return value;if(index==4)return value>=0.5?1:0;
    switch((index-kGlobalParams)%kInstrumentParams) {
    case Gain:return std::clamp((value+96)/120,0.0,1.0);case Pan:return std::clamp((value+1)/2,0.0,1.0);case Tune:return std::clamp((value+12)/24,0.0,1.0);case Decay:return std::clamp(value/20,0.0,1.0);
    case Output:return std::clamp(value/static_cast<double>(kOutputBuses-1),0.0,1.0);case InstrumentVelocityCurve:return std::clamp((value+1)/2,0.0,1.0);
    case Boundary1:case Boundary2:case Boundary3:return std::clamp((value-2)/125,0.0,1.0);case MidiNote:case StopNote:return std::clamp((value+1)/128,0.0,1.0);case VoiceLimit:return std::clamp((value-1)/31,0.0,1.0);default:return std::clamp(value,0.0,1.0);
    }
}
inline double defaultParam(std::size_t index) {
    if(index==0)return dbToNormalized(kDefaultMasterDb);if(index==4)return 1;
    if(index>=kGlobalParams) {const auto p=(index-kGlobalParams)%kInstrumentParams;if(p==Boundary1)return normalized(index,32);if(p==Boundary2)return normalized(index,64);if(p==Boundary3)return normalized(index,96);if(p==Variation)return 0.1;if(p==MidiNote||p==StopNote)return normalized(index,-1);if(p==VoiceLimit)return normalized(index,8);}
    return normalized(index,0);
}
}
