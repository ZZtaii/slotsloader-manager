// A method's native code that is a stub the game shares between many methods (identical code folding): the body of every empty
// method or every `bool X() { return true; }` of the game is one function. Hooking it hooks all of them, on every thread that runs
// any of them: app.UIFlowCommon.ObjectParam.BeforeShowObject (`mov al, 1; ret`, 02/12: the hook ran on every object, every frame);
// app.UIFlowCharacterDetailSetting.Wait.OnUpdate (`ret 0` at StreetFighter6.exe+0x1014f80, also the body of ~50 application
// entries such as SetupSound / StartSound / UpdateWidget: 12/12, a boot crash ~1 start in 10, a thread of the game entered
// REFramework's wrapper of it while the hook was being installed and called a null address). Such a method is never hooked.
// Header-only, no dependency: the plugin (rto_select.cpp, popup_preview.cpp) and the Profile Mod (zen_breath_logic.hpp).
#pragma once
#include <cstdint>

namespace shared_stub {

// b: the method's first code bytes (at least 6 readable: a function is followed by its padding or the next one)
inline bool is_shared_stub(const uint8_t* b) {
    if (!b) return false;
    if (b[0] == 0xC3) return true;                                                      // ret
    if (b[0] == 0xC2) return true;                                                      // ret imm16 (`ret 0`)
    if (b[0] == 0xB0 && (b[2] == 0xC3 || b[2] == 0xC2)) return true;                    // mov al, imm8; ret
    if ((b[0] == 0x32 || b[0] == 0x33) && (b[2] == 0xC3 || b[2] == 0xC2)) return true;  // xor al/eax, al/eax; ret
    if (b[0] == 0xB8 && (b[5] == 0xC3 || b[5] == 0xC2)) return true;                    // mov eax, imm32; ret
    if (b[0] == 0x0F && b[1] == 0x57 && b[2] == 0xC0 && (b[3] == 0xC3 || b[3] == 0xC2)) return true;   // xorps xmm0, xmm0; ret
    return false;
}

}  // namespace shared_stub
