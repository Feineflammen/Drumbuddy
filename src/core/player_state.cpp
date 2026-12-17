#include "core/player_state.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace drumbuddy {
std::string serializePlayerState(const PlayerState& s) {
    std::ostringstream out; out.imbue(std::locale::classic()); out << std::setprecision(17);
    out << "{\"state_version\":3,\"kit_id\":" << quoteJson(s.kitId) << ",\"kit_path\":" << quoteJson(s.kitPath)
        << ",\"master_gain\":" << s.master << ",\"velocity_curve\":" << s.curve << ",\"global_tune\":" << s.tune
        << ",\"round_robin_mode\":" << quoteJson(s.roundRobinMode == 1 ? "random_no_repeat" : "sequential") << ",\"mapping\":\"kit\",\"instrument_settings\":{";
    bool first = true;
    for (const auto& pair : s.instruments) {
        if (!first) out << ','; first = false; const auto& p = pair.second;
        out << quoteJson(pair.first) << ":{\"gain\":" << p.gain << ",\"pan\":" << p.pan << ",\"tune\":" << p.tune
            << ",\"decay\":" << p.decay << ",\"mute\":" << (p.mute ? "true" : "false") << ",\"solo\":" << (p.solo ? "true" : "false")
            << ",\"output\":" << p.output << ",\"velocity_curve\":" << p.velocityCurve << ",\"velocity_strength\":" << p.velocityStrength
            << ",\"velocity_boundaries\":[" << p.velocityBoundaries[0] << ',' << p.velocityBoundaries[1] << ',' << p.velocityBoundaries[2] << ']'
            << ",\"custom_velocity\":" << (p.customVelocity ? "true" : "false") << ",\"variation\":" << p.variation
            << ",\"midi_note\":" << p.midiNote << ",\"stop_note\":" << p.stopNote << ",\"voice_limit\":" << p.voiceLimit << '}';
    }
    return out.str() + "}}";
}
PlayerState parsePlayerState(const std::string& source) {
    auto j = parseJson(source); const int version=j.at("state_version").integer(2,3); PlayerState s;
    auto num = [](const Json& j, const char* name, double lo, double hi) { auto v = j.at(name).numeric(); if (v < lo || v > hi) throw std::runtime_error("State: value out of range"); return v; };
    auto flag = [](const Json& j, const char* name) { const auto& v = j.at(name); if (v.type != Json::Type::Boolean) throw std::runtime_error("State: expected boolean"); return v.boolean; };
    s.kitId = j.at("kit_id").text(); s.kitPath = j.at("kit_path").text();
    if (s.kitId.size() > 64 || s.kitPath.size() > 32768 || s.kitPath.find('\0') != std::string::npos) throw std::runtime_error("State: invalid kit reference");
    s.master = num(j,"master_gain",kMinMasterDb,kMaxMasterDb); s.tune = num(j,"global_tune",-12,12); s.curve = j.at("velocity_curve").integer(0,2);
    const auto mode=j.at("round_robin_mode").text(); if(mode=="sequential")s.roundRobinMode=0;else if(version>=3 && mode=="random_no_repeat")s.roundRobinMode=1;else throw std::runtime_error("State: unsupported mapping/RR");
    if (j.at("mapping").text() != "kit") throw std::runtime_error("State: unsupported mapping/RR");
    const auto& instruments = j.at("instrument_settings"); instruments.requireObject();
    if (instruments.object.size() > kMaxInstruments) throw std::runtime_error("State: too many instruments");
    for (const auto& pair : instruments.object) {
        if (pair.first.size() > 64) throw std::runtime_error("State: invalid instrument ID");
        const auto& v=pair.second; InstrumentSettings p;
        p.gain=num(v,"gain",-96,24); p.pan=num(v,"pan",-1,1); p.tune=num(v,"tune",-12,12); p.decay=num(v,"decay",0,20);
        p.mute=flag(v,"mute"); p.solo=flag(v,"solo"); s.instruments.emplace(pair.first,p);
        if(version>=3) {
            p.output=v.at("output").integer(0,static_cast<int>(kOutputBuses-1));p.velocityCurve=num(v,"velocity_curve",-1,1);p.velocityStrength=num(v,"velocity_strength",0,1);p.variation=num(v,"variation",0,1);
            const auto& boundaries=v.at("velocity_boundaries").items();if(boundaries.size()!=3)throw std::runtime_error("State: expected three velocity boundaries");
            for(std::size_t i=0;i<3;++i)p.velocityBoundaries[i]=boundaries[i].integer(2,127);
            if(!(p.velocityBoundaries[0]<p.velocityBoundaries[1]&&p.velocityBoundaries[1]<p.velocityBoundaries[2]))throw std::runtime_error("State: velocity boundaries not increasing");
            p.customVelocity=flag(v,"custom_velocity");p.midiNote=v.at("midi_note").integer(-1,127);p.stopNote=v.at("stop_note").integer(-1,127);p.voiceLimit=v.at("voice_limit").integer(1,32);
            s.instruments[pair.first]=p;
        }
    }
    return s;
}
}
