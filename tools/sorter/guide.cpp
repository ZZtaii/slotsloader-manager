// SF6 OVERDRIVE MANAGER -- the player's guide (guide.hpp): the pack in the exe's resources, one language parsed at a time.
#include "guide.hpp"

#include <windows.h>
#include <wincodec.h>

#include <algorithm>
#include <cstring>

#include "miniz.h"

namespace guide {
namespace {

// ---- the pack (guide_pack.py): "GPK1", count, entries {u16 name length, name, u32 offset, u32 stored, u32 raw}, the data ----
struct Entry { uint32_t off = 0, stored = 0, raw = 0; };
const uint8_t* g_pack = nullptr;
size_t g_pack_size = 0;
std::map<std::string, Entry> g_index;

bool open_pack() {
    if (g_pack) return true;
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(100), MAKEINTRESOURCEW(10));   // 10 = RT_RCDATA
    if (!r) return false;
    HGLOBAL h = LoadResource(nullptr, r);
    const DWORD n = SizeofResource(nullptr, r);
    const uint8_t* p = h ? static_cast<const uint8_t*>(LockResource(h)) : nullptr;
    if (!p || n < 8 || std::memcmp(p, "GPK1", 4) != 0) return false;
    uint32_t count;
    std::memcpy(&count, p + 4, 4);
    size_t at = 8;
    std::map<std::string, Entry> idx;
    for (uint32_t i = 0; i < count; ++i) {
        if (at + 2 > n) return false;
        uint16_t nl;
        std::memcpy(&nl, p + at, 2);
        at += 2;
        if (at + nl + 12 > n) return false;
        std::string name(reinterpret_cast<const char*>(p + at), nl);
        at += nl;
        Entry e;
        std::memcpy(&e.off, p + at, 4);
        std::memcpy(&e.stored, p + at + 4, 4);
        std::memcpy(&e.raw, p + at + 8, 4);
        at += 12;
        if (size_t(e.off) + e.stored > n) return false;
        idx[name] = e;
    }
    g_index = std::move(idx);
    g_pack = p;
    g_pack_size = n;
    return true;
}

bool entry_bytes(const std::string& name, std::vector<uint8_t>& out) {
    if (!open_pack()) return false;
    auto it = g_index.find(name);
    if (it == g_index.end()) return false;
    const Entry& e = it->second;
    if (e.stored == e.raw) {
        out.assign(g_pack + e.off, g_pack + e.off + e.stored);
        return true;
    }
    out.assign(e.raw, 0);
    mz_ulong n = e.raw;
    return mz_uncompress(out.data(), &n, g_pack + e.off, e.stored) == MZ_OK && n == e.raw;
}

// ---- a small JSON reader (the guide's files: objects, arrays, strings, numbers, true / false / null) ----
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    std::string s;
    bool b = false;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    const J* get(const char* k) const {
        for (auto& kv : o) if (kv.first == k) return &kv.second;
        return nullptr;
    }
    std::string str(const char* k) const { const J* j = get(k); return j && j->t == Str ? j->s : std::string(); }
};

