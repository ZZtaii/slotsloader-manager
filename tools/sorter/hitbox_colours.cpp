// SF6 OVERDRIVE MANAGER -- More > Hitbox Colours: the Training Lab's "box_colours" read and written. See hitbox_colours.hpp.
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "costume_show.hpp"
#include "hitbox_colours.hpp"
#include "sorter.hpp"

namespace {

std::wstring under(const std::wstring& game_dir, const wchar_t* rel) { return game_dir + L"\\" + rel; }

// The settings text the game reads: config.json, else (as the game's own first start does) the first builds' native_boxes.json
ShowFile read_settings(const std::wstring& game_dir, std::string& text, unsigned long* error, bool* exists) {
    ShowFile r = show_read_file(under(game_dir, kHbConfigRel), text, error);
    if (exists) *exists = r != ShowFile::Missing;
    if (r == ShowFile::Missing && show_read_file(under(game_dir, kHbOldConfigRel), text, nullptr) != ShowFile::Read) text.clear();
    return r;
}

// The display's own outline thickness in pixels, as the game takes it from the text: "line_px" (absent: 1, or 2 with the
// primitive renderer; 0: the thickness is given in metres there, shown as the renderer's default), held to what the gauge shows
int own_line_of(const std::string& text) {
    const size_t root = text.find('{');
    size_t kq = 0, vb = 0, ve = 0;
    bool primitive = false;
    double px = 0.0;
    if (root != std::string::npos) {
        if (bc::find_member(text, root, "renderer", kq, vb, ve)) primitive = text.compare(vb, ve - vb, "\"primitive\"") == 0;
        if (bc::find_member(text, root, "line_px", kq, vb, ve)) {
            const std::string v = text.substr(vb, ve - vb);
            char* e = nullptr;
            const double d = std::strtod(v.c_str(), &e);
            if (e == v.c_str() + v.size() && d > 0.0 && d < 50.0) px = d;   // the game's own range; anything else: its default
        }
    }
    if (!(px > 0.0)) px = primitive ? 2.0 : 1.0;
    return std::max((int)bc::kLineMin, std::min((int)bc::kLineMax, (int)std::lround(px)));
}

}  // namespace

HbFile hb_load(const std::wstring& game_dir) {
    HbFile f;
    if (game_dir.empty()) return f;
    f.installed = file_exists_w(under(game_dir, kHbPluginRel));
    std::string text;
    if (read_settings(game_dir, text, &f.error, &f.exists) != ShowFile::Failed) { f.table = bc::parse(text); f.own_line = own_line_of(text); }
    return f;
}

HbSave hb_save(const std::wstring& game_dir, const bc::Table& t, unsigned long* error) {
    if (error) *error = 0;
    if (game_dir.empty() || !file_exists_w(under(game_dir, kHbPluginRel))) return HbSave::NotInstalled;
    std::string text;
    unsigned long e = 0;
    if (read_settings(game_dir, text, &e, nullptr) == ShowFile::Failed) { if (error) *error = e; return HbSave::Failed; }
    const std::string before = text;
    if (!bc::patch(text, t)) return HbSave::NotSettings;
    if (text == before) return HbSave::Ok;   // nothing to change (also: no file and every kind at its default: no file made)
    const std::wstring path = under(game_dir, kHbConfigRel);
    CreateDirectoryW(long_path_w(under(game_dir, L"reframework\\data")).c_str(), nullptr);
    CreateDirectoryW(long_path_w(under(game_dir, L"reframework\\data\\SF6_TrainingLab")).c_str(), nullptr);
    // the game may be reading the file at this very moment (it holds it for well under a millisecond): tried again a few times
    for (int i = 0;; ++i) {
        e = show_write_file(path, text);
        if (!e || i >= 5 || (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION)) break;
        Sleep(30);
    }
    if (e) { if (error) *error = e; return HbSave::Failed; }
    return HbSave::Ok;
}

void hb_rgb_to_hsv(uint32_t rgb, int& h, int& s, int& v) {
    const double r = ((rgb >> 16) & 0xFF) / 255.0, g = ((rgb >> 8) & 0xFF) / 255.0, b = (rgb & 0xFF) / 255.0;
    const double mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    double hue = 0;
    if (d > 0) {
        if (mx == r) hue = std::fmod((g - b) / d, 6.0);
        else if (mx == g) hue = (b - r) / d + 2.0;
        else hue = (r - g) / d + 4.0;
        hue *= 60.0;
        if (hue < 0) hue += 360.0;
    }
    h = (int)std::lround(hue) % 360;
    s = (int)std::lround(mx > 0 ? d / mx * 100.0 : 0.0);
    v = (int)std::lround(mx * 100.0);
}

uint32_t hb_hsv_to_rgb(int h, int s, int v) {
    h = ((h % 360) + 360) % 360;
    const double S = std::clamp(s, 0, 100) / 100.0, V = std::clamp(v, 0, 100) / 100.0;
    const double c = V * S, x = c * (1.0 - std::fabs(std::fmod(h / 60.0, 2.0) - 1.0)), m = V - c;
    double r = 0, g = 0, b = 0;
    switch (h / 60) {
        case 0: r = c; g = x; break;
        case 1: r = x; g = c; break;
        case 2: g = c; b = x; break;
        case 3: g = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
    }
    auto ch = [&](double f) { return (uint32_t)std::clamp((int)std::lround((f + m) * 255.0), 0, 255); };
    return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

int hb_alpha_to_percent(uint32_t alpha) { return (int)std::lround(std::min(alpha, 255u) * 100.0 / 255.0); }
uint32_t hb_percent_to_alpha(int percent) { return (uint32_t)std::lround(std::clamp(percent, 0, 100) * 255.0 / 100.0); }

int hb_line(const HbFile& f, int k) { return f.table.c[k].line ? (int)f.table.c[k].line : f.own_line; }
uint32_t hb_line_value(const HbFile& f, int px) {
    px = std::max((int)bc::kLineMin, std::min((int)bc::kLineMax, px));
    return px == f.own_line ? 0u : (uint32_t)px;
}

// "outline": the thickness the kind is drawn with; "own_outline": the display's own (a kind whose "outline" is that one and
// "default" true has none of its own in the file)
std::string hb_json(const HbFile& f) {
    std::string out = "{\"installed\":" + std::string(f.installed ? "true" : "false") + ",\"exists\":" + (f.exists ? "true" : "false") +
                      ",\"error\":" + std::to_string(f.error) + ",\"own_outline\":" + std::to_string(f.own_line) + ",\"colours\":{";
    for (int k = 0; k < bc::kCount; ++k) {
        char b[160];
        std::snprintf(b, sizeof b, "%s\"%s\":{\"rgb\":\"%06X\",\"alpha\":%u,\"outline\":%d,\"default\":%s}", k ? "," : "", bc::kKinds[k].name, f.table.c[k].rgb,
                      f.table.c[k].alpha, hb_line(f, k), f.table.is_default(k) ? "true" : "false");
        out += b;
    }
    return out + "}}";
}
