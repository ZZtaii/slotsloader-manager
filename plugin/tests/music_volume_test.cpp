// Unit test of plugin/src/music_volume_logic.hpp (the music volume file, steps, the game parameter's value).
// build_music_volume_test.bat
#include <cstdio>
#include <cmath>
#include "../src/music_volume_logic.hpp"

using namespace slots::musicvol;
static int g_fails = 0;
static void check(bool ok, const char* what) {
    std::printf("  %-86s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
    std::printf("Music volume: steps\n");
    check(step(100, 1) == 100, "100 + one step stays at 100 (the slider's top)");
    check(step(100, -1) == 95 && step(95, -1) == 90, "down by 5");
    check(step(0, -1) == 0, "0 - one step stays at 0");
    check(step(83, 1) == 85 && step(83, -1) == 80, "a hand-written 83: to the next multiple of 5 either way");
    check(step(80, 1) == 85 && step(80, -1) == 75, "a multiple of 5: one step");
    check(clamp_volume(250) == 100 && clamp_volume(-3) == 0 && clamp_volume(79.6) == 80, "out of range and fractions clamped / rounded");

    std::printf("Music volume: the file\n");
    File f;
    std::string err;
    int skipped = -1;
    check(parse("{\"log\": false, \"tracks\": {\"70001901\": {\"volume\": 80, \"title\": \"Main \\\"Theme\\\"\"}, \"70900001\": 35}}", f, err, skipped)
              && f.tracks.size() == 2 && volume_of(f, 70001901) == 80 && volume_of(f, 70900001) == 35 && !f.log && f.log_set && skipped == 0
              && f.tracks[70001901].title == "Main \"Theme\"",
          "an object entry and a bare number, log off");
    check(volume_of(f, 12345) == 100, "a track not in the file: 100");
    check(parse("\xEF\xBB\xBF{\"tracks\": {}}", f, err, skipped) && f.tracks.empty() && f.log && !f.log_set, "a BOM, no track, no log key: log on");
    check(parse("{\"tracks\": {\"abc\": 50, \"0\": 50, \"70001901\": {\"title\": \"x\"}, \"70001902\": \"60\", \"70001903\": 150}}", f, err, skipped)
              && skipped == 4 && volume_of(f, 70001903) == 100,
          "bad keys, a missing volume, a string volume left out; 150 clamped to 100");
    check(!parse("{\"tracks\": {\"70001901\": 50,}", f, err, skipped), "broken JSON: refused (the file is never written over)");
    check(!parse("[1, 2]", f, err, skipped), "not an object: refused");
    check(!parse("{\"tracks\": [1]}", f, err, skipped), "tracks not an object: refused");

    File w;
    w.log = true;
    w.tracks[70001901] = { "Not On The Sidelines \\ \"x\"", 80 };
    w.tracks[70002001] = { "", 100 };
    w.tracks[70900001] = { "Caf\xC3\xA9", 0 };
    const std::string text = write(w);
    File back;
    check(parse(text, back, err, skipped) && skipped == 0 && back.tracks.size() == 3 && volume_of(back, 70001901) == 80 &&
              volume_of(back, 70900001) == 0 && back.tracks[70001901].title == w.tracks[70001901].title &&
              back.tracks[70900001].title == "Caf\xC3\xA9" && back.log,
          "written then read: the same tracks, titles and volumes");
    size_t lines = 0;
    for (char c : text) lines += c == '\n';
    check(lines == 9, "one line per track (3 tracks: 9 lines)");
    check(parse(write(File{}), back, err, skipped) && back.tracks.empty(), "an empty file written then read");

    std::printf("Music volume: the game parameter\n");
    const Domain a = domain_for(false), b = domain_for(true);
    check(near(value_for(0, 100, a), 0) && near(value_for(0, 80, a), -20) && near(value_for(0, 0, a), -100),
          "slider at its top (0): 100 % as is, 80 % = -20, 0 % silent");
    check(near(value_for(-30, 50, a), -65), "slider at 7 (-30): 50 % = the slider at 3.5 (-65)");
    check(near(value_for(-100, 80, a), -100), "slider at 0: stays silent");
    check(near(value_for(5, 100, a), 0), "never past the top");
    check(near(value_for(100, 80, b), 80) && near(value_for(70, 50, b), 35) && near(value_for(0, 100, b), 0),
          "the other reading (0..100): a plain percent");
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
