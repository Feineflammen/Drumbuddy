#include "vst3/processor.h"
#include "vst3/controller.h"
#include "vst3/ids.h"
#include "vst3/state_stream.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "check.h"
#include "generated_fixture.h"
#include <algorithm>
#include <array>
#include <limits>
#include <type_traits>
#include <vector>
#include <chrono>
#include <thread>
#include <filesystem>
#ifdef _WIN32
#include "ui/editor_win.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#undef near
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace drumbuddy;
using namespace drumbuddy::vst3;

namespace {
const std::filesystem::path referenceKit=drumbuddy::tests::generatedReferenceKit("adapter-tests");
struct CountingHandler final : IComponentHandler {
    int begins=0,performs=0,ends=0,restarts=0;
    tresult PLUGIN_API beginEdit(ParamID)override{++begins;return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID,ParamValue)override{++performs;return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID)override{++ends;return kResultOk;}
    tresult PLUGIN_API restartComponent(int32)override{++restarts;return kResultOk;}
    tresult PLUGIN_API queryInterface(const TUID,void**)override{return kNoInterface;}
    uint32 PLUGIN_API addRef()override{return 1000;}
    uint32 PLUGIN_API release()override{return 1000;}
};
struct Instance {
    Processor processor;
    explicit Instance(double rate = 48000, int32 format = kSample32, int32 maxBlock = 1024) {
        check(processor.initialize(nullptr) == kResultOk, "initialize processor");
        ProcessSetup setup{};
        setup.sampleRate = rate;
        setup.maxSamplesPerBlock = maxBlock;
        setup.symbolicSampleSize = format;
        setup.processMode = kOffline;
        check(processor.setupProcessing(setup) == kResultOk, "setup processor");
        check(processor.setActive(true) == kResultOk, "activate");
        check(processor.setProcessing(true) == kResultOk, "start processing");
    }
    ~Instance() {
        processor.setProcessing(false);
        processor.setActive(false);
        processor.terminate();
    }
};

Event note(int offset, int pitch = 36, float velocity = 1.0f) {
    Event e{};
    e.type = Event::kNoteOnEvent;
    e.busIndex = 0;
    e.sampleOffset = offset;
    e.noteOn.channel = 0;
    e.noteOn.pitch = static_cast<int16>(pitch);
    e.noteOn.velocity = velocity;
    e.noteOn.noteId = -1;
    return e;
}

std::string previewStatusJson() {
    const char* ids[]{"olli_01","olli_02","olli_03","olli_04","olli_05","olli_06","olli_07","olli_08","olli_09","olli_10","olli_11","olli_12"};
    const char* names[]{"BD","SD","TH","TM","TL","HH","Crash 1","Crash 2","Splash","Ride","China","Kuhglocke"};
    const int notes[]{36,38,48,45,41,42,49,57,54,51,58,56};std::string json=R"({"status":"Kit geladen","kit_name":"Olli's Set","kit_wavs":448,"kit_id":"preview","path":"","sample_rate":48000,"active_voices":6,"voice_capacity":128,"master_peak":0.7,"instruments":[)";
    for(int i=0;i<12;++i){if(i)json+=',';json+="{\"id\":\""+std::string(ids[i])+"\",\"name\":\""+names[i]+"\",\"notes\":\""+std::to_string(notes[i])+"\"}";}json+=R"(],"activity":1,"note":38,"velocity":112,"from_host":true,"articulation":0,"layer":0,"rr":2,"changed":true,"changed_channels":[)";
    for(int i=0;i<12;++i){if(i)json+=',';json+=(i==1||i==9?"true":"false");}json+=R"(],"values":[)";for(std::size_t i=0;i<kParamCount;++i){if(i)json+=',';double v=defaultParam(i);if(i>=kGlobalParams){const auto slot=(i-kGlobalParams)/kInstrumentParams,local=(i-kGlobalParams)%kInstrumentParams;if(slot<12&&local==Gain)v=normalized(i,-.5-static_cast<double>(slot)*.8);if(slot<12&&local==Pan)v=normalized(i,(static_cast<int>(slot)%5-2)*.15);}json+=std::to_string(v);}json+=R"(],"midi":[)";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=i<12?std::to_string(notes[i]):"-1";}json+=R"(],"stop":[)";for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+="-1";}json+=R"(],"voices":[)";for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+="8";}json+=R"(],"custom":[)";for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+="false";}json+=R"(],"instrument_activity":[)";for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=i==1||i==9?"1":"0";}json+=R"(],"meters":[)";for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=i<12?std::to_string((i%4+1)*.14):"0";}return json+"]}";
}

