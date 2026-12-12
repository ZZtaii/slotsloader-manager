// SF6 Mod Suite updater: the release manifest's signature (update_sign.hpp).
#include "update_sign.hpp"

#include "../../common/third_party/monocypher/monocypher-ed25519.h"

#ifdef SF6UP_TEST_KEYS
#include "../tests/test_keys.hpp"
#endif
#include "manifest_keys.hpp"

namespace sf6up {

namespace {

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool all_zero(const unsigned char* p, size_t n) {
    unsigned char acc = 0;
    for (size_t i = 0; i < n; ++i) acc |= p[i];
    return acc == 0;
}

}  // namespace

KeySet release_keys() {
    return { keys::kRelease, sizeof keys::kRelease / sizeof keys::kRelease[0] };
}

KeySet trusted_keys() {
#ifdef SF6UP_TEST_KEYS
    return { test_keys::kTrusted, sizeof test_keys::kTrusted / sizeof test_keys::kTrusted[0] };
#else
    return release_keys();
#endif
}

bool test_keys_build() {
#ifdef SF6UP_TEST_KEYS
    return true;
#else
    return false;
#endif
}

bool parse_signature(const std::string& text, unsigned char out[64]) {
    std::string t = text;
    if (t.size() >= 2 && t.compare(t.size() - 2, 2, "\r\n") == 0) t.resize(t.size() - 2);
    else if (!t.empty() && t.back() == '\n') t.pop_back();
    if (t.size() != 128) return false;
    for (size_t i = 0; i < 64; ++i) {
        const int hi = hex_value(t[2 * i]), lo = hex_value(t[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (unsigned char)(hi << 4 | lo);
    }
    return true;
}

std::string hex_text(const unsigned char* p, size_t n) {
    static const char* hx = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        s += hx[p[i] >> 4];
        s += hx[p[i] & 15];
    }
    return s;
}

std::string signature_text(const unsigned char sig[64]) { return hex_text(sig, 64) + "\n"; }

bool signature_valid(const std::string& message, const std::string& sig_text, const KeySet& keys, std::string* which, std::string* why) {
    auto no = [&](const std::string& w) { if (why) *why = w; return false; };
    if (sig_text.size() > kSignatureMaxBytes) return no("manifest.json.sig: too large");
    unsigned char sig[64];
    if (!parse_signature(sig_text, sig)) return no("manifest.json.sig: not a signature (128 hex digits expected)");
    if (!keys.keys || keys.count == 0) return no("no key to check the signature with");
    for (size_t k = 0; k < keys.count; ++k) {
        const TrustedKey& key = keys.keys[k];
        if (all_zero(key.pub, sizeof key.pub)) continue;           // a key never filled in trusts nothing
        if (crypto_ed25519_check(sig, key.pub, reinterpret_cast<const uint8_t*>(message.data()), message.size()) == 0) {
            if (which) *which = key.name;
            return true;
        }
    }
    return no("manifest.json.sig: not a valid signature of this manifest by a trusted key");
}

bool verify_manifest(const std::string& text, const std::string& sig_text, SignedManifest* out, std::string* why, const KeySet& keys) {
    *out = SignedManifest();
    std::string which;
    if (!signature_valid(text, sig_text, keys, &which, why)) return false;
    out->text_ = text;
    out->key_ = which;
    out->verified_ = true;
    return true;
}

}  // namespace sf6up
