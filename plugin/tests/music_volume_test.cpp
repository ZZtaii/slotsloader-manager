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
    check(parse("{\"tracks\": {}}", f, err, skipped) && f.training == 10, "no training key: 10 (unchanged)");
    check(parse("{\"training\": 3, \"tracks\": {}}", f, err, skipped) && f.training == 3, "training 3 read");
    check(parse("{\"training\": 14}", f, err, skipped) && f.training == 10 && parse("{\"training\": -2}", f, err, skipped) && f.training == 0 &&
              parse("{\"training\": 6.6}", f, err, skipped) && f.training == 7 && parse("{\"training\": \"5\"}", f, err, skipped) && f.training == 10,
          "training clamped to 0..10, rounded; a string: 10");

    File w;
    w.log = true;
    w.training = 4;
    w.tracks[70001901] = { "Not On The Sidelines \\ \"x\"", 80 };
    w.tracks[70002001] = { "", 100 };
    w.tracks[70900001] = { "Caf\xC3\xA9", 0 };
    const std::string text = write(w);
    File back;
    check(parse(text, back, err, skipped) && skipped == 0 && back.tracks.size() == 3 && volume_of(back, 70001901) == 80 &&
              volume_of(back, 70900001) == 0 && back.tracks[70001901].title == w.tracks[70001901].title &&
              back.tracks[70900001].title == "Caf\xC3\xA9" && back.log && back.training == 4,
          "written then read: the same tracks, titles, volumes and training");
    size_t lines = 0;
    for (char c : text) lines += c == '\n';
    check(lines == 10, "one line per track (3 tracks and the training line: 10 lines)");
    check(parse(write(File{}), back, err, skipped) && back.tracks.empty() && back.training == 10, "an empty file written then read");

    std::printf("Music volume: the game parameter\n");
    const Domain a = domain_for(false), b = domain_for(true);
    check(near(value_for(0, 100, a), 0) && near(value_for(0, 80, a), -20) && near(value_for(0, 0, a), -100),
          "slider at its top (0): 100 % as is, 80 % = -20, 0 % silent");
    check(near(value_for(-30, 50, a), -65), "slider at 7 (-30): 50 % = the slider at 3.5 (-65)");
    check(near(value_for(-100, 80, a), -100), "slider at 0: stays silent");
    check(near(value_for(5, 100, a), 0), "never past the top");
    check(near(value_for(100, 80, b), 80) && near(value_for(70, 50, b), 35) && near(value_for(0, 100, b), 0),
          "the other reading (0..100): a plain percent");
    std::printf("Music volume: Training\n");
    check(near(share_of(100, 10), 1) && near(share_of(80, 10), 0.8f) && near(share_of(100, 5), 0.5f) && near(share_of(80, 5), 0.4f) &&
              near(share_of(100, 0), 0) && near(share_of(100, 15), 1),
          "share: the track's percent times training / 10 (out of range clamped)");
    check(near(value_at(0, share_of(100, 10), a), value_for(0, 100, a)) && near(value_at(-30, share_of(80, 10), a), value_for(-30, 80, a)),
          "training 10: the same value as without it");
    check(near(value_at(0, share_of(100, 5), a), -50) && near(value_at(-30, share_of(100, 5), a), -65) && near(value_at(0, share_of(100, 0), a), -100),
          "training 5 at the slider's top = the slider at 5; at 7 = the slider at 3.5; training 0 silent");
    check(near(value_at(0, share_of(80, 5), a), -60), "a track at 80 % with training 5: 40 % of the place (-60)");
    check(near(value_at(70, share_of(100, 5), b), 35), "the other reading: a plain share");
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails ? 1 : 0;
}
