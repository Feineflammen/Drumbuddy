#include "vst3/processor.h"
#include "vst3/controller.h"
#include "vst3/ids.h"
#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace drumbuddy::vst3;

BEGIN_FACTORY_DEF("DrumBuddy", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(kProcessorId), PClassInfo::kManyInstances,
    kVstAudioEffectClass, "DrumBuddy", 0, "Instrument|Drum", kVersion,
    kVstVersionString, Processor::createInstance)
DEF_CLASS2(INLINE_UID_FROM_FUID(kControllerId), PClassInfo::kManyInstances,
    kVstComponentControllerClass, "DrumBuddy Controller", 0, "", kVersion,
    kVstVersionString, Controller::createInstance)
END_FACTORY
