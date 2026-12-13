// What the game shows for an extra outfit: its mod's label instead of "Outfit VII" (the loader's costume name message,
// fightercostumemessage.msg.21). Shared by the loader, which writes the message, and the plugin, which compares what a costume row
// shows. Pure (plugin/tests/names_test.cpp).
//
// A label comes from strangers' file names and modinfo.ini. The message format takes any valid UTF-8 (the loader's add_msg_entries
// refuses the whole file on anything else, so an invalid byte must never reach it), no NUL, no length limit in the format itself.
// Before it goes in: valid UTF-8 only; no control character (C0, DEL, C1), line or paragraph separator, or bidirectional control; no
// < or > (a game text would read them as message tags); no space at its ends; bounded. Nothing left: "", and the outfit keeps its
// "Outfit VII". Numbers, registry.json, outfits.json's "name" and variants.json's "slot" do not depend on this.
// A label taken from an archive's file name ("Majin Vegeta.rar") is shown without its extension (.rar, .zip, .7z). That came after
// paks were built with the extension in the name: a pak keeps the names it was built with until its next rebuild (nothing forces
// one), so a costume row is compared with both (outfit_display_matches).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

constexpr size_t kOutfitDisplayMaxBytes = 120;   // far beyond any row; a longer label ends in "..."

