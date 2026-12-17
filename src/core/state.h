#pragma once

#include "core/engine.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace drumbuddy {

// v1 is the initial host-test state, not a kit manifest. Fixed little-endian
// bytes, magic DBVS, version 1, IEEE binary64 master dB. Later states migrate v1.
inline constexpr std::size_t kStateBytes = 16;
using StateBytes = std::array<std::uint8_t, kStateBytes>;
StateBytes encodeState(double masterDb) noexcept;
bool decodeState(const StateBytes& bytes, double& masterDb) noexcept;

} // namespace drumbuddy
