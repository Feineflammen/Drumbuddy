#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/kit_layout.h"
#include <d2d1.h>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace drumbuddy::vst3 {

struct KitLayoutPlacement { std::string id; D2D1_RECT_F target{}; };

class KitLayoutWin final {
public:
    KitLayoutWin()=default;~KitLayoutWin();KitLayoutWin(const KitLayoutWin&)=delete;KitLayoutWin& operator=(const KitLayoutWin&)=delete;
    bool load(const std::filesystem::path& kitManifest,std::string& error);void clear() noexcept;bool available()const noexcept{return !items_.empty();}
    bool bind(ID2D1RenderTarget* target) noexcept;void releaseTarget() noexcept;void arrange(const D2D1_RECT_F& area) noexcept;
    void draw(ID2D1RenderTarget* target,const std::unordered_map<std::string,float>& glows,ID2D1Brush* fallbackGlow)const noexcept;
    std::pair<std::string,double> hit(float x,float y)const noexcept;std::vector<KitLayoutPlacement> placements()const;
private:
    struct Pixels{UINT width=0,height=0,stride=0;std::vector<std::uint8_t> bytes,alpha;ID2D1Bitmap* bitmap=nullptr;};
    struct Item{std::string id;double x=0,y=0,w=0,h=0;int z=0;Pixels normal,active;D2D1_RECT_F target{};};
    static bool decode(const std::filesystem::path&,Pixels&,std::string&);
    std::vector<Item> items_;Pixels background_;bool hasBackground_=false;double canvasW_=1,canvasH_=1;D2D1_RECT_F canvasTarget_{};
};
}
#endif
