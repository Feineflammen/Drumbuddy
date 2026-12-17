#pragma once
#include "core/state.h"
#include "pluginterfaces/base/ibstream.h"
#include "core/player_state.h"

namespace drumbuddy::vst3 {

inline bool readState(Steinberg::IBStream* stream, double& db) {
    if (!stream) return false;
    StateBytes bytes{};
    Steinberg::int32 offset = 0;
    while (offset < static_cast<Steinberg::int32>(bytes.size())) {
        Steinberg::int32 count = 0;
        if (stream->read(bytes.data() + offset, static_cast<Steinberg::int32>(bytes.size()) - offset, &count) != Steinberg::kResultOk ||
            count <= 0 || count > static_cast<Steinberg::int32>(bytes.size()) - offset) return false;
        offset += count;
    }
    return decodeState(bytes, db);
}

inline bool writeState(Steinberg::IBStream* stream, double db) {
    if (!stream) return false;
    auto bytes = encodeState(db);
    Steinberg::int32 offset = 0;
    while (offset < static_cast<Steinberg::int32>(bytes.size())) {
        Steinberg::int32 count = 0;
        if (stream->write(bytes.data() + offset, static_cast<Steinberg::int32>(bytes.size()) - offset, &count) != Steinberg::kResultOk ||
            count <= 0 || count > static_cast<Steinberg::int32>(bytes.size()) - offset) return false;
        offset += count;
    }
    return true;
}

inline bool streamBytes(Steinberg::IBStream* stream, void* memory, Steinberg::int32 size, bool writing) {
    if(!stream || size<0) return false;
    auto* bytes=static_cast<std::uint8_t*>(memory); Steinberg::int32 offset=0;
    while(offset<size) { Steinberg::int32 count=0; auto r=writing?stream->write(bytes+offset,size-offset,&count):stream->read(bytes+offset,size-offset,&count);
        if(r!=Steinberg::kResultOk || count<=0 || count>size-offset)return false; offset+=count; }
    return true;
}
inline bool readPlayerState(Steinberg::IBStream* stream, PlayerState& state) {
    try {
        StateBytes header{};
        if(!streamBytes(stream,header.data(),8,false) || header[0]!='D' || header[1]!='B' || header[2]!='V' || header[3]!='S' || header[5] || header[6] || header[7])return false;
        if(header[4]==1) { double db=0; if(!streamBytes(stream,header.data()+8,8,false) || !decodeState(header,db))return false; state=PlayerState{}; state.master=db; return true; }
        if(header[4]!=2)return false;
        std::array<std::uint8_t,4> size{}; if(!streamBytes(stream,size.data(),4,false))return false;
        auto n=std::uint32_t(size[0])|(std::uint32_t(size[1])<<8)|(std::uint32_t(size[2])<<16)|(std::uint32_t(size[3])<<24);
        if(n==0 || n>1024*1024)return false;
        std::string json(n,'\0'); if(!streamBytes(stream,json.data(),static_cast<Steinberg::int32>(n),false))return false;
        state=parsePlayerState(json); return true;
    } catch(...) { return false; }
}
inline bool writePlayerState(Steinberg::IBStream* stream,const PlayerState& state) {
    try {
        auto json=serializePlayerState(state); if(json.size()>1024*1024)return false;
        std::array<std::uint8_t,12> header{'D','B','V','S',2,0,0,0};
        for(unsigned i=0;i<4;++i)header[8+i]=static_cast<std::uint8_t>(json.size()>>(8*i));
        return streamBytes(stream,header.data(),12,true) && streamBytes(stream,json.data(),static_cast<Steinberg::int32>(json.size()),true);
    } catch(...) { return false; }
}
} // namespace drumbuddy::vst3
