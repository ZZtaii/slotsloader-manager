// costume_show_test -- tools\sorter\costume_show.cpp (the Installed page's Shown / Hidden switch of each outfit, costume_slots.ini)
// offline: the text functions, the mod a section belongs to, the file's read and write in a scratch folder (%TEMP%). Built and run
// by build_costume_show_test.bat. Exit 0 when every check passes.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "../costume_show.hpp"
#include "../../../common/costume_slots_ini.hpp"

static int g_fail = 0, g_ok = 0;

static void check(bool ok, const char* what) {
    if (ok) ++g_ok;
    else { ++g_fail; std::printf("  FAIL  %s\n", what); }
}

static std::string lf_to(const std::string& s, const char* eol) {
    std::string o;
    for (char c : s) { if (c == '\n') o += eol; else o += c; }
    return o;
}

// The byte ranges where a and b differ: their common head and tail, what is left between
static void diff(const std::string& a, const std::string& b, std::string& was, std::string& now) {
    size_t h = 0;
    while (h < a.size() && h < b.size() && a[h] == b[h]) ++h;
    size_t t = 0;
    while (t < a.size() - h && t < b.size() - h && a[a.size() - 1 - t] == b[b.size() - 1 - t]) ++t;
    was = a.substr(h, a.size() - h - t);
    now = b.substr(h, b.size() - h - t);
}

static const char* kSample =
    "; costume_slots.ini -- written by the Slots Loader at each game start.\n"
    "; show=no hides an outfit from the game's lists and Random; its files stay installed.\n"
    "\n"
    "; Akuma / Akuma Heihachi Bundle 3382 1.zip\n"
    "[ak_heihachi_1]\n"
    "fighter=Akuma\n"
    "outfit=Akuma Heihachi TK8\n"
    "show=yes\n"
    "future_key = kept\n"
    "\n"
    "; Akuma / Akuma Heihachi Bundle 3382 1.zip\n"
    "[ak_heihachi_2]\n"
    "fighter=Akuma\n"
    "outfit=Akuma Heihachi TK7\n"
    "show = YES   \n"
    "\n"
    "; Ryu / Ryu Gi.7z\n"
    "[ryu_gi]\n"
    "fighter=Ryu\n"
    "outfit=Ryu Gi\n"
    "show=no\n";

static void test_parse() {
    const auto v = show_parse(lf_to(kSample, "\r\n"));
    check(v.size() == 3, "parse: three sections");
    if (v.size() != 3) return;
    check(v[0].key == "ak_heihachi_1" && v[0].fighter == "Akuma" && v[0].outfit == "Akuma Heihachi TK8" && v[0].shown, "parse: first section");
    check(v[0].source == "Akuma / Akuma Heihachi Bundle 3382 1.zip", "parse: the comment above is its source");
    check(v[1].shown && v[1].outfit == "Akuma Heihachi TK7", "parse: 'show = YES   ' is shown");
    check(!v[2].shown && v[2].source == "Ryu / Ryu Gi.7z", "parse: show=no is hidden");
    // the values as the plugin reads them (csi::parse_show); one it does not know is shown (and Hide writes "no" over it)
    for (const char* s : {"yes", "1", "on", "visible", "True", "maybe", ""}) {
        std::string t = std::string("[a]\nshow=") + s + "\n";
        check(show_parse(t)[0].shown, "values: shown");
    }
    for (const char* s : {"no", " No ", "FALSE", "0", "off", "hidden", "hide"}) {
        std::string t = std::string("[a]\nshow=") + s + "\n";
        check(!show_parse(t)[0].shown, "values: hidden");
    }
    std::string t = "[a]\nshow=maybe\n";
    check(show_set(t, "a", false) && t == "[a]\nshow=no\n", "values: one not understood, hidden: written over");
    // keys in any case, as the plugin reads them
    t = "[ESF022/ABC/0]\nshow=yes\n[esf022/abc/0]\noutfit=X\n";
    const auto c = show_parse(t);
    check(c.size() == 1 && c[0].sections == 2 && c[0].outfit == "X", "keys: two cases of one key read as one");
    check(show_set(t, "Esf022/Abc/0", false) && t == "[ESF022/ABC/0]\nshow=no\n[esf022/abc/0]\noutfit=X\nshow=no\n", "keys: set in any case");
    // "[ ]" names no section: the shared reader keeps the lines after it in the section before
    t = "[a]\n[ ]\nshow=no\n";
    check(show_parse(t).size() == 1 && !show_parse(t)[0].shown, "'[ ]': not a section, its show= is [a]'s");
    check(show_set(t, "a", true) && t == "[a]\n[ ]\nshow=yes\n", "'[ ]': [a]'s show= set");
}