namespace outfit_display_detail {

// The extension of an archive at the end of a label (any case), "" when there is none or nothing would be left before it
inline size_t archive_extension(const std::string& s) {
    for (const char* ext : { ".rar", ".zip", ".7z" }) {
        size_t n = 0;
        while (ext[n]) ++n;
        if (s.size() <= n) continue;
        bool same = true;
        for (size_t k = 0; k < n && same; ++k) {
            char c = s[s.size() - n + k];
            if (c >= 'A' && c <= 'Z') c = char(c + 32);
            same = c == ext[k];
        }
        if (same) return n;
    }
    return 0;
}

inline std::string clean(const std::string& label, bool strip_extension) {
    std::string out;
    for (size_t i = 0; i < label.size();) {
        const unsigned char c = static_cast<unsigned char>(label[i]);
        const int n = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (!n || i + static_cast<size_t>(n) > label.size()) { ++i; continue; }   // a stray or cut byte: dropped
        uint32_t cp = n == 1 ? c : c & (0xFFu >> (n + 1));
        bool ok = true;
        for (int k = 1; k < n; ++k) {
            const unsigned char t = static_cast<unsigned char>(label[i + static_cast<size_t>(k)]);
            if ((t & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (t & 0x3Fu);
        }
        if (!ok) { ++i; continue; }
        const bool overlong = (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000);
        const bool invalid = (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF;
        const bool control = cp < 0x20 || (cp >= 0x7F && cp <= 0x9F);
        const bool layout = cp == 0x2028 || cp == 0x2029 || cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069);
        if (!overlong && !invalid && !control && !layout && cp != '<' && cp != '>') out.append(label, i, static_cast<size_t>(n));
        i += static_cast<size_t>(n);
    }
    size_t first = 0;
    while (first < out.size() && out[first] == ' ') ++first;
    out.erase(0, first);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (strip_extension) {
        if (const size_t n = archive_extension(out)) {
            out.resize(out.size() - n);
            while (!out.empty() && out.back() == ' ') out.pop_back();
        }
    }
    if (out.size() > kOutfitDisplayMaxBytes) {
        size_t cut = kOutfitDisplayMaxBytes - 3;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out.resize(cut);
        out += "...";
    }
    return out;
}

inline bool digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

inline bool alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// The version the uploader typed, between the mod's number and the upload time: "1", "1.0", "2.0.3", "v1.2", "1.1B", "S4" (11/12: C. Viper
// Battlesuit's "1.1B" kept the whole suffix); letters, digits and dots inside, at most 12
inline bool version_word(const std::string& s) {
    if (s.empty() || s.size() > 12 || s.front() == '.' || s.back() == '.' || s.find("..") != std::string::npos) return false;
    for (char c : s) if (!alnum(c) && c != '.') return false;
    return true;
}

// One part of a Nexus Mods version, its dots made '-': "1", "01", "1B", "3a", "v2", "main"; letters and digits, at most 8
inline bool version_part(const std::string& s) {
    if (s.empty() || s.size() > 8) return false;
    for (char c : s) if (!alnum(c)) return false;
    return true;
}

// "2026-09-07T05-41Z"
inline bool upload_time(const std::string& s) {
    static const char* const form = "dddd-dd-ddTdd-ddZ";
    if (s.size() != 17) return false;
    for (size_t k = 0; k < 17; ++k)
        if (form[k] == 'd' ? (s[k] < '0' || s[k] > '9') : s[k] != form[k]) return false;
    return true;
}

// "GsZX69dFm": letters and digits
inline bool upload_code(const std::string& s) {
    if (s.size() < 4 || s.size() > 16) return false;
    for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    return true;
}

// The name without a download site's suffix at its end, or itself
inline std::string without_download_suffix(const std::string& name) {
    auto trimmed = [](std::string s) {
        while (!s.empty() && (s.back() == ' ' || s.back() == '_' || s.back() == '-')) s.pop_back();
        return s;
    };
    // "<name> <mod number> <version> <upload time> <code>", spaces or '_' between them
    {
        std::string s = name, w[4];
        bool ok = true;
        for (int k = 3; k >= 0 && ok; --k) {
            const size_t at = s.find_last_of(" _");
            ok = at != std::string::npos;
            if (ok) { w[k] = s.substr(at + 1); s.resize(at); }
        }
        if (ok && digits(w[0]) && version_word(w[1]) && upload_time(w[2]) && upload_code(w[3]) && !trimmed(s).empty()) return trimmed(s);
    }
    // Nexus Mods: "<name>-<mod number>-<version, its dots as '-'>-<Unix time>": the version's parts may hold letters ("1-1B", "v2",
    // "1-0-3a", "main"). The words before the time are taken while they could be such parts; the mod's number is the last of them that is
    // a number of 3 digits or more (else the first number) with a version part after it: the words before it go back to the name
    // ("01outfit-2676-1-01-...": "01outfit"; "Spider-Man-1234-1-0-...": "Spider-Man"; "Gi-2024-3055-1-0-...": "Gi-2024")
    {
        const size_t t = name.find_last_of('-');
        const std::string time = t == std::string::npos ? std::string() : name.substr(t + 1);
        if (time.size() == 10 && digits(time)) {
            std::vector<size_t> at;                 // where each word taken starts ('-' before it), the nearest the time last
            size_t end = t;
            for (size_t d; end != std::string::npos && (d = name.find_last_of('-', end == 0 ? 0 : end - 1)) != std::string::npos && d < end;) {
                if (!version_part(name.substr(d + 1, end - d - 1))) break;
                at.insert(at.begin(), d);
                end = d;
            }
            auto word = [&](size_t k) { return name.substr(at[k] + 1, at[k + 1] - at[k] - 1); };   // (k + 1 < at.size())
            int id = -1;                            // the mod's number: index in `at`
            for (size_t k = at.size(); k-- > 1 && id < 0;) {
                const std::string w = word(k - 1);
                if (digits(w) && w.size() >= 3) id = static_cast<int>(k - 1);
            }
            for (size_t k = 0; k + 1 < at.size() && id < 0; ++k)
                if (digits(word(k))) id = static_cast<int>(k);
            if (id >= 0) {
                const std::string s = trimmed(name.substr(0, at[static_cast<size_t>(id)]));
                if (!s.empty() && !digits(s)) return s;   // (a number left: no name)
            }
        }
    }
    return name;
}

}  // namespace outfit_display_detail

inline std::string outfit_display_name(const std::string& label) { return outfit_display_detail::clean(label, true); }

// A label that starts with its archive's own name ("Yasmine Vee C2 3953 1.0 2026-09-07T05-41Z GsZX69dFm.zip", "Jamie Wulong-2331-
// 1-0-1734713414.rar - Body"), without that name's extension and the download site's suffix before it: the mod's number, its version,
// the upload time and a code, or Nexus Mods' number, version and Unix time. What follows the name stays; no such suffix: the label as
// it is. The loader shows it only for a label taken from the archive's name: a name the mod's author gave (modinfo.ini) stays as written.
inline std::string outfit_display_tidy(const std::string& label) {
    size_t end = std::string::npos, ext = 0;   // the first archive extension followed by the end or a space
    for (size_t k = 0; k < label.size() && end == std::string::npos; ++k) {
        if (label[k] != '.') continue;
        const size_t stop = label.find(' ', k);
        const std::string head = label.substr(0, stop == std::string::npos ? label.size() : stop);
        if (const size_t n = outfit_display_detail::archive_extension(head); n && head.size() - n == k) { end = head.size(); ext = n; }
    }
    if (end == std::string::npos) return outfit_display_detail::without_download_suffix(label);
    const std::string name = label.substr(0, end - ext);
    const std::string tidy = outfit_display_detail::without_download_suffix(name);
    return tidy == name ? label : tidy + label.substr(end);
}

// What a costume row shows for this label: the name of today, or the one a pak built before it was there shows (the extension kept, or
// the download site's suffix kept: before 11/12)
inline bool outfit_display_matches(const std::string& label, const std::string& row) {
    if (row.empty()) return false;
    return outfit_display_name(label) == row || outfit_display_detail::clean(label, false) == row
        || outfit_display_name(outfit_display_tidy(label)) == row;
}
