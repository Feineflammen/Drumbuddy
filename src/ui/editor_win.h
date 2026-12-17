#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "public.sdk/source/common/pluginview.h"
#include "ui/kit_layout_win.h"
#include "vst3/controller.h"
#include <d2d1.h>
#include <dwrite.h>
#include <windows.h>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace drumbuddy::vst3 {

class EditorWin final : public Steinberg::CPluginView {
public:
    explicit EditorWin(Controller*);
    ~EditorWin() override;
    Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString) override;
    Steinberg::tresult PLUGIN_API attached(void*,Steinberg::FIDString) override;
    Steinberg::tresult PLUGIN_API removed() override;
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect*) override;
    Steinberg::tresult PLUGIN_API canResize() override{return Steinberg::kResultTrue;}
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect*) override;
    bool keyboardFocusVisible()const noexcept{return focusVisible_;}
private:
    enum class Tab{Kit,Library,Settings};
    enum class Action{None,TabKit,TabLibrary,TabSettings,KitMenu,Panic,BaseSave,BaseReset,BaseRestore,ChannelReset,Undo,LoadKit,Recent,AddRoot,Scan,Param,Value,Toggle,Channel,Audition,OutputMenu,GlobalCurve,RoundRobin,InstrumentCurve,AuxMidi,AuxStop,AuxVoices,PagePrevious,PageNext,LibraryKit,PopupItem};
    enum class Popup{None,Kits,Output,GlobalCurve,RoundRobin,InstrumentCurve};
    struct Hot{D2D1_RECT_F rect{};Action action=Action::None;std::size_t index=0,slot=0;bool horizontal=false;};
    struct Image{UINT width=0,height=0,stride=0;std::vector<std::uint8_t> pixels;ID2D1Bitmap* bitmap=nullptr;};

    static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);
    LRESULT handle(UINT,WPARAM,LPARAM);
    void refresh();void render();void renderChrome(const D2D1_SIZE_F&);void renderKitMixer(const D2D1_SIZE_F&);void renderLibrary(const D2D1_SIZE_F&);void renderSettings(const D2D1_SIZE_F&);void renderPopup(const D2D1_SIZE_F&);
    void createDeviceResources();void discardDeviceResources()noexcept;bool createTextResources();bool loadEmbeddedImage(int,Image&);void destroyEdit(bool commit);
    void chooseKit();void chooseLibrary();void rebuildLibrary();void showNumberEditor(const Hot&);void activate(const Hot&,bool keyboard=false);void openPopup(Popup,const D2D1_RECT_F&,std::size_t=0);void closePopup();
    void addHot(const D2D1_RECT_F&,Action,std::size_t=0,std::size_t=0,bool=false);const Hot* hotAt(float,float)const;void beginDrag(const Hot&,float,float);void updateDrag(float,float);void endDrag();
    void text(const std::wstring&,const D2D1_RECT_F&,IDWriteTextFormat*,ID2D1Brush*,DWRITE_TEXT_ALIGNMENT=DWRITE_TEXT_ALIGNMENT_LEADING,DWRITE_PARAGRAPH_ALIGNMENT=DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    void fittedText(const std::wstring&,const D2D1_RECT_F&,IDWriteTextFormat*,ID2D1Brush*,float=10,DWRITE_TEXT_ALIGNMENT=DWRITE_TEXT_ALIGNMENT_CENTER);float measureText(const std::wstring&,IDWriteTextFormat*);
    void card(const D2D1_RECT_F&,float=8);void button(const std::wstring&,const D2D1_RECT_F&,Action,std::size_t=0,std::size_t=0,bool=false,bool=false);void knob(const std::wstring&,std::size_t,const D2D1_RECT_F&,bool=false);void meter(const D2D1_RECT_F&,double);void focusOutline();
    std::wstring paramText(std::size_t)const;double value(std::size_t)const;std::size_t instrumentCount()const;std::wstring instrumentName(std::size_t)const;int instrumentNote(std::size_t)const;

    Controller* controller_;
    HWND window_=nullptr,edit_=nullptr;
    ID2D1Factory* factory_=nullptr;ID2D1HwndRenderTarget* target_=nullptr;IDWriteFactory* writeFactory_=nullptr;
    IDWriteTextFormat* small_=nullptr,*regular_=nullptr,*semibold_=nullptr,*bold_=nullptr,*title_=nullptr,*icon_=nullptr;
    ID2D1SolidColorBrush *text_=nullptr,*muted_=nullptr,*orange_=nullptr,*cyan_=nullptr,*green_=nullptr,*red_=nullptr,*yellow_=nullptr,*border_=nullptr,*surface_=nullptr,*cardBrush_=nullptr,*buttonBrush_=nullptr,*black_=nullptr,*focusBrush_=nullptr;
    HBRUSH editBrush_=nullptr;Image logo_,bokeh_;KitLayoutWin visual_;
    std::vector<Hot> hot_;std::vector<std::pair<std::string,std::string>> libraryKits_;std::vector<std::filesystem::path> libraryRoots_;
    std::unordered_map<std::string,float> glows_;std::array<unsigned,kMaxInstruments> activityCounters_{};std::vector<double> lastValues_,lastMeters_;
    std::string visualPath_,lastStatus_;D2D1_RECT_F kitArea_{};Tab tab_=Tab::Kit;Popup popup_=Popup::None;D2D1_RECT_F popupAnchor_{};
    std::size_t selected_=0,popupSlot_=0,page_=0,focus_=0;int width_=1440,height_=900;float dpi_=96;
    bool resourcesLoaded_=false,dirty_=true,dragging_=false,comInitialized_=false,focusVisible_=false;std::size_t dragParam_=0;double dragStartValue_=0;float dragStartX_=0,dragStartY_=0;bool dragHorizontal_=false;
    Action editAction_=Action::None;std::size_t editIndex_=0,editSlot_=0;RECT editRect_{};
};
}
#endif
