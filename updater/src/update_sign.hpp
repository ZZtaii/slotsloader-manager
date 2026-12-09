// SF6 Mod Suite updater: the release manifest's signature. manifest.json.sig, an asset of the same release as manifest.json, is a
// detached Ed25519 signature (RFC 8032, SHA-512: Monocypher's optional monocypher-ed25519, common/third_party/monocypher) of the
// manifest's exact bytes, written by tools/sign (sf6sign.exe) with the owner's private key when the release is assembled
// (packaging/sign_manifest.py). The updater (in game) and SF6 OVERDRIVE MANAGER check it before reading anything of the manifest:
// no .sig, a .sig that is not 128 hex digits, a signature of other bytes or by a key that is not compiled in = no manifest
// (nothing offered, a log line). The keys: manifest_keys.hpp, two (active, standby): a signature by either is accepted.
//
// No other code of the updater, no file and no network call is needed here: tools/sign compiles this file alone with Monocypher.
#pragma once

#include <cstddef>
#include <string>

namespace sf6up {

constexpr const char* kSignatureAsset = "manifest.json.sig";   // beside manifest.json on the same release
constexpr size_t kSignatureMaxBytes = 256;                      // 128 hex digits and a line end; more is refused

struct TrustedKey {
    const char* name;                // "active", "standby" (log lines)
    unsigned char pub[32];           // an Ed25519 public key
};
struct KeySet {
    const TrustedKey* keys = nullptr;
    size_t count = 0;
};
// The release keys (manifest_keys.hpp), whatever the build
KeySet release_keys();
// The keys every check uses: release_keys(); in a test binary (built with SF6UP_TEST_KEYS: updater/tests, the Manager's test build),
// the test keys of updater/tests/test_keys.hpp only, never the release keys.
KeySet trusted_keys();
bool test_keys_build();

// A .sig's text: 128 hex digits (either case), then nothing or one line end ("\n", "\r\n"). false for anything else.
bool parse_signature(const std::string& text, unsigned char out[64]);
// The text a .sig holds: 128 lower case hex digits and "\n"
std::string signature_text(const unsigned char sig[64]);
std::string hex_text(const unsigned char* p, size_t n);
// True when `sig_text` is a valid signature of exactly `message` by one of `keys` (which: that key's name). why: the reason when not.
bool signature_valid(const std::string& message, const std::string& sig_text, const KeySet& keys, std::string* which, std::string* why);

// A manifest's text whose signature was checked. Only verify_manifest makes a verified one: what is read from it (run_check's plan,
// the Manager's plans) carries `verified`, and every install refuses a plan without it.
class SignedManifest;
// `text` (the manifest's bytes, as fetched) and its .sig: *out verified, or left empty and false (why: the reason)
bool verify_manifest(const std::string& text, const std::string& sig_text, SignedManifest* out, std::string* why,
                     const KeySet& keys = trusted_keys());
class SignedManifest {
public:
    const std::string& text() const { return text_; }
    bool verified() const { return verified_; }
    const std::string& key() const { return key_; }    // the key that signed it ("active", "standby")
private:
    friend bool verify_manifest(const std::string& text, const std::string& sig_text, SignedManifest* out, std::string* why,
                                const KeySet& keys);
    std::string text_, key_;
    bool verified_ = false;
};

}  // namespace sf6up
