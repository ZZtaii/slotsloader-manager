// Unit test of plugin/src/two_pc_logic.hpp (the 2-PC Test Room sync log: its lines, its hash, the samples' frames).
// build_two_pc_test.bat
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include "../src/two_pc_logic.hpp"

using namespace slots::twopc;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-90s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

int main() {
    Sample s;
    s.round = 1;
    s.frame = 600;
    s.fight = 4;
    s.p[0] = Pl{ -98304, 0, 10000, 60000, 1, 0 };
    s.p[1] = Pl{ 98304, 0, 9500, 45000, 670, 65536 };

    std::printf("2-PC sync log: the line\n");
    const std::string l = line_of("S", s);
    check(l.rfind("S r=1 f=600 st=4 p1x=-98304 p1y=0 p1hp=10000 p1dr=60000 p1act=1 p1af=0 p2x=98304 p2y=0 p2hp=9500 p2dr=45000 p2act=670 p2af=65536 hash=", 0) == 0,
          "every value, in order, then the hash");
    check(l.size() == std::strlen("S r=1 f=600 st=4 p1x=-98304 p1y=0 p1hp=10000 p1dr=60000 p1act=1 p1af=0 p2x=98304 p2y=0 p2hp=9500 p2dr=45000 p2act=670 p2af=65536 hash=") + 8,
          "the hash: 8 hex digits");

    std::printf("2-PC sync log: the hash\n");
    Sample t = s;
    check(hash_of(s) == hash_of(t), "the same values: the same hash");
    t.p[1].af += 1;
    check(hash_of(s) != hash_of(t), "one action frame apart: another hash");
    t = s;
    std::swap(t.p[0], t.p[1]);
    check(hash_of(s) != hash_of(t), "the two fighters swapped: another hash (the order counts)");
    t = s;
    t.frame = 660;
    check(hash_of(s) != hash_of(t), "another frame: another hash");
    // FNV-1a of the empty input is its offset basis; one word 0: four zero bytes
    uint32_t h = 2166136261u;
    for (int i = 0; i < 4; ++i) { h ^= 0u; h *= 16777619u; }
    check(fnv_word(2166136261u, 0) == h, "FNV-1a over a word's 4 bytes, little-endian");
    check(fnv_word(2166136261u, 0x01020304u) != fnv_word(2166136261u, 0x04030201u), "the byte order counts");

    std::printf("2-PC sync log: the frames sampled\n");
    check(due(-1, 0) && due(-1, 60) && !due(-1, 61) && !due(-1, 59), "a multiple of 60 only");
    check(!due(bucket_of(600), 600) && due(bucket_of(600), 660), "once per multiple (a frame read twice: one line)");
    check(due(bucket_of(660), 600), "a new round's counter going back: sampled again");

    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
