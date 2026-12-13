// SF6 OVERDRIVE MANAGER -- keylabel.hpp: physical keys for the letter shortcuts, and their labels on the player's layout.
#include "keylabel.hpp"

#include <cstdio>

namespace keylabel {
namespace {

// The scan codes of the letter keys of a keyboard (set 1 make codes, the same on every layout), by the US letter at that position
const struct { wchar_t letter; unsigned scan; } kPos[] = {
    {L'Q', 0x10}, {L'W', 0x11}, {L'E', 0x12}, {L'R', 0x13}, {L'T', 0x14}, {L'Y', 0x15}, {L'U', 0x16}, {L'I', 0x17}, {L'O', 0x18}, {L'P', 0x19},
    {L'A', 0x1E}, {L'S', 0x1F}, {L'D', 0x20}, {L'F', 0x21}, {L'G', 0x22}, {L'H', 0x23}, {L'J', 0x24}, {L'K', 0x25}, {L'L', 0x26},
    {L'Z', 0x2C}, {L'X', 0x2D}, {L'C', 0x2E}, {L'V', 0x2F}, {L'B', 0x30}, {L'N', 0x31}, {L'M', 0x32},
};

HKL g_test = nullptr;            // the layout the hints are drawn with (tests), else the UI thread's
HKL g_cached = nullptr;          // the UI thread's layout, asked once per change
bool g_have = false;

unsigned scan_of(wchar_t letter) {
    for (auto& p : kPos) if (p.letter == letter) return p.scan;
    return 0;
}

HKL current() {
    if (g_test) return g_test;
    if (!g_have) { g_cached = GetKeyboardLayout(GetCurrentThreadId()); g_have = true; }   // the thread that draws is the window's
    return g_cached;
}

}  // namespace

WPARAM physical(WPARAM vk, LPARAM lparam, bool alt_or_ctrl) {
    if (alt_or_ctrl) return vk;
    if (lparam & (1 << 24)) return vk;   // an extended key (arrows, the numpad's Enter...) is never a letter position
    const unsigned scan = (unsigned)((lparam >> 16) & 0xFF);
    for (auto& p : kPos) if (p.scan == scan) return p.letter;
    return vk;
}

std::wstring label_of_scan(unsigned scan, HKL layout) {
    wchar_t letter = 0;
    for (auto& p : kPos) if (p.scan == scan) letter = p.letter;
    std::wstring out;
    const UINT vk = MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK, layout);
    UINT ch = vk ? MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) : 0;
    ch &= 0x7FFFFFFF;                  // the top bit: a dead key (its sign is still the label)
    if (ch >= 0x20) {
        wchar_t c = (wchar_t)ch;
        if (c >= L'a' && c <= L'z') c = wchar_t(c - 32);
        out.assign(1, c);
    } else {
        wchar_t nm[32] = {};
        if (GetKeyNameTextW((LONG)(scan << 16), nm, 31) > 0) out = nm;
    }
    if (out.empty() && letter) out.assign(1, letter);
    return out;
}

std::wstring label(wchar_t us_letter, HKL layout) {
    const unsigned scan = scan_of(us_letter);
    if (!scan) return std::wstring(1, us_letter);
    return label_of_scan(scan, layout ? layout : current());
}

std::wstring hint_text(const std::wstring& key) {
    if (key.size() == 1 && key[0] >= L'A' && key[0] <= L'Z') return label(key[0]);
    return key;
}

bool set_test_layout(const std::wstring& klid) {
    if (klid.empty()) { g_test = nullptr; return true; }
    HKL h = LoadKeyboardLayoutW(klid.c_str(), 0);
    if (!h) return false;
    g_test = h;
    return true;
}

void layout_changed() { g_have = false; }

int selftest(const std::function<void(const std::string&)>& say) {
    int bad = 0;
    auto narrow = [](const std::wstring& w) {
        std::string s;
        for (wchar_t c : w) s += c < 0x80 ? char(c) : '?';
        return s;
    };
    auto check = [&](const char* what, bool ok, const std::string& detail) {
        say(std::string(ok ? "ok   " : "FAIL ") + what + (detail.empty() ? "" : ": " + detail));
        if (!ok) ++bad;
    };
    // the position table: physical() must give the US letter of the scan code, whatever the virtual key, and leave the other keys alone
    {
        bool all = true;
        for (auto& p : kPos) {
            const LPARAM lp = (LPARAM)p.scan << 16;
            if (physical((WPARAM)L'X', lp, false) != (WPARAM)p.letter) all = false;
        }
        check("positions: every letter scan code gives its US letter", all, "");
        check("positions: Ctrl keeps the layout's character", physical((WPARAM)L'V', (LPARAM)0x2F << 16, true) == (WPARAM)L'V', "");
        check("positions: an extended key stays", physical(VK_LEFT, ((LPARAM)0x4B << 16) | (1 << 24), false) == (WPARAM)VK_LEFT, "");
        check("positions: Esc (scan 1) stays", physical(VK_ESCAPE, (LPARAM)1 << 16, false) == (WPARAM)VK_ESCAPE, "");
    }
    struct Want { wchar_t pos; const wchar_t* us; const wchar_t* fr; };
    const Want want[] = {
        {L'Q', L"Q", L"A"}, {L'W', L"W", L"Z"}, {L'E', L"E", L"E"}, {L'R', L"R", L"R"}, {L'P', L"P", L"P"},
        {L'A', L"A", L"Q"}, {L'F', L"F", L"F"}, {L'G', L"G", L"G"}, {L'L', L"L", L"L"}, {L'Z', L"Z", L"W"},
        {L'B', L"B", L"B"}, {L'N', L"N", L"N"}, {L'M', L"M", L","}, {L'V', L"V", L"V"}, {L'H', L"H", L"H"},
        {L'C', L"C", L"C"}, {L'S', L"S", L"S"}, {L'O', L"O", L"O"}, {L'I', L"I", L"I"},
    };
    const struct { const wchar_t* klid; const char* name; bool french; } lays[] = { {L"00000409", "US 00000409", false}, {L"0000040C", "French AZERTY 0000040C", true} };
    for (auto& l : lays) {
        HKL h = LoadKeyboardLayoutW(l.klid, 0);
        if (!h) { check((std::string(l.name) + " loads").c_str(), false, "LoadKeyboardLayoutW failed"); continue; }
        std::string seen;
        bool all = true;
        for (const Want& w : want) {
            const std::wstring got = label(w.pos, h), exp = l.french ? w.fr : w.us;
            seen += narrow(std::wstring(1, w.pos)) + "=" + narrow(got) + " ";
            if (got != exp) { all = false; seen += "(expected " + narrow(exp) + ") "; }
        }
        check((std::string(l.name) + ": the position's label").c_str(), all, seen);
    }
    check("hint_text: Esc and arrows as they are", hint_text(L"Esc") == L"Esc" && hint_text(L"\u2190 \u2192") == L"\u2190 \u2192", "");
    return bad;
}

}  // namespace keylabel
