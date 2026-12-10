// sf6sign.exe -- the release manifest's signature (updater/src/update_sign.hpp): Ed25519 (RFC 8032, SHA-512), Monocypher's
// monocypher-ed25519 (common/third_party/monocypher), the same code the updater and SF6 OVERDRIVE MANAGER check with. Not shipped.
//
//   sf6sign.exe keygen <private-file> <public-file>
//       A new key pair from Windows' random generator (BCryptGenRandom, the system's preferred one). Refused when either file is
//       there (never overwritten). The private file (the 32-byte seed, 64 hex digits) is made readable by the current user only
//       (an explicit, protected ACL); the public file holds the public key in 64 hex digits. Prints the public key and its C bytes
//       for updater/src/manifest_keys.hpp, never the private one.
//   sf6sign.exe sign <private-file> <file>
//       <file>.sig: the signature of <file>'s exact bytes (128 hex digits and a line end), checked at once with the public key. Says
//       which key of manifest_keys.hpp it is; a key that is none of them is said too (the clients would refuse the signature).
//   sf6sign.exe verify <file> <sig-file>
//       Checked against the release keys compiled in (manifest_keys.hpp), as the players' updater checks it.
//   Exit 0: done / valid; 1: anything else.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <sddl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../common/third_party/monocypher/monocypher-ed25519.h"
#include "../../updater/src/update_sign.hpp"

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")

using namespace sf6up;

namespace {

std::wstring widen(const char* s) {
    const int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    std::wstring w(n > 0 ? (size_t)n : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_ACP, 0, s, -1, w.data(), n);
    w.resize(wcslen(w.c_str()));
    return w;
}

void say(const std::string& s) { std::printf("%s\n", s.c_str()); std::fflush(stdout); }

bool read_all(const std::wstring& path, std::string* out, size_t max_bytes) {
    out->clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart >= 0 && (uint64_t)sz.QuadPart <= max_bytes;
    if (ok) {
        out->resize((size_t)sz.QuadPart);
        size_t at = 0;
        while (ok && at < out->size()) {
            DWORD got = 0;
            ok = ReadFile(h, out->data() + at, (DWORD)std::min<size_t>(out->size() - at, 1u << 20), &got, nullptr) && got > 0;
            at += got;
        }
    }
    CloseHandle(h);
    if (!ok) out->clear();
    return ok;
}

bool write_handle(HANDLE h, const std::string& data) {
    DWORD put = 0;
    const bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &put, nullptr) && put == data.size() && FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
}

// A file made new (never over one that is there), readable and writable by the current user only (protected: nothing inherited)
HANDLE create_private(const std::wstring& path) {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return INVALID_HANDLE_VALUE;
    DWORD n = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &n);
    std::string buf(n, '\0');
    LPWSTR sid = nullptr;
    const bool got = n && GetTokenInformation(tok, TokenUser, buf.data(), n, &n) &&
                     ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sid);
    CloseHandle(tok);
    if (!got) return INVALID_HANDLE_VALUE;
    const std::wstring sddl = L"D:P(A;;FA;;;" + std::wstring(sid) + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{ sizeof sa, sd, FALSE };
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, &sa, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    LocalFree(sd);
    return h;
}