template<class Sample> std::vector<double> renderTimeline(double rate, const std::vector<int>& blocks) {
    constexpr bool isDouble = std::is_same_v<Sample, double>;
    const int total = static_cast<int>(rate);
    Instance instance(rate, isDouble ? kSample64 : kSample32);
    std::vector<Sample> left(total), right(total);
    EventList events;
    const std::array<int, 3> hits{37, 1000, 1999};
    int frame = 0;
    std::size_t blockIndex = 0;
    while (frame < total) {
        const int size = std::min(blocks[blockIndex++ % blocks.size()], total - frame);
        events.clear();
        for (const auto hit : hits) {
            if (hit >= frame && hit < frame + size) {
                auto e = note(hit - frame);
                check(events.addEvent(e) == kResultOk, "add note");
            }
        }
        AudioBusBuffers bus{};
        Sample* channels[]{left.data() + frame, right.data() + frame};
        bus.numChannels = 2;
        if constexpr (isDouble) bus.channelBuffers64 = channels;
        else bus.channelBuffers32 = channels;
        ProcessData data{};
        data.symbolicSampleSize = isDouble ? kSample64 : kSample32;
        data.numSamples = size;
        data.numOutputs = 1;
        data.outputs = &bus;
        data.inputEvents = &events;
        check(instance.processor.process(data) == kResultOk, "render block");
        frame += size;
    }
    for (int i = 0; i < total; ++i) near(left[i], right[i], 0, "stereo output");
    for (int i = 0; i <= 37; ++i) near(left[i], 0, 0, "sample-accurate note start");
    check(std::abs(left[38]) > 0, "first sample after hit");
    return {left.begin(), left.end()};
}
}

