#include "core/engine.h"
#include "core/kit_layout.h"
#include "core/player_state.h"
#include "check.h"
#include "generated_fixture.h"
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <new>
#include <set>

namespace { bool tracking=false; std::size_t allocations=0,frees=0; }
void* operator new(std::size_t n) { if(tracking)++allocations; if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc(); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { if(tracking && p)++frees;std::free(p); }
void operator delete[](void* p) noexcept {::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept {::operator delete(p);}
using namespace drumbuddy;
namespace {
const std::filesystem::path root=drumbuddy::tests::generatedReferenceKit("kit-tests");
const std::filesystem::path contractRoot=std::filesystem::u8path(DRUMBUDDY_CONTRACT_ROOT);
Json jsonFile(const std::filesystem::path& p) {auto b=readFile(p,16*1024*1024);return parseJson(std::string_view(reinterpret_cast<const char*>(b.data()),b.size()));}
template<class F> void rejects(F fn,const char* message) {bool rejected=false;try{fn();}catch(const std::exception&){rejected=true;}check(rejected,message);}
Json& instrument(Json& j,std::size_t i) {return j.object.at("instruments").array.at(i);}
Json& art(Json& j,std::size_t i) {return instrument(j,i).object.at("articulations").array.at(0);}
Json& layer(Json& j,std::size_t i,std::size_t l=0) {return art(j,i).object.at("velocity_layers").array.at(l);}
Json& sample(Json& j,std::size_t i,std::size_t l=0,std::size_t s=0) {return layer(j,i,l).object.at("samples").array.at(s);}
void put32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t n) {for(unsigned i=0;i<4;++i)b[p+i]=static_cast<std::uint8_t>(n>>(i*8));}
std::vector<std::uint8_t> wav(int bits,int channels,bool floating=false) {
    const auto count=static_cast<std::size_t>(channels*3*bits/8); std::vector<std::uint8_t> b(44+count+(count&1),0);
    std::memcpy(b.data(),"RIFF",4);put32(b,4,static_cast<std::uint32_t>(b.size()-8));std::memcpy(b.data()+8,"WAVEfmt ",8);put32(b,16,16);b[20]=floating?3:1;b[22]=static_cast<std::uint8_t>(channels);put32(b,24,48000);put32(b,28,48000*channels*bits/8);b[32]=static_cast<std::uint8_t>(channels*bits/8);b[34]=static_cast<std::uint8_t>(bits);std::memcpy(b.data()+36,"data",4);put32(b,40,static_cast<std::uint32_t>(count));
    for(int frame=0;frame<3;++frame)for(int ch=0;ch<channels;++ch) {
        auto p=44+static_cast<std::size_t>((frame*channels+ch)*bits/8);std::uint32_t n=0;
        if(floating) {const float f=frame==0?-1.0f:frame==1?0.0f:0.5f;std::memcpy(&n,&f,4);}
        else n=frame==0?std::uint32_t(1)<<(bits-1):frame==1?0:std::uint32_t(1)<<(bits-2);
        for(int j=0;j<bits/8;++j)b[p+j]=static_cast<std::uint8_t>(n>>(j*8));
    }
    return b;
}
}
int main() {
    int passed=0;
    try {
        runTest("strict JSON / Unicode / finite numbers / duplicate keys",[]{
            for(const auto* s:{"{\"x\":1,\"x\":2}","[1,]","{\"x\":NaN}","01","1.","1e999","true false","\"\\ud800\"","\"\\udc00\"","\"a\n\""})rejects([&]{parseJson(s);},"invalid JSON accepted");
            rejects([]{parseJson(std::string("\"\xc0\x80\"",4));},"overlong UTF8");
            auto j=parseJson("{\"a\":\"\\ud83d\\ude00\",\"n\":1e2,\"b\":true}");check(utf8Length(j.at("a").text())==1,"surrogate pair");check(j.at("n").integer(100,100)==100,"exponent integer");rejects([&]{j.at("b").numeric();},"boolean number");
            check(parseJson(quoteJson("a\n\t\\\"ä")).text()=="a\n\t\\\"ä","string roundtrip");
        },passed);
        runTest("SHA256 published empty/abc vectors",[]{
            check(sha256({})=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","empty hash");
            check(sha256({'a','b','c'})=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","abc hash");
        },passed);
        runTest("PCM16/24/32 float32 mono/stereo endpoints",[]{
            for(int ch:{1,2})for(int bits:{16,24,32}) {auto a=decodeWav(wav(bits,ch),true);check(a.frames()==3 && a.channels==ch,"wav metadata");near(a.pcm[0],-1,0,"negative full scale");near(a.pcm[static_cast<std::size_t>(ch)],0,0,"zero");near(a.pcm[static_cast<std::size_t>(ch)*2],0.5,0,"half scale");}
            for(int ch:{1,2}) {auto b=wav(32,ch,true);auto a=decodeWav(b);near(a.pcm[0],-1,0,"float endpoint");rejects([&]{decodeWav(b,true);},"float must not enter kit v1");put32(b,44,0x7fc00000);rejects([&]{decodeWav(b);},"float NaN");}
        },passed);
        runTest("RIFF unknown chunks and odd pad; malformed sizes",[]{
            auto b=wav(24,1);std::vector<std::uint8_t> extra{'J','U','N','K',1,0,0,0,'x',0};b.insert(b.begin()+36,extra.begin(),extra.end());put32(b,4,static_cast<std::uint32_t>(b.size()-8));check(decodeWav(b,true).frames()==3,"unknown odd chunk");
            for(int mode=0;mode<8;++mode) {auto c=wav(24,2);if(mode==0)c.pop_back();if(mode==1)put32(c,4,1);if(mode==2)c[32]=2;if(mode==3)c[34]=20;if(mode==4)c[20]=0xfe;if(mode==5)put32(c,40,17);if(mode==6)put32(c,28,1);if(mode==7)c[22]=3;rejects([&]{decodeWav(c,true);},"invalid WAV accepted");}
            auto dup=wav(16,1);auto data=std::vector<std::uint8_t>(dup.begin()+36,dup.end());dup.insert(dup.end(),data.begin(),data.end());put32(dup,4,static_cast<std::uint32_t>(dup.size()-8));rejects([&]{decodeWav(dup);},"duplicate data");
        },passed);
        runTest("reference WAVs load with declared hashes and no processing file",[]{auto k=loadKit(root);check(k->audio.size()==7 && k->instruments.size()==3,"reference load");},passed);
        runTest("optional kit layout background, active images and safe paths",[]{
            const auto layoutRoot=drumbuddy::tests::generatedReferenceKit("layout-tests");std::filesystem::create_directories(layoutRoot/"ui");
            std::ofstream(layoutRoot/"ui"/"background.jpg",std::ios::binary).put('x');std::ofstream(layoutRoot/"ui"/"kick.png",std::ios::binary).put('x');std::ofstream(layoutRoot/"ui"/"kick_active.png",std::ios::binary).put('x');
            std::error_code ec;std::filesystem::remove(layoutRoot/"layout.json",ec);check(!loadKitLayout(layoutRoot/"kit.json"),"missing layout remains optional");
            auto writeLayout=[&](const std::string& json){std::ofstream out(layoutRoot/"layout.json",std::ios::binary|std::ios::trunc);out<<json;check(bool(out),"write layout fixture");};
            writeLayout(R"({"layout_version":1,"canvas_width":1200,"canvas_height":800,"background":"ui/background.jpg","instruments":[{"instrument_id":"kick","image":"ui/kick.png","image_active":"ui/kick_active.png","x":100,"y":200,"width":300,"height":250,"z":7}]})");
            auto layout=loadKitLayout(layoutRoot/"kit.json");check(layout&&layout->background&&layout->instruments.size()==1,"extended layout parsed");check(layout->instruments[0].activeImage.has_value()&&layout->instruments[0].z==7,"active image and z parsed");
            writeLayout(R"({"layout_version":1,"canvas_width":1200,"canvas_height":800,"instruments":[{"instrument_id":"kick","image":"../escape.png","x":0,"y":0,"width":100,"height":100}]})");rejects([&]{loadKitLayout(layoutRoot/"kit.json");},"parent path accepted");
            writeLayout(R"({"layout_version":1,"canvas_width":1200,"canvas_height":800,"instruments":[{"instrument_id":"not_in_kit","image":"ui/kick.png","x":0,"y":0,"width":100,"height":100}]})");rejects([&]{loadKitLayout(layoutRoot/"kit.json");},"unknown instrument accepted");
            writeLayout(R"({"layout_version":1,"canvas_width":1200,"canvas_height":800,"instruments":[{"instrument_id":"kick","image":"ui/kick.png","x":1150,"y":0,"width":100,"height":100}]})");rejects([&]{loadKitLayout(layoutRoot/"kit.json");},"out-of-canvas image accepted");
        },passed);
        runTest("invalid manifests rejected completely",[]{
            auto original=jsonFile(root/"kit.json");
            for(int mode=0;mode<21;++mode) {
                auto j=original;
                switch(mode) {
                case 0:j.object.erase("format_version");break;
                case 1:j.object.at("format_version").number=2;break;
                case 2:instrument(j,1).object.at("instrument_id").string="kick";break;
                case 3:sample(j,1,0,1).object.at("sample_id").string="kick";break;
                case 4:art(j,1).object.at("midi").object.at("note").number=36;break;
                case 5:layer(j,1,1).object.at("velocity_min").number=63;break;
                case 6:layer(j,1,1).object.at("velocity_min").number=65;break;
                case 7:sample(j,1,0,1).object.at("round_robin").number=1;break;
                case 8:sample(j,1,0,1).object.at("round_robin").number=3;break;
                case 9:j.object.at("features").array.pop_back();break;
                case 10:j.object.at("features").array[0].string="body_wires";break;
                case 11:sample(j,0).object.at("file").string="samples/../bad.wav";break;
                case 12:sample(j,0).object.at("file").string="samples/Kick.wav";break;
                case 13:j.object.at("audio").object.at("bit_depth").number=20;break;
                case 14:instrument(j,1).object.at("midi").object.at("default_note").number=39;break;
                case 15:art(j,1).object.at("midi").object.erase("note");break;
                case 16:j.object.at("choke_groups").array[0].object.at("id").string="other";break;
                case 17:j.object.at("choke_groups").array[0].object.at("fade_ms").number=0;break;
                case 18:sample(j,0).object.at("sha256").string="a";break;
                case 19:sample(j,0).object.at("frames").number=0;break;
                case 20:layer(j,1).object.at("velocity_min").type=Json::Type::Boolean;break;
                }
                rejects([&]{parseKit(j);},("invalid manifest mode "+std::to_string(mode)).c_str());
            }
            auto j=original;art(j,0).object.at("midi").object["channel"]=parseJson("1");art(j,1).object.at("midi").object["channel"]=parseJson("2");art(j,1).object.at("midi").object.at("note").number=36;instrument(j,1).object.at("midi").object.at("default_note").number=36;check(parseKit(j)->instruments.size()==3,"disjoint MIDI channels allowed");
        },passed);
        runTest("shared neutral selection and choke vectors through real engine",[]{
            auto cases=jsonFile(contractRoot/"tests/fixtures/kit_contract/selection_cases.json");
            for(const auto& c:cases.at("cases").items()) {
                Playback playback(loadKit(root));Engine engine;engine.prepare(48000);engine.activate(&playback);engine.setMasterDb(0);int frame=0;
                for(const auto& e:c.at("events").items()) {
                    auto target=e.at("frame").integer(0,1000000);while(frame<target){engine.nextFrame();++frame;}
                    if(e.at("type").text()=="note_on")engine.noteOn(e.at("channel").integer(1,16),e.at("note").integer(0,127),e.at("velocity").integer(0,127));
                    else continue;
                    const auto& expected=e.at("expected");auto selected=engine.lastSelection();
                    if(expected.type==Json::Type::Null) {check(selected.articulation==-1,"invalid event ignored");continue;}
                    const auto& a=playback.kit->articulations.at(static_cast<std::size_t>(selected.articulation));const auto& l=playback.kit->layers.at(static_cast<std::size_t>(selected.layer));const auto& s=l.samples.at(static_cast<std::size_t>(selected.sample));
                    check(playback.kit->instruments[a.instrument].id==expected.at("instrument_id").text(),"instrument selection");check(a.id==expected.at("articulation_id").text(),"articulation selection");check(l.id==expected.at("velocity_id").text(),"layer selection");check(s.id==expected.at("sample_id").text(),"sample selection");check(s.rr==expected.at("round_robin").integer(1,65535),"RR index");check(selected.choked==expected.at("choked_event_ids").items().size(),"choked voice count");
                }
            }
        },passed);
        runTest("neutral stereo / gain / linear pan / tune / decay / mute solo",[]{
            Playback p(loadKit(root));Engine e;e.activate(&p);e.setMasterDb(0);e.noteOn(1,36,100);const auto& s=p.kit->audio[static_cast<std::size_t>(p.kit->layers[static_cast<std::size_t>(e.lastSelection().layer)].samples[0].data)];
            for(std::size_t f=0;f<200;++f){auto o=e.nextFrame();near(o[0],s.pcm[f*2],1e-12,"neutral left");near(o[1],s.pcm[f*2+1],1e-12,"neutral right");}
            const auto kick=static_cast<std::size_t>(std::find_if(p.kit->instruments.begin(),p.kit->instruments.end(),[](const auto& i){return i.id=="kick";})-p.kit->instruments.begin());
            InstrumentSettings settings;settings.pan=1;settings.gain=-6;settings.tune=12;settings.decay=0.1;e.activate(&p);e.setInstrument(kick,settings);e.noteOn(1,36,100);
            for(std::size_t f=0;f<200;++f){auto o=e.nextFrame();near(o[0],0,0,"pan hard right");near(o[1],s.pcm[f*4+1]*std::pow(10,-6.0/20)*std::exp(-std::log(1000.0)*f/4800),1e-10,"pitch decay gain");}
            settings.mute=true;e.setInstrument(kick,settings);double muted=1;for(int f=0;f<1200;++f){auto o=e.nextFrame();muted=std::abs(o[0])+std::abs(o[1]);}check(muted<1e-4,"mute active voice fades smoothly");
            settings.mute=false;settings.solo=true;e.setInstrument(kick,settings);e.noteOn(1,38,100);check(e.lastSelection().sample>=0,"solo still advances other RR");
        },passed);
        runTest("exact linear choke fade and repeated hit cannot extend fade",[]{
            Playback p(loadKit(root));Engine a,b;a.activate(&p);a.setMasterDb(0);a.noteOn(1,46,100);
            Playback q(loadKit(root));b.activate(&q);b.setMasterDb(0);b.noteOn(1,46,100);
            for(int f=0;f<100;++f){a.nextFrame();b.nextFrame();}
            a.noteOn(1,42,100);auto select=a.lastSelection();auto l=static_cast<std::size_t>(select.layer);const auto& closed=p.kit->audio[p.kit->layers[l].samples[0].data];
            for(int f=0;f<400;++f) {const auto out=a.nextFrame(),open=b.nextFrame();const double factor=std::max(0.0,1-double(f)/384);near(out[0],open[0]*factor+closed.pcm[static_cast<std::size_t>(f)*2],2e-10,"linear choke L");near(out[1],open[1]*factor+closed.pcm[static_cast<std::size_t>(f)*2+1],2e-10,"linear choke R");}
            check(a.activeVoices()==1,"old voice ends after 384 frames");
        },passed);
        runTest("real kit path audio has no heap work; 1000 hits and kit detach",[]{
            Playback p(loadKit(root));Engine e;e.activate(&p);e.prepare(96000);allocations=frees=0;tracking=true;
            for(int i=0;i<1000;++i){e.noteOn(1,i%3==0?38:36,1+i%127);for(int f=0;f<16;++f)(void)e.nextFrame();}e.panic();e.activate(nullptr);tracking=false;
            check(allocations==0 && frees==0,"allocation/deletion in kit audio path");e.noteOn(1,36,127);near(e.nextFrame()[0],0,0,"missing kit stays silent");
        },passed);
        runTest("random RR, velocity overrides, outputs, stop note and voice limit",[]{
            Playback p(loadKit(root));Engine e;e.prepare(48000);e.activate(&p);e.setMasterDb(0);e.setRoundRobinMode(1);int previous=-1;for(int i=0;i<20;++i){e.noteOn(1,38,10);auto selected=e.lastSelection();check(selected.sample!=previous,"random RR direct repeat");previous=selected.sample;}
            const auto snare=static_cast<std::size_t>(std::find_if(p.kit->instruments.begin(),p.kit->instruments.end(),[](const auto& i){return i.id=="snare";})-p.kit->instruments.begin());InstrumentSettings s;s.customVelocity=true;s.velocityBoundaries={20,90,110};s.output=3;s.voiceLimit=4;e.panic();e.setInstrument(snare,s);e.noteOn(1,38,63);check(p.kit->layers[static_cast<std::size_t>(e.lastSelection().layer)].id=="hard","custom boundary");auto buses=e.nextFrameBuses();check(buses[0][0]==0&&buses[3][0]!=0,"instrument output bus");for(int i=0;i<20;++i)e.noteOn(1,38,100);check(e.activeVoices()<=4,"per instrument voice limit");
            const auto hh=static_cast<std::size_t>(std::find_if(p.kit->instruments.begin(),p.kit->instruments.end(),[](const auto& i){return i.id=="hihat";})-p.kit->instruments.begin());InstrumentSettings h;h.stopNote=44;e.panic();e.setInstrument(hh,h);e.noteOn(1,46,100);e.noteOn(1,44,100);for(int i=0;i<800;++i)e.nextFrame();check(e.activeVoices()==0,"cymbal stop fade");
        },passed);
        runTest("v3 state all controls Unicode paths and v2 migration",[]{
            PlayerState s;s.kitId="reference_kit";s.kitPath="C:/Kits/Ölli/kit.json";s.curve=2;s.tune=-4.5;s.master=-8;s.instruments["snare"]={-3,0.2,4,1.5,true,false};
            auto& p=s.instruments["snare"];p.output=5;p.velocityCurve=.25;p.velocityStrength=.7;p.velocityBoundaries={25,70,105};p.customVelocity=true;p.variation=.4;p.midiNote=39;p.stopNote=40;p.voiceLimit=6;
            auto encoded=serializePlayerState(s);auto r=parsePlayerState(encoded);check(serializePlayerState(r)==encoded,"state exact roundtrip");check(r.instruments.at("snare").stopNote==40&&r.instruments.at("snare").output==5,"extended state");
            auto migrated=parsePlayerState(R"({"state_version":2,"kit_id":"reference_kit","kit_path":"C:/old/kit.json","master_gain":-12,"velocity_curve":0,"global_tune":0,"round_robin_mode":"sequential","mapping":"kit","instrument_settings":{"snare":{"gain":0,"pan":0,"tune":0,"decay":0,"mute":false,"solo":false}}})");check(migrated.roundRobinMode==0&&migrated.instruments.at("snare").output==0,"v2 migration defaults");
            auto j=parseJson(encoded);j.object.at("velocity_curve").number=3;rejects([&]{parsePlayerState("{}");},"missing state fields");
        },passed);
    } catch(const std::exception& e) {tracking=false;std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
    std::cout<<passed<<" kit tests passed\n";
}