bool parse_hex32(const std::string& text, unsigned char out[32]) {
    std::string t = text;
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back();
    if (t.size() != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        const int hi = v(t[2 * i]), lo = v(t[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (unsigned char)(hi << 4 | lo);
    }
    return true;
}

// The release key a public key is ("" when none)
std::string release_name(const unsigned char pub[32]) {
    const KeySet ks = release_keys();
    for (size_t k = 0; k < ks.count; ++k)
        if (std::memcmp(ks.keys[k].pub, pub, 32) == 0) return ks.keys[k].name;
    return "";
}

std::string c_bytes(const unsigned char pub[32]) {
    std::string s;
    char b[8];
    for (int i = 0; i < 32; ++i) {
        std::snprintf(b, sizeof b, "0x%02x", pub[i]);
        s += (i ? ", " : "") + std::string(b);
    }
    return s;
}

int keygen(const std::wstring& priv, const std::wstring& pub_path) {
    if (GetFileAttributesW(priv.c_str()) != INVALID_FILE_ATTRIBUTES || GetFileAttributesW(pub_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        say("refused: a key file is already there (never overwritten)");
        return 1;
    }
    unsigned char seed[32], keep[32], secret[64], pub[32];
    if (BCryptGenRandom(nullptr, seed, sizeof seed, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) { say("no random bytes from Windows"); return 1; }
    std::memcpy(keep, seed, sizeof seed);
    crypto_ed25519_key_pair(secret, pub, seed);             // wipes seed
    std::string priv_text = hex_text(keep, 32) + "\n";
    crypto_wipe(keep, sizeof keep);
    crypto_wipe(secret, sizeof secret);
    HANDLE h = create_private(priv);
    if (h == INVALID_HANDLE_VALUE) { crypto_wipe(priv_text.data(), priv_text.size()); say("the private file cannot be made (error " + std::to_string(GetLastError()) + ")"); return 1; }
    const bool ok = write_handle(h, priv_text);
    crypto_wipe(priv_text.data(), priv_text.size());
    if (!ok) { DeleteFileW(priv.c_str()); say("the private file cannot be written"); return 1; }
    HANDLE p = CreateFileW(pub_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (p == INVALID_HANDLE_VALUE || !write_handle(p, hex_text(pub, 32) + "\n")) {
        DeleteFileW(priv.c_str());                           // made just now by this run: nothing of it kept
        say("the public file cannot be written: nothing kept");
        return 1;
    }
    say("key pair made; private file readable by this Windows user only");
    say("public key: " + hex_text(pub, 32));
    say("C bytes:    { " + c_bytes(pub) + " }");
    return 0;
}

int sign(const std::wstring& priv, const std::wstring& file) {
    std::string priv_text, msg;
    unsigned char seed[32], secret[64], pub[32], sig[64];
    if (!read_all(priv, &priv_text, 256)) { say("the private file cannot be read"); return 1; }
    const bool parsed = parse_hex32(priv_text, seed);
    crypto_wipe(priv_text.data(), priv_text.size());
    if (!parsed) { say("the private file is not a key (64 hex digits)"); return 1; }
    if (!read_all(file, &msg, 64u << 20)) { crypto_wipe(seed, sizeof seed); say("the file to sign cannot be read"); return 1; }
    crypto_ed25519_key_pair(secret, pub, seed);             // wipes seed
    crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(msg.data()), msg.size());
    crypto_wipe(secret, sizeof secret);
    if (crypto_ed25519_check(sig, pub, reinterpret_cast<const uint8_t*>(msg.data()), msg.size()) != 0) { say("the signature does not check: not written"); return 1; }
    const std::wstring out = file + L".sig", tmp = out + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE || !write_handle(h, signature_text(sig)) || !MoveFileExW(tmp.c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        say("the .sig cannot be written");
        return 1;
    }
    const std::string name = release_name(pub);
    say("signed: " + std::to_string(msg.size()) + " bytes, key " + hex_text(pub, 32).substr(0, 16) + "... (" +
        (name.empty() ? std::string("NOT a release key of manifest_keys.hpp: the players' updater refuses this signature") : "the " + name + " release key") + ")");
    return 0;
}

int verify(const std::wstring& file, const std::wstring& sig_file) {
    std::string msg, sig;
    if (!read_all(file, &msg, 64u << 20)) { say("NOT valid: the file cannot be read"); return 1; }
    if (!read_all(sig_file, &sig, kSignatureMaxBytes)) { say("NOT valid: the .sig cannot be read (or is over " + std::to_string(kSignatureMaxBytes) + " bytes)"); return 1; }
    std::string which, why;
    if (!signature_valid(msg, sig, release_keys(), &which, &why)) { say("NOT valid: " + why); return 1; }
    say("valid: " + std::to_string(msg.size()) + " bytes signed by the " + which + " release key");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && !std::strcmp(argv[1], "keygen")) return keygen(widen(argv[2]), widen(argv[3]));
    if (argc == 4 && !std::strcmp(argv[1], "sign")) return sign(widen(argv[2]), widen(argv[3]));
    if (argc == 4 && !std::strcmp(argv[1], "verify")) return verify(widen(argv[2]), widen(argv[3]));
    say("usage: sf6sign.exe keygen <private-file> <public-file> | sign <private-file> <file> | verify <file> <sig-file>");
    return 1;
}