// What the loader wrote in its lab (C:\t\csi1211\runs\ini_4.ini, 11/12, a copy): read, matched, switched, read back by the
// shared reader as the plugin reads it
static const char* kLoaderFile =
    "; SF6 Costume Slots: which mod outfits the game shows.\r\n"
    ";\r\n"
    "; One section per mod outfit, grouped by fighter. show=no hides the outfit everywhere in the game: the costume lists\r\n"
    "; (Battle Settings, the character select screens, Training's character menu, the replay outfits, Opponent Outfit\r\n"
    "; Settings) and Random's draws. Its files stay installed and no other outfit changes its place, so it comes back as it\r\n"
    "; was with show=yes. A Battle Settings choice of a hidden outfit wears the outfit others see online (Outfit 1 or\r\n"
    "; DriveTech) until it is shown again.\r\n"
    "; Changes take effect at the next start of the game.\r\n"
    ";\r\n"
    "; The loader writes this file at each start of the game: fighter= and outfit= are what the game shows (written again\r\n"
    "; each time, editing them changes nothing), show= is yours and is kept (yes or no; visible / hidden, true / false and\r\n"
    "; 1 / 0 are read too). Outfits no longer installed are dropped from the file; the [key] names the outfit for the\r\n"
    "; loader, do not change it.\r\n"
    "\r\n"
    "; Akuma / Akuma Heihachi Bundle 3382 1 2026-08-05T02-01Z KgWqbptjA.zip\r\n"
    "[esf022/03160257a1735aed/0]\r\n"
    "fighter=Akuma\r\n"
    "outfit=Akuma Heihachi TK8\r\n"
    "show=no\r\n"
    "\r\n"
    "; Akuma / Classic Akuma 3rd Strike Restoration For C2 2917 2.0.zip\r\n"
    "[esf022/88bead6e3011aab8/1]\r\n"
    "fighter=Akuma\r\n"
    "outfit=Classic Akuma 3rd Strike Restoration for C2\r\n"
    "show=yes\r\n"
    "\r\n"
    "; Akuma / SpecterAkuma 3805 1 2026-08-05T23-24Z ylE2NaLTP.zip\r\n"
    "[esf022/86917053d454586c/0]\r\n"
    "fighter=Akuma\r\n"
    "outfit=SpecterAkuma\r\n"
    "show=yes\r\n"
    "\r\n"
    "; Manon / MANON DTW ALT 3717 1 2026-07-16T14-24Z AX10n5CzZ.rar (costume_mods_nsfw)\r\n"
    "[esf005/3f103033c353fac0/4]\r\n"
    "fighter=Manon\r\n"
    "outfit=MANON DRIVE TECH WEAR ALT\r\n"
    "show=yes\r\n";

