#include "vst3/processor.h"
#include "vst3/state_stream.h"
#include "core/storage.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <type_traits>

namespace drumbuddy::vst3 {
using namespace Steinberg;
using namespace Steinberg::Vst;
static_assert(std::atomic<double>::is_always_lock_free && std::atomic<Playback*>::is_always_lock_free);
Processor::Processor() {
    setControllerClass(kControllerId);
    for(std::size_t i=0;i<values_.size();++i)values_[i].store(defaultParam(i));
    for(std::size_t i=0;i<kMaxInstruments;++i){midiNotes_[i].store(-1);stopNotes_[i].store(-1);voiceLimits_[i].store(8);customVelocity_[i].store(false);meters_[i].store(0);instrumentActivity_[i].store(0);}
}
Processor::~Processor() { stopWorker(); delete current_; delete ready_.exchange(nullptr); delete retired_.exchange(nullptr); }
FUnknown* Processor::createInstance(void*) { return static_cast<IAudioProcessor*>(new Processor); }
tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const auto r=AudioEffect::initialize(context); if(r!=kResultOk)return r;
    addEventInput(STR16("MIDI In"),16);
    const char16* buses[]{STR16("Main"),STR16("Kick"),STR16("Snare"),STR16("Toms"),STR16("HiHat"),STR16("Cymbals"),STR16("Percussion")};
    for(std::size_t i=0;i<kOutputBuses;++i)addAudioOutput(buses[i],SpeakerArr::kStereo,i==0?BusInfo::kDefaultActive:0);
    try { stopping_.store(false); worker_=std::thread(&Processor::workerLoop,this); } catch(...) { return kInternalError; }
    return kResultOk;
}
void Processor::stopWorker() { stopping_.store(true); wake_.notify_one(); if(worker_.joinable())worker_.join(); }
tresult PLUGIN_API Processor::terminate() { stopWorker(); return AudioEffect::terminate(); }
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement*,int32 ni,SpeakerArrangement* out,int32 no) {
    if(ni!=0||no<1||no>static_cast<int32>(kOutputBuses)||!out)return kResultFalse;for(int32 i=0;i<no;++i)if(out[i]!=SpeakerArr::kStereo)return kResultFalse;return kResultTrue;
}
tresult PLUGIN_API Processor::canProcessSampleSize(int32 size) { return size==kSample32 || size==kSample64?kResultTrue:kResultFalse; }
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) {
    if(canProcessSampleSize(setup.symbolicSampleSize)!=kResultTrue || setup.maxSamplesPerBlock<1 || !engine_.prepare(setup.sampleRate))return kInvalidArgument;
    sampleRate_.store(setup.sampleRate);
    return AudioEffect::setupProcessing(setup);
}
tresult PLUGIN_API Processor::setActive(TBool state) { engine_.panic(); return AudioEffect::setActive(state); }
tresult PLUGIN_API Processor::setProcessing(TBool) { engine_.panic(); return kResultOk; }
uint32 PLUGIN_API Processor::getTailSamples() { return static_cast<uint32>(std::min(4294967294.0,std::ceil(tailSeconds_.load()*4*processSetup.sampleRate))); }
void Processor::requestKit(const PlayerState& state,bool restoring) {
    std::lock_guard<std::mutex> lock(mutex_);
    requested_=state; restoreRequest_=restoring; hasRequest_=true; requestedSerial_.fetch_add(1);
    if(restoring) { saved_=state;savedSerial_=requestedSerial_.load(); }
    status_="Kit wird geladen ..."; wake_.notify_one();
}
void Processor::workerLoop() {
    while(!stopping_.load()) {
        delete retired_.exchange(nullptr);
        PlayerState request; bool restoring=false; std::uint64_t serial=0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock,std::chrono::milliseconds(25),[&]{return stopping_.load() || hasRequest_;});
            if(stopping_.load())break;
            if(!hasRequest_)continue;
            request=requested_; restoring=restoreRequest_; serial=requestedSerial_.load(); hasRequest_=false;
        }
        try {
            auto bank=std::make_unique<Bank>(); bank->serial=serial; bank->state=request;
            std::string info="[", status, kitName;std::size_t kitWavs=0; double tail=0;
            if((request.kitPath.empty()||!std::filesystem::is_regular_file(std::filesystem::u8path(request.kitPath)))&&!request.kitId.empty())if(auto found=findKitById(request.kitId,loadLibrarySettings()))request.kitPath=found->u8string();
            if(!request.kitPath.empty()) {
                auto kit=loadKit(std::filesystem::u8path(request.kitPath),&stopping_);
                if(!request.kitId.empty() && request.kitId!=kit->id)throw std::runtime_error("Kit-ID stimmt nicht mit dem gespeicherten Projekt ueberein");
                PlayerState factory;factory.kitId=kit->id;factory.kitPath=kit->path;factory.roundRobinMode=1;
                for(const auto& inst:kit->instruments){InstrumentSettings defaults;defaults.variation=0.1;factory.instruments.emplace(inst.id,defaults);}
                bank->base=loadBaseMix(kit->id).value_or(factory);bank->base.kitId=kit->id;bank->base.kitPath=kit->path;
                bank->state=restoring?request:bank->base;bank->state.kitId=kit->id;bank->state.kitPath=kit->path;tail=kit->longestSeconds;
                for(std::size_t i=0;i<kit->instruments.size();++i) {
                    if(i)info+=','; const auto& inst=kit->instruments[i];
                    info+="{\"id\":"+quoteJson(inst.id)+",\"name\":"+quoteJson(inst.name)+",\"notes\":";
                    std::string notes;
                    for(auto a:inst.articulations) { if(!notes.empty())notes+=", "; notes+=std::to_string(kit->articulations[a].note); }
                    info+=quoteJson(notes)+"}";
                }
                kitName=kit->name;kitWavs=kit->audio.size();
                status=kit->name+" | "+std::to_string(kit->instruments.size())+" Instrumente | "+std::to_string(kit->audio.size())+" WAVs";
                bank->playback=std::make_unique<Playback>(std::move(kit));
            } else status="Kein Kit geladen";
            info+=']';
            std::lock_guard<std::mutex> lock(mutex_);
            if(serial!=requestedSerial_.load() || stopping_.load())continue;
            saved_=bank->state;base_=bank->base;savedSerial_=serial; kitInfo_=std::move(info); status_=std::move(status);kitName_=std::move(kitName);kitWavs_=kitWavs; tailSeconds_.store(tail);
            delete ready_.exchange(bank.release());
        } catch(const std::exception& e) {
            std::lock_guard<std::mutex> lock(mutex_);
            if(serial!=requestedSerial_.load())continue;
            status_=std::string(restoring?"KIT FEHLT / FEHLER: ":"LADEN FEHLGESCHLAGEN: ")+e.what();
            if(restoring) { auto bank=std::make_unique<Bank>(); bank->state=request; bank->serial=serial; delete ready_.exchange(bank.release()); kitInfo_="[]";kitName_.clear();kitWavs_=0; tailSeconds_.store(0); }
        } catch(...) { std::lock_guard<std::mutex> lock(mutex_); status_="Kit konnte nicht geladen werden (Speicher/Systemfehler)"; }
    }
    delete retired_.exchange(nullptr);
}
void Processor::restoreParameters(const PlayerState& state,const Kit* kit) noexcept {
    values_[0].store(dbToNormalized(state.master)); values_[1].store(normalized(1,state.curve)); values_[2].store(normalized(2,state.tune)); values_[3].store(0);values_[4].store(normalized(4,state.roundRobinMode));
    for(std::size_t i=0;i<kMaxInstruments;++i) {
        InstrumentSettings s;
        if(kit && i<kit->instruments.size()) { auto p=state.instruments.find(kit->instruments[i].id); if(p!=state.instruments.end())s=p->second; }
        const auto base=kGlobalParams+i*kInstrumentParams; const double v[]{s.gain,s.pan,s.tune,s.decay,double(s.mute),double(s.solo),double(s.output),s.velocityCurve,s.velocityStrength,double(s.velocityBoundaries[0]),double(s.velocityBoundaries[1]),double(s.velocityBoundaries[2]),s.variation,double(s.midiNote),double(s.stopNote),double(s.voiceLimit)};
        for(std::size_t p=0;p<kInstrumentParams;++p)values_[base+p].store(normalized(base+p,v[p]));
        midiNotes_[i].store(s.midiNote);stopNotes_[i].store(s.stopNote);voiceLimits_[i].store(s.voiceLimit);customVelocity_[i].store(s.customVelocity);
        engine_.setInstrument(i,s);
    }
    engine_.setMasterDb(state.master); engine_.setVelocityCurve(state.curve); engine_.setGlobalTune(state.tune);engine_.setRoundRobinMode(state.roundRobinMode);
}
void Processor::adoptReady() noexcept {
    if(retired_.load(std::memory_order_acquire))return;
    auto* bank=ready_.exchange(nullptr,std::memory_order_acq_rel); if(!bank)return;
    if(bank->serial!=requestedSerial_.load()) { retired_.store(bank,std::memory_order_release); return; }
    auto* old=current_; current_=bank;
    engine_.activate(bank->playback.get()); restoreParameters(bank->state,bank->playback?bank->playback->kit.get():nullptr);
    activity_.store(0);lastNote_.store(0);lastVelocity_.store(0);lastFromHost_.store(false);lastArt_.store(-1);lastLayer_.store(-1);lastRR_.store(-1);activeVoices_.store(0);masterPeak_.store(0);for(std::size_t i=0;i<kMaxInstruments;++i){instrumentActivity_[i].store(0);meters_[i].store(0);}
    activeSerial_.store(bank->serial,std::memory_order_release); retired_.store(old,std::memory_order_release);
}
PlayerState Processor::snapshotState() {
    std::lock_guard<std::mutex> lock(mutex_); auto s=saved_;
    if(activeSerial_.load()==savedSerial_) {
        s.master=plain(0,values_[0].load()); s.curve=static_cast<int>(plain(1,values_[1].load())); s.tune=plain(2,values_[2].load());s.roundRobinMode=static_cast<int>(plain(4,values_[4].load()));
        auto info=parseJson(kitInfo_); if(!info.array.empty())s.instruments.clear();
        for(std::size_t i=0;i<info.array.size();++i) {
            auto b=kGlobalParams+i*kInstrumentParams; InstrumentSettings p;
            p.gain=plain(b,values_[b].load()); p.pan=plain(b+1,values_[b+1].load()); p.tune=plain(b+2,values_[b+2].load()); p.decay=plain(b+3,values_[b+3].load()); p.mute=values_[b+4].load()>=0.5; p.solo=values_[b+5].load()>=0.5;
            p.output=static_cast<int>(plain(b+6,values_[b+6].load()));p.velocityCurve=plain(b+7,values_[b+7].load());p.velocityStrength=plain(b+8,values_[b+8].load());for(int x=0;x<3;++x)p.velocityBoundaries[static_cast<std::size_t>(x)]=static_cast<int>(plain(b+9+x,values_[b+9+x].load()));p.variation=plain(b+12,values_[b+12].load());
            p.midiNote=midiNotes_[i].load();p.stopNote=stopNotes_[i].load();p.voiceLimit=voiceLimits_[i].load();p.customVelocity=customVelocity_[i].load();
            s.instruments.emplace(info.array[i].at("id").text(),p);
        }
    }
    return s;
}
tresult PLUGIN_API Processor::getState(IBStream* stream) {
    try { auto s=snapshotState();
        if(s.kitPath.empty() && s.curve==0 && s.tune==0 && requestedSerial_.load()==0)return writeState(stream,s.master)?kResultOk:kResultFalse;
        return writePlayerState(stream,s)?kResultOk:kResultFalse;
    } catch(...) { return kResultFalse; }
}
tresult PLUGIN_API Processor::setState(IBStream* stream) {
    PlayerState s; if(!readPlayerState(stream,s))return kResultFalse;
    if(s.kitPath.empty() && s.kitId.empty()) { restoreParameters(s,nullptr); return kResultOk; }
    requestKit(s,true); return kResultOk;
}
std::string Processor::statusJson() {
    std::lock_guard<std::mutex> lock(mutex_);
    bool changed=std::abs(plain(0,values_[0].load())-base_.master)>1e-9||static_cast<int>(plain(1,values_[1].load()))!=base_.curve||std::abs(plain(2,values_[2].load())-base_.tune)>1e-9||static_cast<int>(plain(4,values_[4].load()))!=base_.roundRobinMode;
    std::string changedChannels="[";try{const auto info=parseJson(kitInfo_);for(std::size_t i=0;i<info.array.size();++i){if(i)changedChannels+=',';InstrumentSettings b;auto found=base_.instruments.find(info.array[i].at("id").text());if(found!=base_.instruments.end())b=found->second;const auto x=kGlobalParams+i*kInstrumentParams;bool c=std::abs(plain(x,values_[x].load())-b.gain)>1e-9||std::abs(plain(x+1,values_[x+1].load())-b.pan)>1e-9||std::abs(plain(x+2,values_[x+2].load())-b.tune)>1e-9||std::abs(plain(x+3,values_[x+3].load())-b.decay)>1e-9||(values_[x+4].load()>=.5)!=b.mute||(values_[x+5].load()>=.5)!=b.solo||static_cast<int>(plain(x+6,values_[x+6].load()))!=b.output||std::abs(plain(x+7,values_[x+7].load())-b.velocityCurve)>1e-9||std::abs(plain(x+8,values_[x+8].load())-b.velocityStrength)>1e-9||std::abs(plain(x+12,values_[x+12].load())-b.variation)>1e-9||midiNotes_[i].load()!=b.midiNote||stopNotes_[i].load()!=b.stopNote||voiceLimits_[i].load()!=b.voiceLimit||customVelocity_[i].load()!=b.customVelocity;if(c)changed=true;changedChannels+=(c?"true":"false");}}catch(...){}changedChannels+=']';
    std::size_t instrumentCount=0;try{instrumentCount=parseJson(kitInfo_).items().size();}catch(...){}
    unsigned voiceCapacity=0;for(std::size_t i=0;i<instrumentCount&&i<kMaxInstruments;++i)voiceCapacity+=static_cast<unsigned>(std::max(1,voiceLimits_[i].load()));
    std::string json="{\"status\":"+quoteJson(status_)+",\"kit_name\":"+quoteJson(kitName_)+",\"kit_wavs\":"+std::to_string(kitWavs_)+",\"kit_id\":"+quoteJson(saved_.kitId)+",\"path\":"+quoteJson(saved_.kitPath)+",\"sample_rate\":"+std::to_string(sampleRate_.load())+",\"active_voices\":"+std::to_string(activeVoices_.load())+",\"voice_capacity\":"+std::to_string(voiceCapacity)+",\"master_peak\":"+std::to_string(masterPeak_.load())+",\"instruments\":"+kitInfo_+
        ",\"activity\":"+std::to_string(activity_.load())+",\"note\":"+std::to_string(lastNote_.load())+",\"velocity\":"+std::to_string(lastVelocity_.load())+",\"from_host\":"+(lastFromHost_.load()?"true":"false")+
        ",\"articulation\":"+std::to_string(lastArt_.load())+",\"layer\":"+std::to_string(lastLayer_.load())+",\"rr\":"+std::to_string(lastRR_.load())+",\"changed\":"+(changed?"true":"false")+",\"changed_channels\":"+changedChannels+",\"values\":[";
    for(std::size_t i=0;i<values_.size();++i) { if(i)json+=','; json+=std::to_string(values_[i].load()); }
    json+="] ,\"midi\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=std::to_string(midiNotes_[i].load());}json+="],\"stop\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=std::to_string(stopNotes_[i].load());}json+="],\"voices\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=std::to_string(voiceLimits_[i].load());}json+="],\"custom\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=(customVelocity_[i].load()?"true":"false");}json+="] ,\"instrument_activity\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=std::to_string(instrumentActivity_[i].load());}json+="] ,\"meters\":[";
    for(std::size_t i=0;i<kMaxInstruments;++i){if(i)json+=',';json+=std::to_string(meters_[i].load());}return json+"]}";
}
tresult PLUGIN_API Processor::notify(IMessage* message) {
    if(!message || !message->getMessageID())return kInvalidArgument;
    try {
        if(std::strcmp(message->getMessageID(),"DB.Load")==0) {
            const void* data=nullptr; uint32 size=0;
            if(message->getAttributes()->getBinary("path",data,size)!=kResultOk || !data || size==0 || size>32768)return kInvalidArgument;
            PlayerState state; state.master=plain(0,values_[0].load()); state.curve=static_cast<int>(plain(1,values_[1].load())); state.tune=plain(2,values_[2].load());
            state.kitPath.assign(static_cast<const char*>(data),size); if(state.kitPath.find('\0')!=std::string::npos)return kInvalidArgument;
            requestKit(state); return kResultOk;
        }
        if(std::strcmp(message->getMessageID(),"DB.ApplyState")==0){const void* data=nullptr;uint32 size=0;if(message->getAttributes()->getBinary("json",data,size)!=kResultOk||!data||size==0||size>1024*1024)return kInvalidArgument;auto state=parsePlayerState({static_cast<const char*>(data),size});requestKit(state,true);return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.Audition")==0) {int64 note=0,velocity=0;if(message->getAttributes()->getInt("note",note)!=kResultOk||message->getAttributes()->getInt("velocity",velocity)!=kResultOk||note<0||note>127||velocity<1||velocity>127)return kInvalidArgument;audition_.store(static_cast<unsigned>((note&127)|((velocity&127)<<8)|1u<<31));return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.BaseSave")==0) {auto state=snapshotState();saveBaseMix(state);{std::lock_guard<std::mutex> lock(mutex_);base_=state;status_="Grundmix gespeichert (Backup vorhanden)";}return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.BaseReset")==0||std::strcmp(message->getMessageID(),"DB.BaseRestore")==0) {auto current=snapshotState();auto base=loadBaseMix(current.kitId,std::strcmp(message->getMessageID(),"DB.BaseRestore")==0);if(!base)return kResultFalse;base->kitPath=current.kitPath;requestKit(*base,true);return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.Instrument")==0) {int64 slot=0,midi=-1,stop=-1,voices=8,custom=0;auto* a=message->getAttributes();if(a->getInt("slot",slot)!=kResultOk||slot<0||slot>=static_cast<int64>(kMaxInstruments))return kInvalidArgument;a->getInt("midi",midi);a->getInt("stop",stop);a->getInt("voices",voices);a->getInt("custom",custom);if(midi<-1||midi>127||stop<-1||stop>127||voices<1||voices>32)return kInvalidArgument;bool collision=false;for(std::size_t i=0;i<kMaxInstruments;++i)if(i!=static_cast<std::size_t>(slot)&&((midi>=0&&(midiNotes_[i].load()==midi||stopNotes_[i].load()==midi))||(stop>=0&&(midiNotes_[i].load()==stop||stopNotes_[i].load()==stop))))collision=true;midiNotes_[slot].store(static_cast<int>(midi));stopNotes_[slot].store(static_cast<int>(stop));voiceLimits_[slot].store(static_cast<int>(voices));const auto b=kGlobalParams+static_cast<std::size_t>(slot)*kInstrumentParams;values_[b+MidiNote].store(normalized(b+MidiNote,static_cast<double>(midi)));values_[b+StopNote].store(normalized(b+StopNote,static_cast<double>(stop)));values_[b+VoiceLimit].store(normalized(b+VoiceLimit,static_cast<double>(voices)));customVelocity_[slot].store(custom!=0);auxDirty_.store(true);if(collision){std::lock_guard<std::mutex> lock(mutex_);status_="WARNUNG: MIDI- oder Stoppnote ist doppelt belegt";}return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.ChannelReset")==0) {int64 slot=0;if(message->getAttributes()->getInt("slot",slot)!=kResultOk||slot<0||slot>=static_cast<int64>(kMaxInstruments))return kInvalidArgument;InstrumentSettings p;{std::lock_guard<std::mutex> lock(mutex_);auto info=parseJson(kitInfo_);if(static_cast<std::size_t>(slot)>=info.array.size())return kInvalidArgument;auto it=base_.instruments.find(info.array[static_cast<std::size_t>(slot)].at("id").text());if(it!=base_.instruments.end())p=it->second;}const auto b=kGlobalParams+static_cast<std::size_t>(slot)*kInstrumentParams;const double v[]{p.gain,p.pan,p.tune,p.decay,double(p.mute),double(p.solo),double(p.output),p.velocityCurve,p.velocityStrength,double(p.velocityBoundaries[0]),double(p.velocityBoundaries[1]),double(p.velocityBoundaries[2]),p.variation,double(p.midiNote),double(p.stopNote),double(p.voiceLimit)};for(std::size_t x=0;x<kInstrumentParams;++x)values_[b+x].store(normalized(b+x,v[x]));midiNotes_[slot].store(p.midiNote);stopNotes_[slot].store(p.stopNote);voiceLimits_[slot].store(p.voiceLimit);customVelocity_[slot].store(p.customVelocity);auxDirty_.store(true);return kResultOk;}
        if(std::strcmp(message->getMessageID(),"DB.Poll")==0) {
            auto json=statusJson(); auto reply=owned(allocateMessage()); if(!reply)return kResultFalse;
            reply->setMessageID("DB.Status"); reply->getAttributes()->setBinary("json",json.data(),static_cast<uint32>(json.size())); return sendMessage(reply);
        }
    } catch(...) { return kResultFalse; }
    return AudioEffect::notify(message);
}
void Processor::applyInstrument(std::size_t i) noexcept {
    const auto b=kGlobalParams+i*kInstrumentParams; InstrumentSettings p;
    p.gain=plain(b,values_[b].load()); p.pan=plain(b+1,values_[b+1].load()); p.tune=plain(b+2,values_[b+2].load()); p.decay=plain(b+3,values_[b+3].load()); p.mute=values_[b+4].load()>=0.5; p.solo=values_[b+5].load()>=0.5;
    p.output=static_cast<int>(plain(b+6,values_[b+6].load()));p.velocityCurve=plain(b+7,values_[b+7].load());p.velocityStrength=plain(b+8,values_[b+8].load());for(int x=0;x<3;++x)p.velocityBoundaries[static_cast<std::size_t>(x)]=static_cast<int>(plain(b+9+x,values_[b+9+x].load()));p.variation=plain(b+12,values_[b+12].load());p.midiNote=midiNotes_[i].load();p.stopNote=stopNotes_[i].load();p.voiceLimit=voiceLimits_[i].load();p.customVelocity=customVelocity_[i].load();
    engine_.setInstrument(i,p);
}
void Processor::applyParameter(std::size_t i,double value) noexcept {
    value=std::clamp(value,0.0,1.0); values_[i].store(value,std::memory_order_relaxed);
    if(i==0)engine_.setMasterDb(plain(i,value));
    else if(i==1)engine_.setVelocityCurve(static_cast<int>(plain(i,value)));
    else if(i==2)engine_.setGlobalTune(plain(i,value));
    else if(i==3)engine_.panic(); // MIDI CC120/123 commonly carries value zero.
    else if(i==4)engine_.setRoundRobinMode(static_cast<int>(plain(i,value)));
    else {const auto slot=(i-kGlobalParams)/kInstrumentParams,local=(i-kGlobalParams)%kInstrumentParams;if(local>=Boundary1&&local<=Boundary3)customVelocity_[slot].store(true);if(local==MidiNote)midiNotes_[slot].store(static_cast<int>(plain(i,value)));if(local==StopNote)stopNotes_[slot].store(static_cast<int>(plain(i,value)));if(local==VoiceLimit)voiceLimits_[slot].store(static_cast<int>(plain(i,value)));applyInstrument(slot);}
}
tresult PLUGIN_API Processor::process(ProcessData& data) {
    if(data.numSamples<0 || data.numSamples>processSetup.maxSamplesPerBlock || data.symbolicSampleSize!=processSetup.symbolicSampleSize)return kInvalidArgument;
    if(data.symbolicSampleSize==kSample32)return render<Sample32>(data);
    if(data.symbolicSampleSize==kSample64)return render<Sample64>(data);
    return kInvalidArgument;
}
template<class Sample> tresult Processor::render(ProcessData& data) {
    std::array<Sample*,kOutputBuses> left{},right{};std::array<bool,kOutputBuses> active{};
    if(data.numOutputs>0 && !data.outputs)return kInvalidArgument;
    for(int32 b=0;b<data.numOutputs&&b<static_cast<int32>(kOutputBuses);++b){auto& bus=data.outputs[b];if(bus.numChannels!=0&&bus.numChannels!=2)return kInvalidArgument;Sample** channels=nullptr;if constexpr(std::is_same_v<Sample,Sample32>)channels=bus.channelBuffers32;else channels=bus.channelBuffers64;if(bus.numChannels==2&&channels){if(data.numSamples>0&&(!channels[0]||!channels[1]))return kInvalidArgument;left[static_cast<std::size_t>(b)]=channels[0];right[static_cast<std::size_t>(b)]=channels[1];active[static_cast<std::size_t>(b)]=true;}bus.silenceFlags=3;}
    adoptReady(); engine_.setMasterDb(plain(0,values_[0].load()));
    if(auxDirty_.exchange(false))for(std::size_t i=0;i<kMaxInstruments;++i)applyInstrument(i);
    auto recordHit=[&](int note,int velocity,bool fromHost){auto s=engine_.lastSelection();lastNote_.store(static_cast<unsigned>(note));lastVelocity_.store(static_cast<unsigned>(velocity));lastFromHost_.store(fromHost);lastArt_.store(s.articulation);lastLayer_.store(s.layer);lastRR_.store(s.sample);activity_.fetch_add(1);if(s.articulation>=0&&current_&&current_->playback&&static_cast<std::size_t>(s.articulation)<current_->playback->kit->articulations.size()){const auto instrument=current_->playback->kit->articulations[static_cast<std::size_t>(s.articulation)].instrument;if(instrument<kMaxInstruments)instrumentActivity_[instrument].fetch_add(1);}};
    if(auto audition=audition_.exchange(0);audition&1u<<31){const int note=static_cast<int>(audition&127),velocity=static_cast<int>((audition>>8)&127);engine_.noteOn(1,note,velocity);recordHit(note,velocity,false);}
    struct Cursor { IParamValueQueue* queue=nullptr; int32 index=0,count=0,offset=-1; double value=0; };
    std::array<Cursor,kParamCount> cursors{};
    auto advance=[](Cursor& c) {
        c.offset=-1;
        while(c.index<c.count) { if(c.queue->getPoint(c.index++,c.offset,c.value)==kResultTrue && c.offset>=0 && std::isfinite(c.value))return; }
        c.offset=-1;
    };
    std::array<std::size_t,kParamCount> used{}; std::size_t usedCount=0;
    if(data.inputParameterChanges)for(int32 q=0;q<data.inputParameterChanges->getParameterCount();++q) {
        auto* queue=data.inputParameterChanges->getParameterData(q); if(!queue)continue; auto i=paramIndex(queue->getParameterId()); if(i<0)continue;
        auto& c=cursors[static_cast<std::size_t>(i)]; if(c.queue)continue;
        c.queue=queue; c.count=queue->getPointCount(); advance(c); used[usedCount++]=static_cast<std::size_t>(i);
    }
    int32 eventIndex=0; const int32 eventCount=data.inputEvents?data.inputEvents->getEventCount():0; Event event{}; bool hasEvent=false;
    auto advanceEvent=[&] { hasEvent=false; while(eventIndex<eventCount)if(data.inputEvents->getEvent(eventIndex++,event)==kResultOk && event.sampleOffset>=0) { hasEvent=true; return; } };
    advanceEvent();
    std::array<double,kMaxInstruments> blockPeaks{};double masterPeak=0;
    for(int32 frame=0;frame<std::max<int32>(1,data.numSamples);++frame) {
        for(std::size_t q=0;q<usedCount;++q) { auto i=used[q]; auto& c=cursors[i]; while(c.offset>=0 && (data.numSamples==0 || c.offset<=frame)) { applyParameter(i,c.value); advance(c); } }
        if(data.numSamples==0)break;
        while(hasEvent && event.sampleOffset<=frame) {
            if(event.busIndex==0 && event.type==Event::kNoteOnEvent && event.noteOn.channel>=0 && event.noteOn.channel<16 && std::isfinite(event.noteOn.velocity) && event.noteOn.velocity>0) {
                const int velocity=std::clamp(static_cast<int>(std::lround(std::clamp(event.noteOn.velocity,0.0f,1.0f)*127)),1,127);
                engine_.noteOn(event.noteOn.channel+1,event.noteOn.pitch,velocity);recordHit(event.noteOn.pitch,velocity,true);
            }
            if(event.busIndex==0 && event.type==Event::kLegacyMIDICCOutEvent && (event.midiCCOut.controlNumber==120 || event.midiCCOut.controlNumber==123))engine_.panic();
            advanceEvent();
        }
        auto output=engine_.nextFrameBuses();
        const auto& frameMeters=engine_.meters();for(std::size_t i=0;i<kMaxInstruments;++i)blockPeaks[i]=std::max(blockPeaks[i],frameMeters[i]);
        for(std::size_t b=1;b<kOutputBuses;++b)if(!active[b]){output[0][0]+=output[b][0];output[0][1]+=output[b][1];}
        for(const auto& bus:output)masterPeak=std::max(masterPeak,std::max(std::abs(bus[0]),std::abs(bus[1])));
        for(std::size_t b=0;b<kOutputBuses;++b)if(active[b]){left[b][frame]=static_cast<Sample>(output[b][0]);right[b][frame]=static_cast<Sample>(output[b][1]);if(left[b][frame]!=0||right[b][frame]!=0)data.outputs[b].silenceFlags=0;}
    }
    for(std::size_t i=0;i<kMaxInstruments;++i)meters_[i].store(std::max(blockPeaks[i],meters_[i].load()*.82));masterPeak_.store(std::max(masterPeak,masterPeak_.load()*.82));activeVoices_.store(static_cast<unsigned>(engine_.activeVoices()));return kResultOk;
}
}