int main() {
    int passed = 0;
    try {
        runTest("stereo bus negotiation", [] {
            Instance instance;
            auto stereo = SpeakerArr::kStereo;
            auto mono = SpeakerArr::kMono;
            check(instance.processor.getBusCount(kAudio, kInput) == 0, "instrument has no audio input");
            check(instance.processor.getBusCount(kAudio, kOutput) == static_cast<int32>(kOutputBuses), "seven stereo outputs");
            check(instance.processor.getBusCount(kEvent, kInput) == 1, "MIDI input");
            check(instance.processor.setBusArrangements(nullptr, 0, &stereo, 1) == kResultTrue, "stereo accepted");
            std::array<SpeakerArrangement,kOutputBuses> all{};all.fill(stereo);check(instance.processor.setBusArrangements(nullptr,0,all.data(),static_cast<int32>(all.size()))==kResultTrue,"all stereo outputs accepted");
            check(instance.processor.setBusArrangements(nullptr, 0, &mono, 1) == kResultFalse, "mono rejected");
        }, passed);
        runTest("permanent legacy and extension parameter IDs",[]{
            check(paramId(kGlobalParams+Gain)==kInstrumentBase,"slot 1 legacy base");check(paramId(kGlobalParams+kInstrumentParams+Gain)==kInstrumentBase+kLegacyInstrumentParams,"slot 2 legacy stride");check(paramId(kGlobalParams+Output)==kInstrumentExtendedBase,"extension base");check(paramId(kGlobalParams+kInstrumentParams+Output)==kInstrumentExtendedBase+kExtendedInstrumentParams,"extension stride");check(paramId(kGlobalParams+MidiNote)==kInstrumentAuxBase,"aux base");for(std::size_t i=0;i<kParamCount;++i)check(paramIndex(paramId(i))==static_cast<int>(i),"parameter ID inverse");
        },passed);
        runTest("controller drag is one host gesture and one undo step",[]{
            Controller controller;CountingHandler handler;check(controller.initialize(nullptr)==kResultOk,"gesture controller init");check(controller.setComponentHandler(&handler)==kResultOk,"component handler");const auto before=controller.getParamNormalized(kMasterGainId);check(controller.beginGesture(0),"begin gesture");controller.gesture(0,.2);controller.gesture(0,.3);controller.gesture(0,.4);controller.endGesture(0);check(handler.begins==1&&handler.performs==3&&handler.ends==1,"one begin/end around all drag updates");near(controller.getParamNormalized(kMasterGainId),.4,1e-12,"gesture final value");check(controller.undo(),"gesture undo");near(controller.getParamNormalized(kMasterGainId),before,1e-12,"gesture undo restores start");check(!controller.undo(),"gesture produced one undo item");controller.setComponentHandler(nullptr);controller.terminate();
        },passed);
        runTest("sample-accurate MIDI, variable blocks, float32/64, offline", [] {
            for (const auto rate : {44100.0, 48000.0, 96000.0}) {
                const auto baseline = renderTimeline<float>(rate, {512});
                const auto changing = renderTimeline<float>(rate, {1, 7, 31, 64, 127, 513, 1024});
                const auto doubles = renderTimeline<double>(rate, {7, 512, 93});
                check(baseline == changing, "block boundaries must not change audio");
                for (std::size_t i = 0; i < baseline.size(); ++i)
                    near(doubles[i], baseline[i], 3e-8, "32/64-bit render consistency");
            }
        }, passed);
        runTest("note-off does not truncate one-shot", [] {
            Instance instance;
            std::array<float, 256> left{}, right{};
            float* channels[]{left.data(), right.data()};
            AudioBusBuffers bus{}; bus.numChannels = 2; bus.channelBuffers32 = channels;
            EventList events;
            auto on = note(0); events.addEvent(on);
            Event off{}; off.type = Event::kNoteOffEvent; off.sampleOffset = 5; off.noteOff.pitch = 36;
            events.addEvent(off);
            ProcessData data{}; data.symbolicSampleSize = kSample32; data.numSamples = 256;
            data.numOutputs = 1; data.outputs = &bus; data.inputEvents = &events;
            check(instance.processor.process(data) == kResultOk, "render one-shot");
            Engine reference; reference.noteOn(1, 36, 127);
            for (int i = 0; i < 256; ++i) near(left[i], reference.nextFrame()[0], 1e-8, "one-shot after off");
        }, passed);
        runTest("gain automation uses its sample offset", [] {
            Instance instance;
            std::array<float, 256> left{}, right{};
            float* channels[]{left.data(), right.data()};
            AudioBusBuffers bus{}; bus.numChannels = 2; bus.channelBuffers32 = channels;
            EventList events; auto on = note(0); events.addEvent(on);
            ParameterChanges changes;
            int32 index = 0;
            auto* queue = changes.addParameterData(kMasterGainId, index);
            queue->addPoint(123, dbToNormalized(-24), index);
            ProcessData data{}; data.symbolicSampleSize = kSample32; data.numSamples = 256;
            data.numOutputs = 1; data.outputs = &bus; data.inputEvents = &events;
            data.inputParameterChanges = &changes;
            check(instance.processor.process(data) == kResultOk, "render automation");
            Engine reference; reference.noteOn(1, 36, 127);
            for (int i = 0; i < 256; ++i) {
                if (i == 123) reference.setMasterDb(-24);
                near(left[i], reference.nextFrame()[0], 1e-8, "gain point timing");
            }
        }, passed);
        runTest("parameter flush without audio buffers and state/controller restore", [] {
            Instance instance;
            ParameterChanges changes; int32 index = 0;
            auto* queue = changes.addParameterData(kMasterGainId, index);
            queue->addPoint(0, dbToNormalized(-6), index);
            ProcessData flush{}; flush.symbolicSampleSize = kSample32; flush.inputParameterChanges = &changes;
            check(instance.processor.process(flush) == kResultOk, "zero frame flush");
            MemoryStream state;
            check(instance.processor.getState(&state) == kResultOk, "get state");
            check(state.getSize() == static_cast<TSize>(kStateBytes), "state size");
            Instance restored;
            state.seek(0, IBStream::kIBSeekSet, nullptr);
            check(restored.processor.setState(&state) == kResultOk, "restore processor");
            Controller controller;
            check(controller.initialize(nullptr) == kResultOk, "initialize controller");
            state.seek(0, IBStream::kIBSeekSet, nullptr);
            check(controller.setComponentState(&state) == kResultOk, "restore controller");
            near(controller.getParamNormalized(kMasterGainId), dbToNormalized(-6), 1e-12, "controller gain");
            MemoryStream second;
            check(restored.processor.getState(&second) == kResultOk, "get restored state");
            check(std::equal(state.getData(), state.getData() + state.getSize(), second.getData()), "state bytes");
            controller.terminate();
        }, passed);
        runTest("corrupt/truncated state rejected without changing gain", [] {
            Instance instance;
            auto invalid = encodeState(0); invalid[4] = 2;
            MemoryStream input(invalid.data(), invalid.size());
            check(instance.processor.setState(&input) != kResultOk, "future state version rejected");
            MemoryStream shortInput(invalid.data(), 7);
            check(instance.processor.setState(&shortInput) != kResultOk, "truncated state rejected");
            MemoryStream output;
            instance.processor.getState(&output);
            output.seek(0, IBStream::kIBSeekSet, nullptr);
            double db = 0;
            check(readState(&output, db), "read current state");
            near(db, kDefaultMasterDb, 0, "previous state retained");
        }, passed);
        runTest("suspend/resume stops old voices", [] {
            Instance instance;
            std::array<float, 256> left{}, right{};
            float* channels[]{left.data(), right.data()};
            AudioBusBuffers bus{}; bus.numChannels = 2; bus.channelBuffers32 = channels;
            EventList events; auto on = note(0); events.addEvent(on);
            ProcessData data{}; data.symbolicSampleSize = kSample32; data.numSamples = 256;
            data.numOutputs = 1; data.outputs = &bus; data.inputEvents = &events;
            instance.processor.process(data);
            instance.processor.setProcessing(false); instance.processor.setActive(false);
            instance.processor.setActive(true); instance.processor.setProcessing(true);
            data.inputEvents = nullptr;
            check(instance.processor.process(data) == kResultOk, "resumed process");
            check(std::all_of(left.begin(), left.end(), [](float x) { return x == 0; }), "old voices stopped");
            check(bus.silenceFlags == 3, "silence flags");
        }, passed);
        runTest("async kit activation, sample audio and v2 state/controller", [] {
            Instance instance;
            PlayerState requested; requested.kitPath=std::filesystem::absolute(referenceKit/"kit.json").u8string();requested.master=-3;requested.curve=1;requested.tune=0;requested.roundRobinMode=0;
            requested.instruments["snare"]={-6,0.5,2,0.4,false,true};
            instance.processor.requestKit(requested,true);
            ProcessData flush{};flush.symbolicSampleSize=kSample32;
            bool ready=false;
            for(int i=0;i<500;++i) {instance.processor.process(flush);auto s=instance.processor.snapshotState();if(s.kitId=="reference_kit" && s.instruments.size()==3){ready=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(2));}
            check(ready,"kit becomes active");
            std::array<float,256> l{},r{};float* channels[]{l.data(),r.data()};AudioBusBuffers bus{};bus.numChannels=2;bus.channelBuffers32=channels;
            EventList events;auto on=note(17,38,1);events.addEvent(on);
            ProcessData data{};data.symbolicSampleSize=kSample32;data.numSamples=256;data.numOutputs=1;data.outputs=&bus;data.inputEvents=&events;
            check(instance.processor.process(data)==kResultOk,"external kit process");check(std::any_of(l.begin()+18,l.end(),[](float v){return v!=0;}),"external sample audio");
            for(int i=0;i<17;++i)near(l[static_cast<std::size_t>(i)],0,0,"external sample offset");
            MemoryStream state;check(instance.processor.getState(&state)==kResultOk,"v2 save");check(state.getSize()>16,"v2 variable state");
            state.seek(0,IBStream::kIBSeekSet,nullptr);PlayerState restored;check(readPlayerState(&state,restored),"v2 decode");check(restored.kitId=="reference_kit" && restored.instruments.size()==3,"identity and all instrument states");near(restored.instruments.at("snare").tune,2,1e-12,"tune restore");check(restored.instruments.at("snare").solo,"solo restore");
            Controller controller;check(controller.initialize(nullptr)==kResultOk,"v2 controller init");state.seek(0,IBStream::kIBSeekSet,nullptr);check(controller.setComponentState(&state)==kResultOk,"v2 controller restore");near(controller.getParamNormalized(kMasterGainId),dbToNormalized(-3),1e-12,"v2 controller master");controller.terminate();
            Instance second;state.seek(0,IBStream::kIBSeekSet,nullptr);check(second.processor.setState(&state)==kResultOk,"v2 restore queues kit load");
            for(int i=0;i<500;++i){second.processor.process(flush);auto s=second.processor.snapshotState();if(s.instruments.size()==3 && s.kitId=="reference_kit")break;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
            check(second.processor.process(data)==kResultOk,"restored render");
        }, passed);
        runTest("failed kit load retains active kit; missing project kit is silent", [] {
            Instance instance;PlayerState s;s.kitPath="C:/drumbuddy-intentionally-missing/kit.json";s.kitId="missing_kit";s.master=-8;s.instruments["snare"]={-4,0.3,2,0,false,false};
            instance.processor.requestKit(s,true);ProcessData flush{};flush.symbolicSampleSize=kSample32;bool failed=false;
            for(int i=0;i<500;++i){instance.processor.process(flush);auto status=parseJson(instance.processor.statusJson()).at("status").text();if(status.find("KIT FEHLT")!=std::string::npos){instance.processor.process(flush);failed=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(2));}
            check(failed,"missing kit status");auto snapshot=instance.processor.snapshotState();check(snapshot.kitId=="missing_kit" && snapshot.instruments.count("snare"),"missing kit settings preserved");near(snapshot.master,-8,1e-12,"missing kit gain");
            std::array<float,256> l{},r{};float* channels[]{l.data(),r.data()};AudioBusBuffers bus{};bus.numChannels=2;bus.channelBuffers32=channels;EventList events;auto on=note(0);events.addEvent(on);ProcessData data{};data.symbolicSampleSize=kSample32;data.numSamples=256;data.outputs=&bus;data.numOutputs=1;data.inputEvents=&events;instance.processor.process(data);check(std::all_of(l.begin(),l.end(),[](float v){return v==0;}),"no synthetic fallback for missing kit");
        }, passed);
        runTest("multi-out routing and inactive-bus fallback",[]{
            Instance instance;PlayerState requested;requested.kitPath=(referenceKit/"kit.json").u8string();requested.roundRobinMode=0;instance.processor.requestKit(requested,true);ProcessData flush{};flush.symbolicSampleSize=kSample32;for(int i=0;i<500;++i){instance.processor.process(flush);if(instance.processor.snapshotState().kitId=="reference_kit")break;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
            std::array<std::array<float,256>,kOutputBuses> left{},right{};std::array<std::array<float*,2>,kOutputBuses> channels{};std::array<AudioBusBuffers,kOutputBuses> buses{};for(std::size_t i=0;i<kOutputBuses;++i){channels[i]={left[i].data(),right[i].data()};buses[i].numChannels=2;buses[i].channelBuffers32=channels[i].data();}
            EventList events;auto on=note(0,38,1);events.addEvent(on);ParameterChanges changes;int32 queueIndex=0;const auto outputIndex=kGlobalParams+2*kInstrumentParams+Output;changes.addParameterData(paramId(outputIndex),queueIndex)->addPoint(0,normalized(outputIndex,2),queueIndex);ProcessData data{};data.symbolicSampleSize=kSample32;data.numSamples=256;data.numOutputs=static_cast<int32>(kOutputBuses);data.outputs=buses.data();data.inputEvents=&events;data.inputParameterChanges=&changes;check(instance.processor.process(data)==kResultOk,"multi-out render");check(std::all_of(left[0].begin(),left[0].end(),[](float x){return x==0;}),"main remains silent");check(std::any_of(left[2].begin(),left[2].end(),[](float x){return x!=0;}),"snare output receives audio");
            left[0].fill(0);right[0].fill(0);events.clear();events.addEvent(on);data.numOutputs=1;data.outputs=buses.data();data.inputParameterChanges=nullptr;check(instance.processor.process(data)==kResultOk,"fallback render");check(std::any_of(left[0].begin(),left[0].end(),[](float x){return x!=0;}),"inactive group falls back to main");
            left[0].fill(0);right[0].fill(0);events.clear();auto remapped=note(0,39,1);events.addEvent(remapped);ParameterChanges mapping;queueIndex=0;const auto midiIndex=kGlobalParams+2*kInstrumentParams+MidiNote;mapping.addParameterData(paramId(midiIndex),queueIndex)->addPoint(0,normalized(midiIndex,39),queueIndex);data.inputParameterChanges=&mapping;check(instance.processor.process(data)==kResultOk,"automated MIDI mapping");check(std::any_of(left[0].begin(),left[0].end(),[](float x){return x!=0;}),"remapped note triggers sample");
        },passed);
        runTest("MIDI all-notes-off zero value and parameter timing", [] {
            Instance instance;std::array<float,256> l{},r{};float* channels[]{l.data(),r.data()};AudioBusBuffers bus{};bus.numChannels=2;bus.channelBuffers32=channels;EventList events;auto on=note(0);events.addEvent(on);ParameterChanges changes;int32 index=0;changes.addParameterData(kPanicId,index)->addPoint(50,0,index);ProcessData data{};data.symbolicSampleSize=kSample32;data.numSamples=256;data.numOutputs=1;data.outputs=&bus;data.inputEvents=&events;data.inputParameterChanges=&changes;instance.processor.process(data);check(l[49]!=0,"sound before panic");for(int i=50;i<256;++i)near(l[static_cast<std::size_t>(i)],0,0,"zero value CC panic");
            Controller c;c.initialize(nullptr);ParamID id=0;check(c.getMidiControllerAssignment(0,9,kCtrlAllNotesOff,id)==kResultTrue && id==kPanicId,"CC123 mapping");c.terminate();
        }, passed);
        runTest("polyphonic instrument activity and status telemetry",[]{
            Instance instance;PlayerState requested;requested.kitPath=(referenceKit/"kit.json").u8string();requested.roundRobinMode=0;instance.processor.requestKit(requested,true);ProcessData flush{};flush.symbolicSampleSize=kSample32;bool ready=false;for(int i=0;i<500;++i){instance.processor.process(flush);if(instance.processor.snapshotState().kitId=="reference_kit"){ready=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(2));}check(ready,"telemetry kit ready");
            check(parseJson(instance.processor.statusJson()).at("activity").integer(0,100)==0,"newly loaded kit has empty note history");std::array<float,256> left{},right{};float* channels[]{left.data(),right.data()};AudioBusBuffers bus{};bus.numChannels=2;bus.channelBuffers32=channels;EventList events;auto kick=note(0,36,1),snare=note(0,38,.8f);events.addEvent(kick);events.addEvent(snare);ProcessData data{};data.symbolicSampleSize=kSample32;data.numSamples=256;data.numOutputs=1;data.outputs=&bus;data.inputEvents=&events;check(instance.processor.process(data)==kResultOk,"polyphonic telemetry render");const auto status=parseJson(instance.processor.statusJson());check(status.at("activity").integer(2,100)>=2&&status.at("sample_rate").numeric()==48000&&status.at("from_host").boolean,"status activity, sample rate and DAW source");bool kickReported=false,snareReported=false;for(std::size_t i=0;i<status.at("instruments").items().size();++i){const auto id=status.at("instruments").array[i].at("id").text();const auto activity=status.at("instrument_activity").array[i].integer(0,100);if(id=="kick")kickReported=activity>0;if(id=="snare")snareReported=activity>0;}check(kickReported&&snareReported,"both simultaneous instruments reported");check(status.at("active_voices").integer(0,100)>0&&status.at("voice_capacity").integer(1,1000)>=24,"voice totals reported");check(status.at("master_peak").numeric()>0,"master peak reported");check(status.at("kit_name").text()=="Fresh Windows synthetic fixture"&&status.at("kit_wavs").integer(1,100)==7,"structured kit metadata");HostMessage audition;audition.setMessageID("DB.Audition");audition.getAttributes()->setInt("note",38);audition.getAttributes()->setInt("velocity",100);check(instance.processor.notify(&audition)==kResultOk,"UI audition queued");data.inputEvents=nullptr;check(instance.processor.process(data)==kResultOk,"UI audition rendered");check(!parseJson(instance.processor.statusJson()).at("from_host").boolean,"UI audition is not labeled DAW MIDI");instance.processor.requestKit(requested,true);bool historyReset=false;for(int i=0;i<500;++i){instance.processor.process(flush);if(parseJson(instance.processor.statusJson()).at("activity").integer(0,100)==0){historyReset=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(2));}check(historyReset,"kit reload resets note history");
        },passed);
#ifdef _WIN32
        runTest("native HWND editor text layout at three sizes and DPI scales", [] {
            HostApplication host;Controller controller;check(controller.initialize(&host)==kResultOk,"editor controller init");const auto preview=previewStatusJson();auto emptyPreview=preview;const auto activityPosition=emptyPreview.find("\"activity\":1");check(activityPosition!=std::string::npos,"preview activity field");emptyPreview.replace(activityPosition,12,"\"activity\":0");const auto peakPosition=emptyPreview.find("\"master_peak\":0.7");check(peakPosition!=std::string::npos,"preview peak field");emptyPreview.replace(peakPosition,17,"\"master_peak\":0");HostMessage message;message.setMessageID("DB.Status");message.getAttributes()->setBinary("json",emptyPreview.data(),static_cast<uint32>(emptyPreview.size()));check(controller.notify(&message)==kResultOk,"empty preview status accepted");
            HWND parent=CreateWindowExW(0,L"STATIC",L"DrumBuddy test",WS_OVERLAPPED|WS_VISIBLE,-32000,-32000,1500,950,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);check(parent!=nullptr,"native parent");
            for(int i=0;i<5;++i){auto* rawView=controller.createView(ViewType::kEditor);auto* native=dynamic_cast<EditorWin*>(rawView);auto view=owned(rawView);check(bool(view)&&native,"create native editor");check(view->attached(parent,kPlatformTypeHWND)==kResultOk,"attach editor");auto editor=GetWindow(parent,GW_CHILD);check(editor!=nullptr,"single editor child");SetFocus(editor);SendMessageW(editor,WM_KEYDOWN,VK_TAB,0);check(native->keyboardFocusVisible(),"Tab shows keyboard focus ring");RedrawWindow(editor,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);SendMessageW(editor,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(25,25));SendMessageW(editor,WM_LBUTTONUP,0,MAKELPARAM(25,25));check(!native->keyboardFocusVisible(),"mouse hides keyboard focus ring");RedrawWindow(editor,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);for(const int dpi:{96,144,192}){SendMessageW(editor,WM_DPICHANGED,MAKELONG(dpi,dpi),0);const double scale=static_cast<double>(dpi)/96;ViewRect tooSmall(0,0,800,500);check(view->checkSizeConstraint(&tooSmall)==kResultOk&&tooSmall.getWidth()>=static_cast<int>(1100*scale)&&tooSmall.getHeight()>=static_cast<int>(650*scale),"DPI-aware minimum editor size");for(const auto dimensions:{std::pair<int,int>{1100,650},{1440,900},{2200,1400}}){ViewRect size(0,0,static_cast<int>(dimensions.first*scale),static_cast<int>(dimensions.second*scale));check(view->onSize(&size)==kResultOk,"resize scaled editor");RedrawWindow(editor,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);check(GetWindow(editor,GW_CHILD)==nullptr,"no permanent Win32 child controls");wchar_t className[128]{};GetClassNameW(editor,className,128);check(std::wstring(className).find(L"Direct2D")!=std::wstring::npos,"Direct2D editor window");}if(i==0&&dpi==96){message.getAttributes()->setBinary("json",preview.data(),static_cast<uint32>(preview.size()));check(controller.notify(&message)==kResultOk,"played preview status accepted");}}check(view->removed()==kResultOk,"remove editor");}
            DestroyWindow(parent);controller.terminate();
        }, passed);
#endif
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n'; return 1;
    }
    std::cout << passed << " adapter tests passed\n";
}
