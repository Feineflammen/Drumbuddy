#pragma once
#include "core/engine.h"
#include <map>

namespace drumbuddy {
struct PlayerState {
    double master = kDefaultMasterDb, tune = 0;
    int curve = 0;
    int roundRobinMode = 1;
    std::string kitId, kitPath;
    std::map<std::string, InstrumentSettings> instruments;
};
std::string serializePlayerState(const PlayerState& state);
PlayerState parsePlayerState(const std::string& json);
}
