// Unit test of plugin/src/dmg_scan.hpp (the displacement scan of replay_damage.cpp's code check).
// build_dmg_scan_test.bat
#include <cstdio>
#include <vector>
#include "../src/dmg_scan.hpp"

using namespace slots::dmgscan;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}
static bool d32(std::vector<uint8_t> v, uint32_t d) { return has_disp(v.data(), v.size(), d, 4); }
static bool d8(std::vector<uint8_t> v, uint32_t d) { return has_disp(v.data(), v.size(), d, 1); }

int main() {
    std::printf("Damage offsets: the displacement scan\n");
    check(d32({ 0x48, 0x89, 0x87, 0x60, 0x02, 0, 0 }, 0x260), "mov [rdi+260h], rax (mod 10): found");
    check(!d32({ 0x48, 0x89, 0x87, 0x60, 0x02, 0, 0 }, 0x250), "the old +250h is not there");
    check(d32({ 0x48, 0x8B, 0x84, 0x24, 0xE0, 0x01, 0, 0 }, 0x1E0), "mov rax, [rsp+1E0h] (ModRM rm=100, SIB): found");
    check(!d32({ 0x48, 0xC7, 0x00, 0x60, 0x02, 0, 0 }, 0x260), "mod 00 then the same bytes (an immediate): not found");
    check(!d32({ 0x48, 0x8B, 0x05, 0x60, 0x02, 0, 0 }, 0x260), "rip-relative (mod 00, rm 101): not found");
    check(!d32({ 0x48, 0x8B, 0x44, 0x60, 0x02, 0, 0 }, 0x260), "mod 01 then the bytes: not found (disp8 + others)");
    check(!d32({ 0x60, 0x02, 0, 0 }, 0x260), "at the very start (no ModRM before): not found");
    check(!d32({ 0x48, 0x8B, 0x84, 0x60, 0x02, 0, 0 }, 0x260), "rm=100 (SIB follows): the bytes right after ModRM are not a disp32");
    check(d8({ 0x48, 0x8B, 0x41, 0x18 }, 0x18), "mov rax, [rcx+18h] (mod 01): found");
    check(d8({ 0x48, 0x8B, 0x7C, 0x24, 0x50 }, 0x50), "disp8 after a SIB: found");
    check(!d8({ 0x48, 0x8B, 0x01, 0x18 }, 0x18), "disp8 bytes after mod 00: not found");
    check(!d8({ 0x48, 0x8B, 0x81, 0x18, 0, 0, 0 }, 0x18), "mod 10 for a disp8 search: not found");
    const uint8_t hooked[] = { 0xE9, 0x60, 0x02, 0, 0, 0x90 };
    check(code_start(hooked, sizeof hooked) == 5, "a hooked entry (jmp rel32): code starts after it");
    check(!has_disp(hooked + code_start(hooked, sizeof hooked), 1, 0x260, 4), "the hook's own jump is never scanned");
    const uint8_t ind[] = { 0xFF, 0x25, 0, 0, 0, 0, 0x90 };
    check(code_start(ind, sizeof ind) == 6, "jmp [rip+disp32] hook: starts after it");
    const uint8_t plain[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 };
    check(code_start(plain, sizeof plain) == 0, "a normal prologue: starts at 0");
    const uint8_t pad[] = { 0x90, 0x90, 0xCC, 0xCC, 0xCC, 0xCC, 0x90, 0x90 };
    check(code_extent(pad, sizeof pad) == 2, "a run of CC ends the method");
    const uint8_t one[] = { 0x90, 0xCC, 0x90, 0xCC, 0xCC, 0xCC, 0x90 };
    check(code_extent(one, sizeof one) == sizeof one, "isolated CC bytes do not");
    std::vector<uint8_t> big(0x6000, 0x90);
    check(code_extent(big.data(), big.size()) == kBound, "the bound");
    std::printf(g_fails ? "FAILED %d\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