static void test_loader_file() {
    const std::string orig = kLoaderFile;
    const auto v = show_parse(orig);
    check(v.size() == 4, "loader file: four outfits");
    if (v.size() != 4) return;
    check(v[0].key == "esf022/03160257a1735aed/0" && !v[0].shown && v[0].outfit == "Akuma Heihachi TK8", "loader file: Heihachi hidden");
    check(v[1].shown && v[2].shown && v[3].shown && v[3].fighter == "Manon", "loader file: the others shown");
    const std::vector<ShowCard> cards = {
        {L"costume_mods", L"Akuma", L"SpecterAkuma 3805 1 2026-08-05T23-24Z ylE2NaLTP.zip"},                // 0
        {L"costume_mods", L"Akuma", L"Classic Akuma 3rd Strike Restoration For C2 2917 2.0.zip"},          // 1
        {L"costume_mods", L"Akuma", L"Akuma Heihachi Bundle 3382 1 2026-08-05T02-01Z KgWqbptjA.zip"},      // 2
        {L"costume_mods", L"Manon", L"MANON DTW ALT 3717 1 2026-07-16T14-24Z AX10n5CzZ.rar"},              // 3 (the same in both)
        {L"costume_mods_nsfw", L"Manon", L"MANON DTW ALT 3717 1 2026-07-16T14-24Z AX10n5CzZ.rar"},         // 4
    };
    const auto m = show_match(v, cards);
    check(m.size() == 4 && m[0] == 2 && m[1] == 1 && m[2] == 0, "loader file: each Akuma outfit on its archive");
    check(m.size() == 4 && m[3] == 4, "loader file: '(costume_mods_nsfw)' -> the NSFW folder's copy");
    std::vector<ShowCard> moved(cards.begin(), cards.begin() + 4);   // the NSFW mod moved to Costumes since the game's last start
    check(show_match(v, moved)[3] == 3, "loader file: an NSFW mod moved to Costumes keeps its outfit");
    std::string t = orig;
    check(show_set(t, "esf022/03160257a1735aed/0", true), "loader file: show Heihachi");
    std::string was, now;
    diff(orig, t, was, now);
    check(was == "no" && now == "yes", "loader file: only 'no' became 'yes'");
    check(show_set(t, "esf005/3f103033c353fac0/4", false), "loader file: hide Manon");
    const std::set<std::string> hidden = costume_slots_ini::hidden_keys(costume_slots_ini::parse(t));
    check(hidden.size() == 1 && hidden.count("esf005/3f103033c353fac0/4"), "loader file: the plugin's reader hides Manon alone");
    check(costume_slots_ini::parse(t).bad.empty(), "loader file: no line the shared reader does not understand");
    check(show_set(t, "esf022/03160257a1735aed/0", false) && show_set(t, "esf005/3f103033c353fac0/4", true) && t == orig,
          "loader file: switched back: the same bytes");
}

// Hiding then showing again: only the value's bytes change, and the second toggle gives the file back byte for byte
static void test_toggle_keeps_bytes(const char* eol, const char* name) {
    const std::string orig = "\xEF\xBB\xBF" + lf_to(kSample, eol);
    std::string t = orig;
    char what[160];
    snprintf(what, sizeof what, "%s: hide found its section", name);
    check(show_set(t, "ak_heihachi_1", false), what);
    std::string was, now;
    diff(orig, t, was, now);
    snprintf(what, sizeof what, "%s: hiding changed 'yes' into 'no' only (was '%s', now '%s')", name, was.c_str(), now.c_str());
    check(was == "yes" && now == "no", what);
    const auto v = show_parse(t);
    snprintf(what, sizeof what, "%s: read back hidden, the others as they were", name);
    check(v.size() == 3 && !v[0].shown && v[1].shown && !v[2].shown, what);
    check(show_set(t, "ak_heihachi_1", true), "show again found its section");
    snprintf(what, sizeof what, "%s: hide + show = the same bytes (BOM, comments, unknown key, spaces, line ends)", name);
    check(t == orig, what);
    // 'show = YES   ': the spaces around the value stay
    t = orig;
    show_set(t, "ak_heihachi_2", false);
    diff(orig, t, was, now);
    snprintf(what, sizeof what, "%s: 'show = YES   ' -> 'show = no   ' (spaces kept)", name);
    check(was == "YES" && now == "no" && t.find(std::string("show = no   ") + eol) != std::string::npos, what);
    // already as asked: nothing changes
    t = orig;
    check(show_set(t, "ryu_gi", false) && t == orig, "already hidden: not one byte changed");
    // line ends: none of the other kind appeared
    t = orig;
    show_set(t, "ak_heihachi_1", false);
    const bool crlf = std::string(eol) == "\r\n";
    size_t lone = 0, pairs = 0;
    for (size_t i = 0; i < t.size(); ++i) if (t[i] == '\n') { if (i && t[i - 1] == '\r') ++pairs; else ++lone; }
    snprintf(what, sizeof what, "%s: line ends kept (%zu CRLF, %zu LF)", name, pairs, lone);
    check(crlf ? lone == 0 && pairs > 0 : pairs == 0 && lone > 0, what);
}