struct Reader {
    const char* p; const char* e; bool bad = false;
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
    static void utf8(std::string& s, unsigned c) {
        if (c < 0x80) s += char(c);
        else if (c < 0x800) { s += char(0xC0 | (c >> 6)); s += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += char(0xE0 | (c >> 12)); s += char(0x80 | ((c >> 6) & 63)); s += char(0x80 | (c & 63)); }
        else { s += char(0xF0 | (c >> 18)); s += char(0x80 | ((c >> 12) & 63)); s += char(0x80 | ((c >> 6) & 63)); s += char(0x80 | (c & 63)); }
    }
    unsigned hex4() {
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            if (p >= e) { bad = true; return 0; }
            const char c = *p++;
            v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : (bad = true, 0));
        }
        return v;
    }
    std::string string() {
        std::string s;
        ++p;   // the opening quote
        while (p < e && *p != '"') {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= e) break;
            const char c = *p++;
            switch (c) {
                case 'n': s += '\n'; break;
                case 't': s += '\t'; break;
                case 'r': s += '\r'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case 'u': {
                    unsigned u = hex4();
                    if (u >= 0xD800 && u < 0xDC00 && p + 1 < e && p[0] == '\\' && p[1] == 'u') {
                        p += 2;
                        const unsigned lo = hex4();
                        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(s, u);
                    break;
                }
                default: s += c; break;
            }
        }
        if (p >= e) bad = true; else ++p;
        return s;
    }
    J value(int depth = 0) {
        J j;
        ws();
        if (p >= e || depth > 32) { bad = true; return j; }
        const char c = *p;
        if (c == '{') {
            j.t = J::Obj; ++p; ws();
            while (p < e && *p != '}' && !bad) {
                ws();
                if (p >= e || *p != '"') { bad = true; break; }
                std::string k = string();
                ws();
                if (p >= e || *p != ':') { bad = true; break; }
                ++p;
                j.o.emplace_back(std::move(k), value(depth + 1));
                ws();
                if (p < e && *p == ',') ++p;
            }
            if (p < e) ++p; else bad = true;
        } else if (c == '[') {
            j.t = J::Arr; ++p; ws();
            while (p < e && *p != ']' && !bad) {
                j.a.push_back(value(depth + 1));
                ws();
                if (p < e && *p == ',') ++p;
            }
            if (p < e) ++p; else bad = true;
        } else if (c == '"') {
            j.t = J::Str; j.s = string();
        } else if (!std::strncmp(p, "true", std::min<size_t>(4, e - p))) { j.t = J::Bool; j.b = true; p += 4; }
        else if (!std::strncmp(p, "false", std::min<size_t>(5, e - p))) { j.t = J::Bool; j.b = false; p += 5; }
        else if (!std::strncmp(p, "null", std::min<size_t>(4, e - p))) { p += 4; }
        else {
            j.t = J::Num;
            const char* b0 = p;
            while (p < e && (std::strchr("+-.eE0123456789", *p))) ++p;
            j.s.assign(b0, p);
            if (p == b0) { bad = true; ++p; }
        }
        return j;
    }
};

std::vector<std::string> strings(const J* j) {
    std::vector<std::string> v;
    if (j && j->t == J::Arr) for (const J& x : j->a) if (x.t == J::Str) v.push_back(x.s);
    return v;
}

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

}  // namespace

std::string Doc::word(const char* key) const {
    auto it = ui.find(key);
    return it == ui.end() ? std::string() : it->second;
}

bool load(const std::string& code, Doc& out) {
    std::vector<uint8_t> raw;
    if (!entry_bytes("lang/" + code, raw)) return false;
    Reader r{reinterpret_cast<const char*>(raw.data()), reinterpret_cast<const char*>(raw.data()) + raw.size()};
    const J root = r.value();
    if (r.bad || root.t != J::Obj) return false;
    Doc d;
    d.code = code;
    d.version = root.str("version");
    if (const J* ui = root.get("ui"))
        for (auto& kv : ui->o)
            if (kv.second.t == J::Str) d.ui[kv.first] = kv.second.s;
            else if (kv.second.t == J::Arr) { std::string all; for (auto& x : kv.second.a) { if (!all.empty()) all += "\n"; all += x.s; } d.ui[kv.first] = all; }
    const J* chs = root.get("chapters");
    if (!chs) return false;
    for (const J& cj : chs->a) {
        Chapter c;
        c.id = cj.str("id"); c.title = cj.str("title"); c.short_text = cj.str("short"); c.lang = cj.str("lang");
        const int ci = (int)d.chapters.size();
        if (const J* ps = cj.get("pages"))
            for (const J& pj : ps->a) {
                Page p;
                p.id = pj.str("id"); p.title = pj.str("title"); p.what = pj.str("what"); p.tip = pj.str("tip");
                if (const J* im = pj.get("img"))
                    for (const J& m : im->a) {
                        Picture pic;
                        pic.id = m.str("id"); pic.alt = m.str("alt");
                        const J* ok = m.get("ok");
                        pic.ok = !(ok && ok->t == J::Bool && !ok->b);
                        if (pic.ok) p.img.push_back(pic);
                    }
                p.path = strings(pj.get("path")); p.steps = strings(pj.get("steps")); p.see = strings(pj.get("see"));
                if (const J* rs = pj.get("rows"))
                    for (const J& rj : rs->a) if (rj.t == J::Arr && rj.a.size() >= 2) p.rows.emplace_back(rj.a[0].s, rj.a[1].s);
                p.chapter = ci;
                p.n = (int)c.pages.size() + 1;
                p.flat = (int)d.pages.size();
                d.page_by_id[p.id] = p.flat;
                c.pages.push_back(p.flat);
                d.pages.push_back(std::move(p));
            }
        d.chapter_by_id[c.id] = ci;
        d.chapters.push_back(std::move(c));
    }
    if (d.pages.empty()) return false;
    out = std::move(d);
    return true;
}

