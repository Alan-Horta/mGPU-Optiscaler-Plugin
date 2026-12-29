// El número de cada frame, pintado en la pantalla para reconocerlo después. Cada bit va junto a su contrario: así
// un frame generado a medio camino entre dos números no se confunde con uno real.
#pragma once

#include <windows.h>

#include <array>

struct FrameCode {
    static constexpr unsigned kBits = 12, kCount = 1u << kBits;
    static constexpr LONG kX = 200, kY = 1100, kBlock = 32;

    static constexpr RECT area() { return {kX, kY, kX + static_cast<LONG>(kBits) * kBlock, kY + 2 * kBlock}; }
    // Las casillas blancas; el resto del área es negro.
    static std::array<RECT, kBits> white(unsigned code) {
        std::array<RECT, kBits> r{};
        for (unsigned i = 0; i < kBits; ++i) {
            const LONG x = kX + static_cast<LONG>(i) * kBlock, y = kY + ((code >> i) & 1 ? 0 : kBlock);
            r[i] = {x, y, x + kBlock, y + kBlock};
        }
        return r;
    }
};