static void test_missing_show() {
    // a section without show=: hiding adds "show=no" after its last key line, with the file's line end; showing adds nothing
    const std::string orig = "[a]\r\nfighter=Ryu\r\noutfit=Ryu A\r\n\r\n; Ken / k.zip\r\n[b]\r\nfighter=Ken\r\n";
    std::string t = orig;
    check(show_set(t, "a", true) && t == orig, "no show=, shown asked: nothing written (yes is the default)");
    check(show_set(t, "a", false), "no show=: hiding found the section");
    check(t == "[a]\r\nfighter=Ryu\r\noutfit=Ryu A\r\nshow=no\r\n\r\n; Ken / k.zip\r\n[b]\r\nfighter=Ken\r\n",
          "no show=: 'show=no' right after its last key line, CRLF, the rest untouched");
    check(!show_parse(t)[0].shown && show_parse(t)[1].shown, "no show=: read back hidden, the next section shown");
    // the last section, the file ending without a line end
    t = "[a]\nshow=yes\n[b]\nfighter=Ken";
    check(show_set(t, "b", false) && t == "[a]\nshow=yes\n[b]\nfighter=Ken\nshow=no", "last line without its line end: none added after");
    // a header alone, at the end
    t = "[a]\nshow=yes\n[c]";
    check(show_set(t, "c", false) && t == "[a]\nshow=yes\n[c]\nshow=no", "a header alone at the end: show=no under it");
    // an empty value
    t = "[a]\nshow=\n";
    check(show_parse(t)[0].shown, "'show=' (empty) is shown");
    check(show_set(t, "a", false) && t == "[a]\nshow=no\n", "'show=' set to no");
    // no such section
    t = orig;
    check(!show_set(t, "zz", false) && t == orig, "no [zz]: false, text untouched");
    // the same key in another section and before any section is not touched
    t = "show=yes\n[x]\nshow=yes\n[y]\nshow=yes\n";
    check(show_set(t, "y", false) && t == "show=yes\n[x]\nshow=yes\n[y]\nshow=no\n", "only the section asked changes");
}

static void test_duplicates() {
    // one section with show= twice: both follow; a key in two sections: both sections follow, read as one (last value wins)
    std::string t = "[a]\nshow=yes\noutfit=A\nshow=yes\n\n[b]\nshow=no\n\n[a]\noutfit=A2\n";
    auto v = show_parse(t);
    check(v.size() == 2 && v[0].key == "a" && v[0].sections == 2 && v[0].outfit == "A2" && v[0].shown, "duplicates: [a] read once, its later outfit");
    check(show_set(t, "a", false), "duplicates: hide [a]");
    check(t == "[a]\nshow=no\noutfit=A\nshow=no\n\n[b]\nshow=no\n\n[a]\noutfit=A2\nshow=no\n", "duplicates: every show= of every [a] says no");
    v = show_parse(t);
    check(!v[0].shown && !v[1].shown, "duplicates: read back hidden");
    check(show_set(t, "a", true) && t == "[a]\nshow=yes\noutfit=A\nshow=yes\n\n[b]\nshow=no\n\n[a]\noutfit=A2\nshow=yes\n" && show_parse(t)[0].shown,
          "duplicates: show again: every show= of every [a] says yes, [b] untouched");
}

