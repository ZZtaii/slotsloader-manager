// See costume_show.hpp.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <map>

#include "costume_show.hpp"
#include "../../common/costume_slots_ini.hpp"   // the file's format, shared with the loader (writes it) and the plugin (reads it)

namespace csi = costume_slots_ini;

namespace {

// A line of the text: [begin, end) without its line end, next the start of the following line
struct Line { size_t begin = 0, end = 0, next = 0; };

std::vector<Line> split_lines(const std::string& t) {
    std::vector<Line> v;
    size_t i = t.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;   // a BOM is no part of the first line
    while (i < t.size()) {
        const size_t nl = t.find('\n', i);
        Line l;
        l.begin = i;
        l.end = nl == std::string::npos ? t.size() : nl;
        l.next = nl == std::string::npos ? t.size() : nl + 1;
        if (l.end > l.begin && t[l.end - 1] == '\r') --l.end;
        v.push_back(l);
        i = l.next;
    }
    return v;
}

bool blank(char c) { return c == ' ' || c == '\t'; }

// [b, e) without the spaces and tabs at its ends
void trim_range(const std::string& t, size_t& b, size_t& e) {
    while (b < e && blank(t[b])) ++b;
    while (e > b && blank(t[e - 1])) --e;
}

std::string trimmed(const std::string& s) {
    size_t b = 0, e = s.size();
    trim_range(s, b, e);
    return s.substr(b, e - b);
}

std::string lower_ascii(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// What a line is
struct Parsed {
    enum Kind { Blank, Comment, Header, Key, Other } kind = Blank;
    std::string text;                  // Comment: its text; Header: the section's name; Key: the key (lower case)
    size_t vb = 0, ve = 0;             // Key: its value, trimmed (offsets in the whole text)
};

Parsed parse_line(const std::string& t, const Line& l) {
    Parsed p;
    size_t b = l.begin, e = l.end;
    trim_range(t, b, e);
    if (b == e) return p;
    if (t[b] == ';' || t[b] == '#') {
        p.kind = Parsed::Comment;
        p.text = trimmed(t.substr(b + 1, e - b - 1));
        return p;
    }
    if (t[b] == '[') {
        const size_t close = t.rfind(']', e - 1);
        if (close != std::string::npos && close > b) {   // "[ ]" names nothing: no section for the shared reader either (a line it ignores)
            p.text = trimmed(t.substr(b + 1, close - b - 1));
            p.kind = p.text.empty() ? Parsed::Other : Parsed::Header;
            return p;
        }
    }
    const size_t eq = t.find('=', b);
    if (eq == std::string::npos || eq >= e) { p.kind = Parsed::Other; return p; }
    p.kind = Parsed::Key;
    p.text = lower_ascii(trimmed(t.substr(b, eq - b)));
    p.vb = eq + 1;
    p.ve = e;
    trim_range(t, p.vb, p.ve);
    return p;
}

// ---- names, compared as Windows compares file names (any case), in UTF-16 ----

std::wstring wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring lower(const std::wstring& s) {
    if (s.empty()) return s;
    std::wstring o(s.size(), L'\0');
    const int n = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, s.c_str(), (int)s.size(), &o[0], (int)o.size(), nullptr, nullptr, 0);
    if (n <= 0) return s;
    o.resize(n);
    return o;
}

std::wstring wtrim(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t')) --e;
    return s.substr(b, e - b);
}

bool ends_with(const std::wstring& s, const std::wstring& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

std::wstring without_ext(const std::wstring& n) {   // lower case in, the mods' own kinds only
    for (const wchar_t* e : {L".zip", L".7z", L".rar", L".pak"})
        if (n.size() > wcslen(e) && ends_with(n, e)) return n.substr(0, n.size() - wcslen(e));
    return n;
}

// card: a card's name, want: a part of the section's source (both lower case)
bool same_name(const std::wstring& card, const std::wstring& want) {
    if (want.empty()) return false;
    if (card == want || without_ext(card) == without_ext(want)) return true;
    for (const wchar_t* dots : {L"...", L"…"}) {   // a name cut in the middle: its start and its end
        const size_t d = want.find(dots);
        if (d == std::wstring::npos) continue;
        const std::wstring head = wtrim(want.substr(0, d)), tail = wtrim(want.substr(d + wcslen(dots)));
        if (head.empty() && tail.empty()) return false;
        return card.size() >= head.size() + tail.size() && card.compare(0, head.size(), head) == 0 && ends_with(card, tail);
    }
    return false;
}

std::vector<std::wstring> path_parts(const std::string& s) {   // lower case, split at / and \, trimmed, no empty part
    std::vector<std::wstring> v;
    const std::wstring w = lower(wide(s));
    size_t k = 0;
    for (size_t i = 0; i <= w.size(); ++i) {
        if (i < w.size() && w[i] != L'/' && w[i] != L'\\') continue;
        const std::wstring p = wtrim(w.substr(k, i - k));
        if (!p.empty()) v.push_back(p);
        k = i + 1;
    }
    return v;
}

struct CardKey { std::wstring name; std::vector<std::wstring> path; };   // lower case; path: dir, then its folder

// parts[0], the category's folder, is never a mod's name: only the parts after it are looked for
int match_parts(const std::vector<std::wstring>& parts, const std::vector<CardKey>& cards) {
    for (int i = (int)parts.size() - 1; i >= 1; --i) {   // the last part first: the file; a deeper path names its mod higher up
        int best = -1, best_score = 0;
        for (int k = 0; k < (int)cards.size(); ++k) {
            if (!same_name(cards[k].name, parts[i])) continue;
            int score = 1;
            const auto& path = cards[k].path;
            for (int j = 0; j < i && j < (int)path.size(); ++j) {
                if (parts[i - 1 - j] != path[path.size() - 1 - j]) break;
                ++score;
            }
            if (score > best_score) { best = k; best_score = score; }
        }
        if (best >= 0) return best;
    }
    return -1;
}

std::wstring long_path(const std::wstring& p) {
    if (p.size() < 240 || p.compare(0, 4, L"\\\\?\\") == 0 || p.size() < 3 || p[1] != L':') return p;
    std::wstring o = L"\\\\?\\" + p;
    for (auto& c : o) if (c == L'/') c = L'\\';
    return o;
}

}  // namespace

std::vector<ShowEntry> show_parse(const std::string& text) {
    // the sections as the plugin reads them (csi::parse); the comment line above each [ ] line besides (the shared reader drops
    // comments): one per section, in the same order, when both count the same sections
    const csi::Parsed parsed = csi::parse(text);
    std::vector<std::string> above;
    std::string comment;
    for (const Line& l : split_lines(text)) {
        const Parsed p = parse_line(text, l);
        if (p.kind == Parsed::Comment) comment = p.text;
        else if (p.kind == Parsed::Header) {
            above.push_back(comment);
            comment.clear();
        } else if (p.kind != Parsed::Blank) comment.clear();   // a blank line between a comment and its section keeps the comment
    }
    if (above.size() != parsed.sections.size()) above.assign(parsed.sections.size(), std::string());
    std::vector<ShowEntry> out;
    std::map<std::string, size_t> index;   // lower-case key -> its entry (keys are read in any case, as the plugin does)
    for (size_t i = 0; i < parsed.sections.size(); ++i) {
        const csi::Section& s = parsed.sections[i];
        auto it = index.find(csi::lower(s.key));
        if (it == index.end()) {
            ShowEntry e;
            e.key = s.key;
            out.push_back(e);
            it = index.emplace(csi::lower(s.key), out.size() - 1).first;
        }
        ShowEntry& e = out[it->second];
        ++e.sections;
        if (e.source.empty()) e.source = above[i];
        if (!s.fighter.empty()) e.fighter = s.fighter;   // the later section's names (csi::Parsed::by_key: the last one)
        if (!s.outfit.empty()) e.outfit = s.outfit;
        if (s.has_show) e.shown = s.show;                // the last show= understood decides (csi::hidden_keys)
    }
    return out;
}

bool show_set(std::string& text, const std::string& key, bool shown) {
    const std::vector<Line> lines = split_lines(text);
    std::string file_eol;   // the file's own line end: the first one it has
    for (const Line& l : lines) if (l.next > l.end) { file_eol = text.substr(l.end, l.next - l.end); break; }
    if (file_eol.empty()) file_eol = "\r\n";
    struct Edit { size_t pos, len; std::string with; };
    std::vector<Edit> edits;
    const std::string want = shown ? "yes" : "no", lkey = csi::lower(csi::trim(key));
    bool found = false, in = false, has_show = false;
    const Line* anchor = nullptr;   // the section's last key line (its header when it has none)
    auto close = [&] {
        if (!in || has_show || shown || !anchor) return;
        if (anchor->next > anchor->end) edits.push_back({anchor->next, 0, "show=no" + text.substr(anchor->end, anchor->next - anchor->end)});
        else edits.push_back({text.size(), 0, file_eol + "show=no"});   // the file's last line, without a line end: none after
    };
    for (const Line& l : lines) {
        const Parsed p = parse_line(text, l);
        if (p.kind == Parsed::Header) {
            close();
            in = csi::lower(p.text) == lkey;
            has_show = false;
            anchor = in ? &l : nullptr;
            found = found || in;
            continue;
        }
        if (!in || p.kind == Parsed::Blank || p.kind == Parsed::Comment) continue;
        anchor = &l;
        if (p.kind != Parsed::Key || p.text != "show") continue;
        has_show = true;
        bool now = true;   // a value the plugin does not read (csi::parse_show) is written over too
        if (!csi::parse_show(text.substr(p.vb, p.ve - p.vb), now) || now != shown) edits.push_back({p.vb, p.ve - p.vb, want});
    }
    close();
    if (!found) return false;
    std::sort(edits.begin(), edits.end(), [](const Edit& x, const Edit& y) { return x.pos > y.pos; });
    for (const Edit& e : edits) text.replace(e.pos, e.len, e.with);
    return true;
}

std::vector<int> show_match(const std::vector<ShowEntry>& entries, const std::vector<ShowCard>& cards) {
    std::vector<CardKey> keys;
    keys.reserve(cards.size());
    for (const ShowCard& c : cards) {
        CardKey k;
        k.name = lower(c.name);
        k.path.push_back(lower(c.dir));
        if (!c.folder.empty()) k.path.push_back(lower(c.folder));
        keys.push_back(std::move(k));
    }
    std::vector<int> out;
    out.reserve(entries.size());
    for (const ShowEntry& e : entries) {
        // "Akuma / x.zip" or "Manon / x.rar (costume_mods_nsfw)" (csi::render): the category's folder first, then the fighter's
        // folder (the loader names the fighter by it) and the mod's own path there
        std::string src = e.source, dir = "costume_mods";
        const std::string tag = " (costume_mods_nsfw)";
        if (src.size() > tag.size() && lower_ascii(src.substr(src.size() - tag.size())) == tag) {
            src.erase(src.size() - tag.size());
            dir = "costume_mods_nsfw";
        }
        out.push_back(src.empty() ? -1 : match_parts(path_parts(dir + "/" + src), keys));
    }
    return out;
}

bool show_from_fluffy(const ShowEntry& e, std::string* name) {
    // "Mai / Fluffy Mod Manager/Mai suit.zip", with the NSFW tag when its name says so
    const size_t sl = e.source.find(" / ");
    if (sl == std::string::npos) return false;
    std::string src = e.source.substr(sl + 3);
    const std::string tag = " (costume_mods_nsfw)";
    if (src.size() > tag.size() && src.compare(src.size() - tag.size(), tag.size(), tag) == 0) src.erase(src.size() - tag.size());
    if (!csi::fluffy_source(src)) return false;
    if (name) *name = src.find('/') != std::string::npos ? src.substr(src.find('/') + 1) : src.rfind("natives", 0) == 0 ? std::string("natives") : src;
    return true;
}
bool show_replace_only(const std::string& settings) { return csi::replace_only(settings); }
std::string show_with_replace_only(const std::string& settings, bool on) { return csi::with_replace_only(settings, on); }

ShowFile show_read_file(const std::wstring& path, std::string& text, unsigned long* error) {
    text.clear();
    if (error) *error = 0;
    HANDLE h = CreateFileW(long_path(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return ShowFile::Missing;
        if (error) *error = e;
        return ShowFile::Failed;
    }
    char buf[16384];
    DWORD got = 0;
    bool ok = true;
    while ((ok = ReadFile(h, buf, sizeof buf, &got, nullptr) != 0) && got > 0) text.append(buf, got);
    const DWORD e = ok ? 0 : GetLastError();
    CloseHandle(h);
    if (!ok) {
        text.clear();
        if (error) *error = e;
        return ShowFile::Failed;
    }
    return ShowFile::Read;
}

unsigned long show_write_file(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = long_path(path + L".manager.tmp");
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD e = 0;
    size_t done = 0;
    while (done < text.size() && !e) {
        DWORD put = 0;
        const DWORD n = (DWORD)std::min<size_t>(text.size() - done, 1u << 20);
        if (!WriteFile(h, text.data() + done, n, &put, nullptr) || !put) e = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
        done += put;
    }
    if (!e && !FlushFileBuffers(h)) e = GetLastError();
    CloseHandle(h);
    if (!e && !MoveFileExW(tmp.c_str(), long_path(path).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) e = GetLastError();
    if (e) DeleteFileW(tmp.c_str());
    return e;
}
