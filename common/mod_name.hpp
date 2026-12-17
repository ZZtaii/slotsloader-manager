#pragma once
// The name a player knows a mod by, from its archive's or folder's file name (UTF-8), as the Manager shows it
// (tools/sorter/mod_remove.cpp mod_clean_name, same rules, wide strings there): no archive extension, no download tail
// ("<name> <mod id> <version> <date>T<time>Z <code>"; Nexus Mods' "-<id>-<ver>-<time>").
// "M.Bison Norio Wakamoto Final-1844-3-0-1723032601.rar" -> "M.Bison Norio Wakamoto Final".
// costumes/loader/loader_core.cpp mod_display_name is the same function (a copy to move here when that DLL is rebuilt).
#include <cstring>
#include <string>
#include <vector>

inline std::string mod_display_name(const std::string& file_name) {
    std::string s = file_name;
    for (const char* e : { ".user.2", ".zip", ".7z", ".rar", ".pak" }) {
        const size_t k = strlen(e);
        if (s.size() > k && _stricmp(s.c_str() + s.size() - k, e) == 0) { s.resize(s.size() - k); break; }
    }
    {
        std::vector<std::string> w;
        for (size_t k = 0; k <= s.size();) {
            const size_t e = s.find(' ', k);
            w.push_back(s.substr(k, e == std::string::npos ? std::string::npos : e - k));
            if (e == std::string::npos) break;
            k = e + 1;
        }
        auto dig = [](char ch) { return ch >= '0' && ch <= '9'; };
        auto digits = [&](const std::string& x) { if (x.empty()) return false; for (char ch : x) if (!dig(ch)) return false; return true; };
        for (size_t t = 3; t < w.size(); ++t) {
            const std::string& d = w[t];
            const bool iso = d.size() >= 12 && dig(d[0]) && dig(d[3]) && d[4] == '-' && d.find('T') != std::string::npos && d.back() == 'Z';
            if (iso && digits(w[t - 1]) && digits(w[t - 2])) {
                std::string r;
                for (size_t k = 0; k + 2 < t; ++k) r += (k ? " " : "") + w[k];
                if (!r.empty()) s = r;
                break;
            }
        }
    }
    size_t end = s.size(), groups = 0, last_len = 0;
    for (;;) {
        size_t d = end;
        while (d > 0 && s[d - 1] >= '0' && s[d - 1] <= '9') --d;
        if (d == end || d == 0 || s[d - 1] != '-') break;
        if (!groups) last_len = end - d;
        ++groups;
        end = d - 1;
    }
    if (groups >= 2 && (last_len >= 9 || groups >= 3) && end > 0) s.resize(end);
    while (!s.empty() && (s.back() == ' ' || s.back() == '-' || s.back() == '_')) s.pop_back();
    return s.empty() ? file_name : s;
}
