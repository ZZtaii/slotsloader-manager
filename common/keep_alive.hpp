#pragma once
// keep_alive.hpp -- a game object never dies in the frame it was made in by our hand (core 0.9.90).
//
// The game's temporary objects live in 4 KB blocks, one current block per thread. A small object that leaves its thread (its
// reference count set) holds its block; when its last reference goes through the game's native release, object AND block are freed
// at once, although the block may still be the thread's current one: what the thread makes next is written into freed memory, and
// the game crashes there or, later, anywhere else (the crash reports of 12/2026: 5 on the Footsies Settings page; reproduced
// 23/12 at the title screen, C:\t\crash_repro). It happens as soon as a frame made more than one block of temporaries and
//   - a text does not keep the string it is given: the same words, or a text another thread is drawing (set_Message refuses), or
//   - a string or a small object is replaced or released in the frame that made it.
// The game's own code never sees it: its managed code releases through a queue emptied after the frame.
//
// So: keep(object) right after making it (one more reference, dropped by the core kFrames frames later), and every
// API::ManagedObject::release() goes through release_later() (reframework/API.hpp). Both are the Native Core's exports, looked up
// at run time; without a core that has them, keep() does nothing and the release is done at once, as before. Any thread.
#include <atomic>
#include <cstdint>

struct HINSTANCE__;
extern "C" __declspec(dllimport) HINSTANCE__* __stdcall GetModuleHandleA(const char*);
extern "C" __declspec(dllimport) __int64(__stdcall* __stdcall GetProcAddress(HINSTANCE__*, const char*))();

namespace sf6keep {
using Fn = int (*)(void*);
// Looked up until the core is loaded (REFramework loads the plugins one after the other), then once for all.
struct Entry {
    const char* name;
    std::atomic<Fn> fn{ nullptr };
    std::atomic<bool> known{ false };
    Fn get() {
        if (known.load(std::memory_order_acquire)) return fn.load(std::memory_order_relaxed);
        HINSTANCE__* h = GetModuleHandleA("sf6core_native.dll");
        if (!h) return nullptr;
        const Fn f = reinterpret_cast<Fn>(GetProcAddress(h, name));
        fn.store(f, std::memory_order_relaxed);
        known.store(true, std::memory_order_release);
        return f;
    }
};
inline Entry g_keep{ "sf6core_keep" };
inline Entry g_later{ "sf6core_release_later" };
// The object handed back, its life held past this frame. nullptr stays nullptr.
template <class T> T* keep(T* object) {
    if (object)
        if (const Fn fn = g_keep.get()) fn((void*)object);
    return object;
}
// true: the caller's reference is the core's now (released some frames later). false: the caller releases it itself.
inline bool release_later(void* object) {
    const Fn fn = object ? g_later.get() : nullptr;
    return fn && fn(object) != 0;
}
}  // namespace sf6keep