static void test_duplicates_follow() {
    // after hide + show, every show= of [a] must say yes (the added line included): the switch is never stuck
    std::string t = "[a]\nshow=yes\n[a]\noutfit=A2\n";
    show_set(t, "a", false);
    show_set(t, "a", true);
    check(show_parse(t)[0].shown && t == "[a]\nshow=yes\n[a]\noutfit=A2\nshow=yes\n", "duplicates: hide then show reads shown again");
}

static void test_match() {
    std::vector<ShowCard> cards = {
        {L"costume_mods", L"Akuma", L"Akuma Heihachi Bundle 3382 1.zip"},   // 0
        {L"costume_mods", L"Ryu", L"Ryu Gi.7z"},                            // 1
        {L"costume_mods_nsfw", L"Ryu", L"Ryu Gi.7z"},                       // 2 (the same name in the NSFW folder)
        {L"costume_mods", L"", L"All In One Pack.rar"},                     // 3 (several characters)
        {L"costume_mods", L"Chun-Li", L"Qipao Unpacked"},                   // 4 (a folder)
        {L"costume_mods", L"Juri", L"Ünïcode Ëxtra.zip"},                   // 5
    };
    std::vector<ShowEntry> e(12);
    e[0].source = "Akuma / Akuma Heihachi Bundle 3382 1.zip";
    e[1].source = "akuma/akuma heihachi bundle 3382 1";              // no extension, other case
    e[2].source = "Ryu / Ryu Gi.7z";
    e[3].source = "Ryu / Ryu Gi.7z (costume_mods_nsfw)";
    e[4].source = "Ken / All In One Pack.rar";                       // at the category's root, named after a fighter
    e[5].source = "Chun-Li / Qipao Unpacked / natives";              // deeper than the mod: its mod higher up
    e[6].source = "Akuma / Akuma Heihachi Bundle ... .zip";          // a name cut in the middle
    e[7].source = "Juri / ÜNÏCODE ËXTRA.zip";                         // UTF-8, any case
    e[8].source = "Akuma / Something Else.zip";
    e[9].source = "Ken / ... ";                                       // dots alone: nothing
    e[10].source = "";                                                // no comment: none (the key names no file)
    e[10].key = "esf022/03160257a1735aed/0";
    e[11].source = "Ryu / Ryu Gi.7z (COSTUME_MODS_NSFW)";             // the tag in any case
    const auto m = show_match(e, cards);
    check(m.size() == 12, "match: one answer per entry");
    if (m.size() != 12) return;
    check(m[0] == 0, "match: folder / archive");
    check(m[1] == 0, "match: without its extension, any case");
    check(m[2] == 1, "match: Ryu / Ryu Gi.7z -> costume_mods, not the NSFW copy");
    check(m[3] == 2, "match: Ryu / Ryu Gi.7z (costume_mods_nsfw) -> the NSFW one");
    check(m[4] == 3, "match: a mod for several characters");
    check(m[5] == 4, "match: a path inside the mod finds the mod");
    check(m[6] == 0, "match: '...' in a name");
    check(m[7] == 5, "match: UTF-8 names in any case");
    check(m[8] == -1, "match: another archive: none");
    check(m[9] == -1, "match: dots alone: none");
    check(m[10] == -1, "match: no comment: none");
    check(m[11] == 2, "match: the NSFW tag in any case");
}

