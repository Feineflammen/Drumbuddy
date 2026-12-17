#include "core/state.h"
#include <cmath>
#include <cstring>
#include <limits>

namespace drumbuddy {

StateBytes encodeState(double masterDb) noexcept {
    static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
    StateBytes result{'D', 'B', 'V', 'S', 1, 0, 0, 0};
    std::uint64_t bits = 0;
    std::memcpy(&bits, &masterDb, sizeof(bits));
    for (unsigned i = 0; i < 8; ++i) result[8 + i] = static_cast<std::uint8_t>(bits >> (8 * i));
    return result;
}

bool decodeState(const StateBytes& bytes, double& masterDb) noexcept {
    if (bytes[0] != 'D' || bytes[1] != 'B' || bytes[2] != 'V' || bytes[3] != 'S' ||
        bytes[4] != 1 || bytes[5] != 0 || bytes[6] != 0 || bytes[7] != 0) return false;
    std::uint64_t bits = 0;
    for (unsigned i = 0; i < 8; ++i) bits |= static_cast<std::uint64_t>(bytes[8 + i]) << (8 * i);
    double db = 0.0;
    std::memcpy(&db, &bits, sizeof(db));
    if (!std::isfinite(db) || db < kMinMasterDb || db > kMaxMasterDb) return false;
    masterDb = db;
    return true;
}

} // namespace drumbuddy
