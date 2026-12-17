#include "core/engine.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

using namespace drumbuddy;
int main(int argc,char** argv) {
    if(argc<2){std::cerr<<"kit_probe <kit.json or folder> [demo.wav]\n";return 2;}
    try {
        Playback p(loadKit(std::filesystem::u8path(argv[1])));Engine e;e.prepare(48000);e.activate(&p);e.setMasterDb(-12);std::set<std::string> played;double peak=0;
        for(const auto& a:p.kit->articulations)for(auto layerIndex:a.layers) {
            const auto& l=p.kit->layers[layerIndex];
            for(std::size_t rr=0;rr<l.samples.size();++rr) {
                e.panic();e.noteOn(a.channel?a.channel:10,a.note,l.low);auto selected=e.lastSelection();
                if(selected.layer!=static_cast<int>(layerIndex) || selected.sample!=static_cast<int>(rr))throw std::runtime_error("selection mismatch");
                played.insert(l.samples[rr].id);
                for(int f=0;f<4096;++f)for(auto v:e.nextFrame()){if(!std::isfinite(v))throw std::runtime_error("nonfinite audio");peak=std::max(peak,std::abs(v));}
            }
        }
        std::cout<<"Kit "<<p.kit->id<<": "<<p.kit->instruments.size()<<" instruments, "<<p.kit->articulations.size()<<" articulations, "<<played.size()<<" samples played; "<<p.kit->decodedBytes<<" RAM bytes, peak "<<peak<<"\n";
        if(peak==0)throw std::runtime_error("all samples silent");
        if(argc>2) {
            constexpr std::uint32_t frames=48000*16;std::ofstream out(std::filesystem::u8path(argv[2]),std::ios::binary);if(!out)throw std::runtime_error("cannot write demo");
            auto u16=[&](unsigned v){out.put(static_cast<char>(v));out.put(static_cast<char>(v>>8));};auto u32=[&](std::uint32_t v){for(unsigned i=0;i<4;++i)out.put(static_cast<char>(v>>(8*i)));};
            out.write("RIFF",4);u32(36+frames*6);out.write("WAVEfmt ",8);u32(16);u16(1);u16(2);u32(48000);u32(48000*6);u16(6);u16(24);out.write("data",4);u32(frames*6);
            e.activate(&p);std::size_t index=0;peak=0;
            for(std::uint32_t f=0;f<frames;++f) {
                if(f%12000==0) {const auto& a=p.kit->articulations[index++%p.kit->articulations.size()];e.noteOn(a.channel?a.channel:10,a.note,20+static_cast<int>((index*29)%108));}
                for(double v:e.nextFrame()) {peak=std::max(peak,std::abs(v));auto n=static_cast<std::int32_t>(std::lround(std::clamp(v,-1.0,1.0)*8388607));for(unsigned i=0;i<3;++i)out.put(static_cast<char>(n>>(8*i)));}
            }
            if(!out)throw std::runtime_error("demo write failed");std::cout<<"16s 48kHz/24bit stereo demo, peak "<<peak<<"\n";
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
