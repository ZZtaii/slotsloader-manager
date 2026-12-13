// SF6 Mod Suite: the public keys of the release manifest's signature (manifest.json.sig, update_sign.hpp). One header for the
// updater (in game: the Native Core and the Slots Loader's plugin), SF6 OVERDRIVE MANAGER and tools/sign (sf6sign.exe verify).
//
// Two Ed25519 keys, a signature by either is accepted:
//   active   signs every release (packaging/sign_manifest.py); its private key: %USERPROFILE%\.sf6_admin\manifest_key_active.priv
//   standby  never used while the active one is safe: %USERPROFILE%\.sf6_admin\manifest_key_standby.priv
// Their private keys are never in the repository. Lose both and no update can ever be offered again to the players whose updater
// checks signatures (updater 11 on): back both .priv files up, apart from this PC (updater/README.md, Signing).
// Changing a key: the next release, signed by the other one, ships clients with a new pair here (updater/README.md).
#pragma once

#include "update_sign.hpp"

namespace sf6up::keys {

inline constexpr TrustedKey kRelease[] = {
    // cc6b11bf566bad4ca10edf2ff75324581bbb4c98e3a3c7d218b04ad4114f52a6
    { "active", { 0xcc, 0x6b, 0x11, 0xbf, 0x56, 0x6b, 0xad, 0x4c,
          0xa1, 0x0e, 0xdf, 0x2f, 0xf7, 0x53, 0x24, 0x58,
          0x1b, 0xbb, 0x4c, 0x98, 0xe3, 0xa3, 0xc7, 0xd2,
          0x18, 0xb0, 0x4a, 0xd4, 0x11, 0x4f, 0x52, 0xa6 } },
    // 18c35b11b49b093892983dd13369e9b4187331a4390893a1869be6716bb53e76
    { "standby", { 0x18, 0xc3, 0x5b, 0x11, 0xb4, 0x9b, 0x09, 0x38,
          0x92, 0x98, 0x3d, 0xd1, 0x33, 0x69, 0xe9, 0xb4,
          0x18, 0x73, 0x31, 0xa4, 0x39, 0x08, 0x93, 0xa1,
          0x86, 0x9b, 0xe6, 0x71, 0x6b, 0xb5, 0x3e, 0x76 } },
};

}  // namespace sf6up::keys
