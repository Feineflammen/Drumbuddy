#pragma once
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "core/player_state.h"
#include "core/storage.h"
#include "vst3/parameters.h"
#include <vector>

namespace drumbuddy::vst3 {

class Controller final : public Steinberg::Vst::EditController, public Steinberg::Vst::IMidiMapping {
public:
    static Steinberg::FUnknown* createInstance(void*);
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* stream) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(Steinberg::int32 bus, Steinberg::int16 channel,
        Steinberg::Vst::CtrlNumber number, Steinberg::Vst::ParamID& id) override;
    void poll();
    bool loadKitPath(const std::string& path);
    bool audition(int note, int velocity);
    bool command(const char* messageId);
    bool setInstrumentAux(std::size_t slot,int midi,int stop,int voices,bool custom);
    bool resetChannel(std::size_t slot);
    bool addLibraryRoot(const std::filesystem::path& path);
    std::vector<std::pair<std::string,std::string>> libraryKits() const;
    std::vector<std::filesystem::path> libraryRoots() const;
    void edit(std::size_t index, double normalizedValue);
    bool beginGesture(std::size_t index);
    void gesture(std::size_t index, double normalizedValue);
    void endGesture(std::size_t index);
    bool undo();
    const Json& status() const { return status_; }
    std::string lastPath() const { return lastPath_; }
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IMidiMapping)
    END_DEFINE_INTERFACES(Steinberg::Vst::EditController)
    DELEGATE_REFCOUNT(Steinberg::Vst::EditController)
private:
    Json status_ = parseJson("{\"status\":\"KIT LADEN zum Starten\",\"instruments\":[],\"activity\":0}");
    std::string lastPath_;
    std::array<bool, kParamCount> editing_{};
    std::array<double, kParamCount> gestureBefore_{};
    struct Undo { std::size_t index=0;double value=0;std::string state; };
    std::vector<Undo> undo_;
    bool undoing_=false;
    std::string snapshotJson();
    void pushStateUndo();
};

} // namespace drumbuddy::vst3
