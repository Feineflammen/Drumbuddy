#pragma once
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace drumbuddy::vst3 {
// Permanent identities. Do not regenerate between builds or platforms.
inline const Steinberg::FUID kProcessorId(0xD82D9D8C, 0xC2754B88, 0x934DE7AC, 0x725BE711);
inline const Steinberg::FUID kControllerId(0x506B174D, 0xDA334B0C, 0xBFF90E0B, 0x9404A7DC);
inline constexpr Steinberg::Vst::ParamID kMasterGainId = 0x100;
inline constexpr char kVersion[] = "0.2.0";
} // namespace drumbuddy::vst3