namespace {
std::map<std::string, PictureInfo>& infos() {
    static std::map<std::string, PictureInfo> m;
    static bool done = false;
    if (done) return m;
    done = true;
    std::vector<uint8_t> raw;
    if (!entry_bytes("imgs", raw)) return m;
    Reader r{reinterpret_cast<const char*>(raw.data()), reinterpret_cast<const char*>(raw.data()) + raw.size()};
    const J root = r.value();
    if (r.bad) return m;
    for (auto& kv : root.o)
        if (kv.second.t == J::Arr && kv.second.a.size() >= 4) {
            PictureInfo p;
            p.sha256 = kv.second.a[0].s;
            p.size = _atoi64(kv.second.a[1].s.c_str());
            p.w = atoi(kv.second.a[2].s.c_str());
            p.h = atoi(kv.second.a[3].s.c_str());
            m[kv.first] = p;
        }
    return m;
}
}  // namespace

bool picture_info(const std::string& id, PictureInfo& out) {
    auto& m = infos();
    auto it = m.find(id);
    if (it == m.end()) return false;
    out = it->second;
    return true;
}
std::vector<std::string> picture_ids() { std::vector<std::string> v; for (auto& kv : infos()) v.push_back(kv.first); return v; }
std::vector<std::string> picture_hashes() { std::vector<std::string> v; for (auto& kv : infos()) v.push_back(kv.second.sha256); return v; }

bool decode_picture(const std::string& jpg, int& w, int& h, std::vector<uint8_t>& bgra) {
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || !wic) return false;
    IWICStream* st = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* conv = nullptr;
    UINT uw = 0, uh = 0;
    bool ok = SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory(const_cast<BYTE*>(reinterpret_cast<const BYTE*>(jpg.data())), (DWORD)jpg.size())) &&
              SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr)) &&
              SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
              SUCCEEDED(conv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
              SUCCEEDED(conv->GetSize(&uw, &uh)) && uw > 0 && uh > 0 && uw <= 8192 && uh <= 8192;
    if (ok) {
        bgra.assign(size_t(uw) * uh * 4, 0);
        ok = SUCCEEDED(conv->CopyPixels(nullptr, uw * 4, (UINT)bgra.size(), bgra.data()));
        w = (int)uw;
        h = (int)uh;
    }
    if (conv) conv->Release();
    if (fr) fr->Release();
    if (dec) dec->Release();
    if (st) st->Release();
    wic->Release();
    return ok;
}

// ---- the marks ----
namespace {

const wchar_t* pad_name(const std::wstring& n, bool ps) {
    static const struct { const wchar_t* k; const wchar_t* ps; const wchar_t* xb; } t[] = {
        {L"A", L"\u2715", L"A"}, {L"B", L"\u25CB", L"B"}, {L"X", L"\u25A1", L"X"}, {L"Y", L"\u25B3", L"Y"},
        {L"LB", L"L1", L"LB"}, {L"RB", L"R1", L"RB"}, {L"LT", L"L2", L"LT"}, {L"RT", L"R2", L"RT"},
        {L"LS", L"L3", L"LS"}, {L"RS", L"R3", L"RS"}, {L"L3", L"L3", L"LS"}, {L"R3", L"R3", L"RS"},
        {L"Start", L"OPTIONS", L"\u2630"}, {L"View", L"TOUCHPAD", L"\u29C9"} };
    for (auto& e : t) if (n == e.k) return ps ? e.ps : e.xb;
    return nullptr;
}

struct Marks {
    const std::wstring& s;
    bool ps;
    Rich out;

