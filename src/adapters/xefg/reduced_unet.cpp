#include "adapters/xefg/reduced_unet.h"

#include <cstdlib>

thread_local std::uint32_t reducedUNet = 0;

std::uint32_t reductionFor(NetworkDetail detail, unsigned index, unsigned count) {
    if (detail == NetworkDetail::Full) return 0;
    if (detail == NetworkDetail::ThreeQuarters) return 1;
    if (detail == NetworkDetail::Half) return 2;
    // El mismo criterio que Valarck (SideFrame): en 3x, donde las dos están igual de lejos, la segunda.
    if (count == 2) return index == 1 ? 2 : 1;
    const int multiplier = static_cast<int>(count) + 1;
    const int fromMiddle = std::abs(2 * (static_cast<int>(index) + 1) - multiplier);
    return fromMiddle > multiplier % 2 ? 2 : 1;
}
