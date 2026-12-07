// Unit test of plugin/src/alias_files.hpp: whose files a slot worn by the alias rides on (29/11/2026, a spectated match).
// Build and run: build_alias_files_test.bat (prints "all ok" and exits 0 when every check passes).
#include "../src/alias_files.hpp"

#include <cstdio>

using namespace slots::alias_files;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-80s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

int main() {
    int spectate = 0, training = 0, match = 0, room = 0;   // flow maps (their addresses only)
    const void *S = &spectate, *T = &training, *M = &match, *R = &room;
    const int V10 = 10, V5 = 5, O1 = 0, DT = 4;

    // a spectated match (online, not managed requests of its own flow map): its slot files count for its fighters
    const std::vector<Extra> spec = { { V10, 0, 0, O1, S } };
    check(held_for_build(true, false, spec, V10, S), "spectated match: the slot asked of SpectateFlowMap counts for its build");
    check(!held_for_build(true, false, spec, V5, S), "spectated match: another slot does not");
    check(!held_for_build(true, false, spec, V10, M), "online match on another flow map: the spectate's files do not count");
    check(!held_for_build(true, false, spec, V10, nullptr), "online, flow map not known: not counted");
    check(held_for_build(true, true, {}, V10, M), "online match: managed files count (unchanged)");

    // a Custom Room: the training area's not managed files (its own flow map) never count for the online match (23/10)
    const std::vector<Extra> roomx = { { V10, 0, 0, O1, R } };
    check(!held_for_build(true, false, roomx, V10, M), "Custom Room: the training area's files do not count for the match");
    check(held_for_build(false, false, roomx, V10, R), "Custom Room: they count for the training area itself (offline)");

    // offline: unchanged, any request next to a carrier's
    check(held_for_build(false, false, { { V10, 0, 0, O1, T } }, V10, T), "Training: its own request counts");
    check(held_for_build(false, false, { { V10, 0, 0, O1, T } }, V10, S), "offline, another flow map's request: still counts (rule since 22/10)");
    check(!held_for_build(false, false, {}, V10, T), "offline, nothing asked: not held (the carrier is worn)");

    // a new flow map asks for its own files: the spectate's are let go with its flow map
    check(asked_by(spec, V10, S) == 1, "the spectate's request counted for the spectate");
    check(asked_by(spec, V10, T) == 0, "not for the Training after it: Training asks for its own");
    const std::vector<Extra> mirror = { { V10, 0, 0, O1, T }, { V10, 0, 1, O1, T }, { V10, 0, 0, O1, S } };
    check(asked_by(mirror, V10, T) == 2, "a mirror's two requests of the same flow map");

    // unload: the unloading flow map's own request first, else the newest of that carrier
    const std::vector<Extra> two = { { V10, 0, 0, O1, T }, { V10, 0, 0, O1, S } };
    check(unload_pick(two, O1, T) == 0, "Training unloads its own request, not the newer spectate's");
    check(unload_pick(two, O1, S) == 1, "the spectate unloads its own");
    check(unload_pick(two, O1, M) == 1, "a flow map with none of its own: the newest (the rule before)");
    check(unload_pick(two, DT, T) == -1, "another carrier: none");
    check(unload_pick({}, O1, T) == -1, "nothing asked: none");

    if (fails) { std::printf("%d FAILED\n", fails); return 1; }
    std::printf("all ok\n");
    return 0;
}