static std::string big_file(int n, const char* eol) {
    std::string s = std::string("; costume_slots.ini") + eol + eol;
    for (int i = 0; i < n; ++i) {
        char b[512];
        snprintf(b, sizeof b, "; Fighter%02d / Mod number %03d with a long long name %d.zip%s[key_%03d]%sfighter=Fighter%02d%soutfit=Outfit %03d%sshow=%s%s%s",
                 i % 25, i, i * 7, eol, i, eol, i % 25, eol, i, eol, i % 9 == 0 ? "no" : "yes", eol, eol);
        s += b;
    }
    return s;
}

static void test_big() {
    const std::string orig = big_file(200, "\r\n");
    const auto t0 = std::chrono::steady_clock::now();
    auto v = show_parse(orig);
    check(v.size() == 200, "200 entries: 200 read");
    int hidden = 0;
    for (auto& e : v) hidden += e.shown ? 0 : 1;
    check(hidden == 23, "200 entries: 23 hidden (every 9th)");
    std::string t = orig;
    check(show_set(t, "key_137", false), "200 entries: hide key_137");
    std::string was, now;
    diff(orig, t, was, now);
    check(was == "yes" && now == "no", "200 entries: one value changed, nothing else");
    v = show_parse(t);
    check(!v[137].shown && v[136].shown && v[138].shown, "200 entries: key_137 alone hidden");
    std::vector<ShowCard> cards;
    for (int i = 0; i < 200; ++i) {
        wchar_t f[32], n[128];
        swprintf(f, 32, L"Fighter%02d", i % 25);
        swprintf(n, 128, L"Mod number %03d with a long long name %d.zip", i, i * 7);
        cards.push_back({L"costume_mods", f, n});
    }
    const auto m = show_match(v, cards);
    bool all = m.size() == 200;
    for (int i = 0; all && i < 200; ++i) all = m[i] == i;
    check(all, "200 entries: each matched to its own mod");
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    char what[96];
    snprintf(what, sizeof what, "200 entries: parse + set + parse + match in %.1f ms (< 500)", ms);
    check(ms < 500, what);
}

static void test_files() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"costume_show_test_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring file = dir + L"\\costume_slots.ini";
    std::string text;
    unsigned long err = 1;
    check(show_read_file(file, text, &err) == ShowFile::Missing && text.empty() && err == 0, "file: missing -> Missing");
    check(show_read_file(dir + L"\\no_folder\\costume_slots.ini", text) == ShowFile::Missing, "file: missing folder -> Missing");
    const std::string orig = "\xEF\xBB\xBF" + lf_to(kSample, "\r\n");
    check(show_write_file(file, orig) == 0, "file: written");
    check(show_read_file(file, text) == ShowFile::Read && text == orig, "file: read back byte for byte");
    std::string t = text;
    show_set(t, "ryu_gi", true);
    check(show_write_file(file, t) == 0, "file: written again over it");
    check(show_read_file(file, text) == ShowFile::Read && text == t && show_parse(text)[2].shown, "file: the change is there");
    check(GetFileAttributesW((file + L".manager.tmp").c_str()) == INVALID_FILE_ATTRIBUTES, "file: no temporary file left");
    // held open without sharing (as a program writing it would): the write fails and the file stays as it was
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    std::string t2 = t;
    show_set(t2, "ryu_gi", false);
    const unsigned long we = show_write_file(file, t2);
    CloseHandle(h);
    check(we != 0, "file: held by another program: the write says why");
    check(show_read_file(file, text) == ShowFile::Read && text == t, "file: held: left as it was");
    check(GetFileAttributesW((file + L".manager.tmp").c_str()) == INVALID_FILE_ATTRIBUTES, "file: held: no temporary file left");
    DeleteFileW(file.c_str());
    RemoveDirectoryW(dir.c_str());
}

int main() {
    test_parse();
    test_toggle_keeps_bytes("\r\n", "CRLF");
    test_toggle_keeps_bytes("\n", "LF");
    test_missing_show();
    test_duplicates();
    test_duplicates_follow();
    test_match();
    test_loader_file();
    test_big();
    test_files();
    std::printf("costume_show_test: %d ok, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
