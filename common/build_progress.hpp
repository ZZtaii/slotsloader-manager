#pragma once
// Where a pak build is, for a program that builds the Slots Loader's paks outside the game: SF6 OVERDRIVE MANAGER loads
// amd_ags_x64.dll and calls its SF6SlotsLoader_Build (proxy/slots_proxy.cpp), which sets the function here for that call.
// In the game nothing sets it: each report is one test of a null pointer, and the build is the same.
//
// step: what the build is doing ("stages.scan", "outfits.scan", "pak.write", or the name of a costume loader step that has
// just ended: log_step's own words); done / total: how far into that step (0 / 0: the step has ended).
// slots_proxy.cpp turns these into one figure for the whole build.

#include <cstdint>

namespace build_progress {

using Fn = void (*)(void* ctx, const char* step, uint64_t done, uint64_t total);

inline Fn g_fn = nullptr;
inline void* g_ctx = nullptr;

inline void report(const char* step, uint64_t done, uint64_t total) {
    if (g_fn) g_fn(g_ctx, step, done, total);
}

}  // namespace build_progress
