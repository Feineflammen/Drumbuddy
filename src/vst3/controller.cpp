#include "vst3/controller.h"
#include "vst3/ids.h"
#include "vst3/state_stream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vst3/parameters.h"
#include "core/storage.h"
#include <cstring>
#ifdef _WIN32
#include "ui/editor_win.h"
#endif

namespace drumbuddy::vst3 {
using namespace Steinberg;
using namespace Steinberg::Vst;

FUnknown* Controller::createInstance(void*) { return static_cast<IEditController*>(new Controller); }

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const auto result = EditController::initialize(context);
    if (result != kResultOk) return result;
    parameters.addParameter(new RangeParameter(STR16("Master Gain"), kMasterGainId, STR16("dB"),
        kMinMasterDb, kMaxMasterDb, kDefaultMasterDb, 0, ParameterInfo::kCanAutomate));
    auto* curve = new StringListParameter(STR16("Velocity Curve"), kVelocityCurveId);
    curve->appendString(STR16("LINEAR")); curve->appendString(STR16("SOFT")); curve->appendString(STR16("HARD")); parameters.addParameter(curve);
    parameters.addParameter(new RangeParameter(STR16("Global Tune"),kGlobalTuneId,STR16("st"),-12,12,0));
    parameters.addParameter(STR16("Panic"),nullptr,1,0,ParameterInfo::kCanAutomate,kPanicId);
    auto* rr=new StringListParameter(STR16("Round Robin"),kRoundRobinId);rr->appendString(STR16("SEQUENTIELL"));rr->appendString(STR16("ZUFALL OHNE REPEAT"));parameters.addParameter(rr);
    const char16* names[]{STR16("Gain"),STR16("Pan"),STR16("Tune"),STR16("Decay"),STR16("Mute"),STR16("Solo"),STR16("Output"),STR16("Velocity Curve"),STR16("Velocity Strength"),STR16("Velocity Boundary 1"),STR16("Velocity Boundary 2"),STR16("Velocity Boundary 3"),STR16("Variation"),STR16("MIDI Note"),STR16("Stop Note"),STR16("Voice Limit")};
    const char16* units[]{STR16("dB"),STR16(""),STR16("st"),STR16("s"),STR16(""),STR16(""),STR16("bus"),STR16(""),STR16("%"),STR16(""),STR16(""),STR16(""),STR16("%"),STR16("note"),STR16("note"),STR16("voices")};
    const double lows[]{-96,-1,-12,0,0,0,0,-1,0,2,2,2,0,-1,-1,1}, highs[]{24,1,12,20,1,1,6,1,1,127,127,127,1,127,127,32};
    for(std::size_t i=0;i<kMaxInstruments;++i)for(std::size_t p=0;p<kInstrumentParams;++p) {
        String128 title{}; std::string slot=std::to_string(i+1); std::size_t c=0;
        for(char ch:slot)title[c++]=static_cast<char16>(ch); title[c++]=' ';
        for(std::size_t j=0;names[p][j] && c<126;++j)title[c++]=names[p][j];
        const auto steps=(p==Mute||p==Solo)?1:(p==Output?static_cast<int32>(kOutputBuses-1):(p>=Boundary1&&p<=Boundary3?125:(p==MidiNote||p==StopNote?128:(p==VoiceLimit?31:0))));
        parameters.addParameter(new RangeParameter(title,paramId(kGlobalParams+i*kInstrumentParams+p),units[p],lows[p],highs[p],plain(kGlobalParams+i*kInstrumentParams+p,defaultParam(kGlobalParams+i*kInstrumentParams+p)),steps,ParameterInfo::kCanAutomate));
    }
    return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState(IBStream* stream) {
    PlayerState state;
    if (!readPlayerState(stream, state)) return kResultFalse;
    lastPath_=state.kitPath;
    setParamNormalized(kMasterGainId,dbToNormalized(state.master));
    setParamNormalized(kVelocityCurveId,normalized(1,state.curve)); setParamNormalized(kGlobalTuneId,normalized(2,state.tune));
    setParamNormalized(kRoundRobinId,normalized(4,state.roundRobinMode));
    return kResultOk;
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
#ifdef _WIN32
    if(name && std::strcmp(name,ViewType::kEditor)==0)return new EditorWin(this);
#else
    (void)name;
#endif
    return nullptr;
}
tresult PLUGIN_API Controller::getMidiControllerAssignment(int32 bus,int16 channel,CtrlNumber number,ParamID& id) {
    if(bus==0 && channel>=0 && channel<16 && (number==kCtrlAllSoundsOff || number==kCtrlAllNotesOff)) { id=kPanicId; return kResultTrue; }
    return kResultFalse;
}
void Controller::poll() { sendMessageID("DB.Poll"); }
bool Controller::loadKitPath(const std::string& path) {
    pushStateUndo();
    auto message=owned(allocateMessage()); if(!message)return false;
    message->setMessageID("DB.Load"); message->getAttributes()->setBinary("path",path.data(),static_cast<uint32>(path.size()));
    if(sendMessage(message)!=kResultOk)return false;
    lastPath_=path; if(componentHandler)componentHandler->restartComponent(kParamValuesChanged);
    return true;
}
void Controller::edit(std::size_t index,double value) {
    if(!beginGesture(index))return;
    gesture(index,value);
    endGesture(index);
}
bool Controller::beginGesture(std::size_t index) {
    if(index>=kParamCount || editing_[index])return false;
    editing_[index]=true;gestureBefore_[index]=getParamNormalized(paramId(index));beginEdit(paramId(index));return true;
}
void Controller::gesture(std::size_t index,double value) {
    if(index>=kParamCount||!editing_[index]||!std::isfinite(value))return;
    value=std::clamp(value,0.0,1.0);setParamNormalized(paramId(index),value);performEdit(paramId(index),value);
}
void Controller::endGesture(std::size_t index) {
    if(index>=kParamCount||!editing_[index])return;
    const auto after=getParamNormalized(paramId(index));endEdit(paramId(index));editing_[index]=false;
    if(!undoing_&&std::abs(gestureBefore_[index]-after)>1e-12){undo_.push_back({index,gestureBefore_[index],{}});if(undo_.size()>128)undo_.erase(undo_.begin());}
}
std::string Controller::snapshotJson(){try{auto values=status_.find("values"),instruments=status_.find("instruments");if(!values||values->items().size()!=kParamCount||!instruments)return {};PlayerState s;if(auto p=status_.find("kit_id"))s.kitId=p->text();if(auto p=status_.find("path"))s.kitPath=p->text();s.master=plain(0,values->array[0].numeric());s.curve=static_cast<int>(plain(1,values->array[1].numeric()));s.tune=plain(2,values->array[2].numeric());s.roundRobinMode=static_cast<int>(plain(4,values->array[4].numeric()));for(std::size_t i=0;i<instruments->items().size();++i){const auto b=kGlobalParams+i*kInstrumentParams;InstrumentSettings p;p.gain=plain(b,values->array[b].numeric());p.pan=plain(b+1,values->array[b+1].numeric());p.tune=plain(b+2,values->array[b+2].numeric());p.decay=plain(b+3,values->array[b+3].numeric());p.mute=values->array[b+4].numeric()>=.5;p.solo=values->array[b+5].numeric()>=.5;p.output=static_cast<int>(plain(b+6,values->array[b+6].numeric()));p.velocityCurve=plain(b+7,values->array[b+7].numeric());p.velocityStrength=plain(b+8,values->array[b+8].numeric());for(int x=0;x<3;++x)p.velocityBoundaries[static_cast<std::size_t>(x)]=static_cast<int>(plain(b+9+x,values->array[b+9+x].numeric()));p.variation=plain(b+12,values->array[b+12].numeric());auto get=[&](const char* key,int fallback){auto a=status_.find(key);return a&&i<a->items().size()?a->array[i].integer(-1,127):fallback;};p.midiNote=get("midi",-1);p.stopNote=get("stop",-1);p.voiceLimit=get("voices",8);if(auto a=status_.find("custom");a&&i<a->items().size())p.customVelocity=a->array[i].boolean;s.instruments.emplace(instruments->array[i].at("id").text(),p);}return serializePlayerState(s);}catch(...){return {};}}
void Controller::pushStateUndo(){if(undoing_)return;auto state=snapshotJson();if(state.empty())return;undo_.push_back({0,0,std::move(state)});if(undo_.size()>128)undo_.erase(undo_.begin());}
bool Controller::undo(){if(undo_.empty())return false;auto item=std::move(undo_.back());undo_.pop_back();undoing_=true;bool ok=true;if(item.state.empty())edit(item.index,item.value);else{auto m=owned(allocateMessage());if(!m)ok=false;else{m->setMessageID("DB.ApplyState");m->getAttributes()->setBinary("json",item.state.data(),static_cast<uint32>(item.state.size()));ok=sendMessage(m)==kResultOk;}}undoing_=false;return ok;}
bool Controller::audition(int note,int velocity){auto m=owned(allocateMessage());if(!m)return false;m->setMessageID("DB.Audition");m->getAttributes()->setInt("note",note);m->getAttributes()->setInt("velocity",velocity);return sendMessage(m)==kResultOk;}
bool Controller::command(const char* id){if(std::strcmp(id,"DB.BaseReset")==0||std::strcmp(id,"DB.BaseRestore")==0)pushStateUndo();auto m=owned(allocateMessage());if(!m)return false;m->setMessageID(id);return sendMessage(m)==kResultOk;}
bool Controller::setInstrumentAux(std::size_t slot,int midi,int stop,int voices,bool custom){pushStateUndo();auto m=owned(allocateMessage());if(!m)return false;m->setMessageID("DB.Instrument");auto* a=m->getAttributes();a->setInt("slot",static_cast<int64>(slot));a->setInt("midi",midi);a->setInt("stop",stop);a->setInt("voices",voices);a->setInt("custom",custom?1:0);return sendMessage(m)==kResultOk;}
bool Controller::resetChannel(std::size_t slot){pushStateUndo();auto m=owned(allocateMessage());if(!m)return false;m->setMessageID("DB.ChannelReset");m->getAttributes()->setInt("slot",static_cast<int64>(slot));return sendMessage(m)==kResultOk;}
bool Controller::addLibraryRoot(const std::filesystem::path& path){try{auto s=loadLibrarySettings();s.roots.push_back(path);saveLibrarySettings(s);return true;}catch(...){return false;}}
std::vector<std::pair<std::string,std::string>> Controller::libraryKits() const {std::vector<std::pair<std::string,std::string>> result;try{auto settings=loadLibrarySettings();for(const auto& root:settings.roots){std::error_code ec;std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;std::size_t n=0;for(;it!=end&&n++<100000;it.increment(ec)){if(ec){ec.clear();continue;}if(it.depth()>8){it.disable_recursion_pending();continue;}if(it->path().filename()!=L"kit.json")continue;try{auto bytes=readFile(it->path(),16*1024*1024);auto j=parseJson(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()));if(j.at("format").text()=="drumbuddy-kit"&&j.at("format_version").integer(1,1)==1)result.emplace_back(j.at("kit_name").text(),it->path().u8string());}catch(...){}}}}catch(...){}return result;}
std::vector<std::filesystem::path> Controller::libraryRoots() const {try{return loadLibrarySettings().roots;}catch(...){return {};}}
tresult PLUGIN_API Controller::notify(IMessage* message) {
    if(message && message->getMessageID() && std::strcmp(message->getMessageID(),"DB.Status")==0) {
        try {
            const void* bytes=nullptr; uint32 size=0;
            if(message->getAttributes()->getBinary("json",bytes,size)!=kResultOk || !bytes || size>1024*1024)return kInvalidArgument;
            auto status=parseJson(std::string_view(static_cast<const char*>(bytes),size));
            if(auto p=status.find("path"); p && !p->text().empty())lastPath_=p->text();
            if(auto p=status.find("values"); p && p->items().size()==kParamCount)for(std::size_t i=0;i<kParamCount;++i)if(!editing_[i])setParamNormalized(paramId(i),p->array[i].numeric());
            status_=std::move(status); return kResultOk;
        } catch(...) { return kResultFalse; }
    }
    return EditController::notify(message);
}

} // namespace drumbuddy::vst3