    // s[b, e) with the marks of the enclosing ones (bold, link target)
    void run(size_t b, size_t e, bool bold, const std::string& link) {
        size_t i = b;
        auto lit = [&](size_t from, size_t to) {   // plain characters
            const size_t at = out.text.size();
            out.text.append(s, from, to - from);
            if (bold && to > from) out.spans.push_back({Mark::Bold, at, to - from, {}, true});
        };
        size_t plain_from = i;
        auto flush = [&](size_t upto) { if (upto > plain_from) lit(plain_from, upto); };
        auto starts = [&](size_t at, const wchar_t* w) { const size_t n = wcslen(w); return at + n <= e && s.compare(at, n, w) == 0; };
        while (i < e) {
            if (starts(i, L"[[")) {
                const size_t c = s.find(L"]]", i + 2);
                if (c != std::wstring::npos && c + 2 <= e) {
                    flush(i);
                    const size_t at = out.text.size();
                    out.text += L"\u2009";   // thin spaces: the box drawn behind has room
                    run(i + 2, c, bold, link);
                    out.text += L"\u2009";
                    out.spans.push_back({Mark::Term, at, out.text.size() - at, {}, bold});
                    i = plain_from = c + 2;
                    continue;
                }
            } else if (starts(i, L"{k:") || starts(i, L"{p:")) {
                const size_t c = s.find(L'}', i + 3);
                if (c != std::wstring::npos && c < e) {
                    flush(i);
                    std::wstring name = s.substr(i + 3, c - i - 3);
                    name.erase(0, name.find_first_not_of(L' '));
                    while (!name.empty() && name.back() == L' ') name.pop_back();
                    const bool pad = s[i + 1] == L'p';
                    const wchar_t* mapped = pad ? pad_name(name, ps) : nullptr;
                    const std::wstring shown = mapped ? mapped : name;
                    const size_t at = out.text.size();
                    out.text += L"\u2009" + shown + L"\u2009";   // thin spaces: the box drawn behind has room
                    out.spans.push_back({pad ? Mark::Pad : Mark::Key, at, out.text.size() - at, {}, bold});
                    i = plain_from = c + 1;
                    continue;
                }
            } else if (starts(i, L"**")) {
                const size_t c = s.find(L"**", i + 2);
                if (c != std::wstring::npos && c + 2 <= e) {
                    flush(i);
                    run(i + 2, c, true, link);
                    i = plain_from = c + 2;
                    continue;
                }
            } else if (s[i] == L'[') {
                // [text](#id) or [text](https://...): the closing bracket of the text, then the address
                int depth = 0;
                size_t c = std::wstring::npos;
                for (size_t k = i; k < e; ++k) {
                    if (s[k] == L'[') ++depth;
                    else if (s[k] == L']' && --depth == 0) { c = k; break; }
                }
                if (c != std::wstring::npos && c + 1 < e && s[c + 1] == L'(') {
                    const size_t close = s.find(L')', c + 2);
                    if (close != std::wstring::npos && close < e) {
                        const std::wstring url = s.substr(c + 2, close - c - 2);
                        if (!url.empty() && (url[0] == L'#' || url.compare(0, 8, L"https://") == 0) && url.find(L' ') == std::wstring::npos) {
                            flush(i);
                            int n = WideCharToMultiByte(CP_UTF8, 0, url.c_str(), (int)url.size(), nullptr, 0, nullptr, nullptr);
                            std::string u(n, '\0');
                            WideCharToMultiByte(CP_UTF8, 0, url.c_str(), (int)url.size(), u.data(), n, nullptr, nullptr);
                            const size_t at = out.text.size();
                            run(i + 1, c, bold, std::string());
                            out.spans.push_back({Mark::Link, at, out.text.size() - at, u, bold});
                            i = plain_from = close + 1;
                            continue;
                        }
                    }
                }
            }
            ++i;
        }
        flush(e);
    }
};

}  // namespace

Rich parse_marks(const std::string& utf8, bool ps) {
    const std::wstring w = wide(utf8);
    Marks m{w, ps, {}};
    m.run(0, w.size(), false, std::string());
    return std::move(m.out);
}

std::wstring plain_text(const std::string& utf8) { return parse_marks(utf8, true).text; }

}  // namespace guide
