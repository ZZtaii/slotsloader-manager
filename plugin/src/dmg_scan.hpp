// SF6 Slots — pure scan of a method's native code for a field's displacement (replay_damage.cpp's check of the type database's
// offsets against what the game's own code reads). No game call: a byte buffer in, a verdict out (tests/dmg_scan_test.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

namespace slots::dmgscan {

constexpr size_t kBound = 0x4000;                   // the most of a method's code looked at

// Where a method's code starts once the hook's own jump is skipped (a hooked entry: jmp rel32 / jmp [rip+disp32]; never followed)
inline size_t code_start(const uint8_t* p, size_t n) {
    if (n >= 5 && p[0] == 0xE9) return 5;
    if (n >= 6 && p[0] == 0xFF && p[1] == 0x25) return 6;
    return 0;
}

// How much of the buffer is the method: up to the bound or a run of 4 CC (padding between methods)
inline size_t code_extent(const uint8_t* p, size_t n, size_t from = 0) {
    if (n > kBound) n = kBound;
    for (size_t i = from; i + 4 <= n; ++i)
        if (p[i] == 0xCC && p[i + 1] == 0xCC && p[i + 2] == 0xCC && p[i + 3] == 0xCC) return i;
    return n;
}

// A memory operand [reg + disp] with this displacement: `size` 4 = disp32 (ModRM mod = 10b, the 4 bytes right after it, or after
// ModRM + SIB when rm = 100b), `size` 1 = disp8 (mod = 01b, the byte). mod = 00b (no displacement, or rip-relative) never counts:
// the same four bytes after it are something else (an immediate, another operand).
inline bool has_disp(const uint8_t* p, size_t n, uint32_t disp, int size) {
    const uint8_t mod = size == 4 ? 0x80 : 0x40;
    for (size_t i = 1; i + size <= n; ++i) {
        bool eq = true;
        for (int k = 0; k < size && eq; ++k) eq = p[i + k] == static_cast<uint8_t>(disp >> (8 * k));
        if (!eq) continue;
        if ((p[i - 1] & 0xC0) == mod && (p[i - 1] & 7) != 4) return true;            // ModRM, then the displacement
        if (i >= 2 && (p[i - 2] & 0xC0) == mod && (p[i - 2] & 7) == 4) return true;  // ModRM (rm = 100b), SIB, then it
    }
    return false;
}

}  // namespace slots::dmgscan
