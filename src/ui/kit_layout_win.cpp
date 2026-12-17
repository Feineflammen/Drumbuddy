#include "ui/kit_layout_win.h"
#ifdef _WIN32
#include <wincodec.h>
#include <algorithm>
#include <cmath>

namespace drumbuddy::vst3 {
namespace { template<class T>void release(T*& value)noexcept{if(value){value->Release();value=nullptr;}} }

KitLayoutWin::~KitLayoutWin(){clear();}

bool KitLayoutWin::decode(const std::filesystem::path& path,Pixels& out,std::string& error){
    IWICImagingFactory* factory=nullptr;IWICBitmapDecoder* decoder=nullptr;IWICBitmapFrameDecode* frame=nullptr;IWICFormatConverter* converter=nullptr;
    auto done=[&]{release(converter);release(frame);release(decoder);release(factory);};
    if(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))!=S_OK){error="Windows-Bilddecoder nicht verfügbar";done();return false;}
    if(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder)!=S_OK||decoder->GetFrame(0,&frame)!=S_OK){error="Layoutbild kann nicht geöffnet werden: "+path.u8string();done();return false;}
    frame->GetSize(&out.width,&out.height);if(!out.width||!out.height||out.width>8192||out.height>8192){error="Ungültige Layoutbild-Abmessungen";done();return false;}
    if(factory->CreateFormatConverter(&converter)!=S_OK||converter->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)!=S_OK){error="Layoutbild kann nicht nach BGRA konvertiert werden";done();return false;}
    out.stride=out.width*4;out.bytes.resize(static_cast<std::size_t>(out.stride)*out.height);
    if(converter->CopyPixels(nullptr,out.stride,static_cast<UINT>(out.bytes.size()),out.bytes.data())!=S_OK){error="Layoutbild-Pixel können nicht gelesen werden";done();return false;}
    out.alpha.resize(static_cast<std::size_t>(out.width)*out.height);for(std::size_t i=0;i<out.alpha.size();++i)out.alpha[i]=out.bytes[i*4+3];done();return true;
}

void KitLayoutWin::releaseTarget()noexcept{release(background_.bitmap);for(auto& item:items_){release(item.normal.bitmap);release(item.active.bitmap);}}
void KitLayoutWin::clear()noexcept{releaseTarget();items_.clear();background_=Pixels{};hasBackground_=false;canvasW_=canvasH_=1;canvasTarget_={};}

bool KitLayoutWin::load(const std::filesystem::path& manifest,std::string& error){
    clear();try{auto layout=loadKitLayout(manifest);if(!layout)return false;canvasW_=layout->canvasWidth;canvasH_=layout->canvasHeight;
        if(layout->background){if(!decode(*layout->background,background_,error)){clear();return false;}hasBackground_=true;}
        for(const auto& spec:layout->instruments){Item item;item.id=spec.instrumentId;item.x=spec.x;item.y=spec.y;item.w=spec.width;item.h=spec.height;item.z=spec.z;if(!decode(spec.image,item.normal,error)){clear();return false;}if(spec.activeImage&&!decode(*spec.activeImage,item.active,error)){clear();return false;}items_.push_back(std::move(item));}
        return !items_.empty();
    }catch(const std::exception& e){error=e.what();clear();return false;}catch(...){error="Unbekannter Layoutfehler";clear();return false;}
}

bool KitLayoutWin::bind(ID2D1RenderTarget* target)noexcept{
    if(!target)return false;releaseTarget();const auto properties=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    auto create=[&](Pixels& image){return image.bytes.empty()||target->CreateBitmap(D2D1::SizeU(image.width,image.height),image.bytes.data(),image.stride,properties,&image.bitmap)==S_OK;};
    if(hasBackground_&&!create(background_)){releaseTarget();return false;}for(auto& item:items_)if(!create(item.normal)||!create(item.active)){releaseTarget();return false;}return true;
}

void KitLayoutWin::arrange(const D2D1_RECT_F& area)noexcept{
    const double aw=std::max(1.0f,area.right-area.left),ah=std::max(1.0f,area.bottom-area.top),scale=std::min(aw/canvasW_,ah/canvasH_),ox=area.left+(aw-canvasW_*scale)/2,oy=area.top+(ah-canvasH_*scale)/2;
    canvasTarget_=D2D1::RectF(static_cast<float>(ox),static_cast<float>(oy),static_cast<float>(ox+canvasW_*scale),static_cast<float>(oy+canvasH_*scale));
    for(auto& item:items_)item.target=D2D1::RectF(static_cast<float>(ox+item.x*scale),static_cast<float>(oy+item.y*scale),static_cast<float>(ox+(item.x+item.w)*scale),static_cast<float>(oy+(item.y+item.h)*scale));
}

void KitLayoutWin::draw(ID2D1RenderTarget* target,const std::unordered_map<std::string,float>& glows,ID2D1Brush* fallbackGlow)const noexcept{
    if(!target)return;if(hasBackground_&&background_.bitmap)target->DrawBitmap(background_.bitmap,canvasTarget_,1,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    for(const auto& item:items_){if(item.normal.bitmap)target->DrawBitmap(item.normal.bitmap,item.target,1,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);auto glow=glows.find(item.id);const float opacity=glow==glows.end()?0:std::clamp(glow->second,0.0f,1.0f);if(opacity<=0)continue;if(item.active.bitmap)target->DrawBitmap(item.active.bitmap,item.target,opacity,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);else if(fallbackGlow)target->DrawRectangle(item.target,fallbackGlow,2.5f);}
}

std::pair<std::string,double> KitLayoutWin::hit(float x,float y)const noexcept{
    for(auto it=items_.rbegin();it!=items_.rend();++it){const auto& item=*it;if(x<item.target.left||x>=item.target.right||y<item.target.top||y>=item.target.bottom)continue;const float tw=std::max(1.0f,item.target.right-item.target.left),th=std::max(1.0f,item.target.bottom-item.target.top);const auto sx=std::clamp(static_cast<int>((x-item.target.left)*item.normal.width/tw),0,static_cast<int>(item.normal.width)-1),sy=std::clamp(static_cast<int>((y-item.target.top)*item.normal.height/th),0,static_cast<int>(item.normal.height)-1);if(item.normal.alpha[static_cast<std::size_t>(sy)*item.normal.width+static_cast<std::size_t>(sx)]>8){const double nx=(x-(item.target.left+item.target.right)/2)/(tw/2),ny=(y-(item.target.top+item.target.bottom)/2)/(th/2);return {item.id,std::min(1.0,std::sqrt(nx*nx+ny*ny))};}}
    return {};
}

std::vector<KitLayoutPlacement> KitLayoutWin::placements()const{std::vector<KitLayoutPlacement> result;result.reserve(items_.size());for(const auto& item:items_)result.push_back({item.id,item.target});return result;}
}
#endif
