// SF6 Mod Suite updater: a package's version read from its main DLL's file, for a host that is not the game (the mod sorter, with the
// game closed). Nothing is loaded and nothing is run: the file's bytes are read as a PE image.
//
// Every package's main DLL exports sf6suite_package_version(), a function that returns a constant string (README, "The version each
// package reports"). The compiler writes it as `lea rax, [rip + d32]` / `ret`: the export's address gives the string's. Any other
// shape (no export: a DLL built before the updater; another compiler's code) reads as "": such a package is never offered an update,
// the rule of the in-game host for a DLL that reports nothing.
// Also what amd_ags_x64.dll is (below), read the same way: for the Manager's uninstall and for the swap of both hosts.
#pragma once

#include <string>

namespace sf6up {

// The image's bytes (a whole DLL file). Read as hostile: every offset is checked against the size.
std::string image_package_version(const std::string& image);
// The file at `dll` (64 MiB at most)
std::string file_package_version(const std::wstring& dll);

// ---- amd_ags_x64.dll: the Slots Loader's proxy, AMD's own library, or another program's ----
// The loader's proxy: an export of its own (SF6SlotsLoader_Build and the slots' exports, any release that has them), or, for the
// first releases, AGS's exports forwarded to amd_ags_x64_real with the loader's log name in its bytes. AMD's library: agsInitialize
// of its own, nothing forwarded. Anything else (another program's proxy, a file that is not a DLL, an unreadable file) is Other.
// One classifier for the Manager's uninstall (tools/sorter/uninstall.cpp) and the updater's swap (update_fs.cpp swap_in).
enum class AgsKind { Missing, Ours, Amd, Other };
// The image's bytes (a whole DLL file), read as hostile: Ours, Amd or Other
AgsKind image_ags_kind(const std::string& image);
// The file at `path` (64 MiB at most): Missing when there is none
AgsKind file_ags_kind(const std::wstring& path);
// The file at `path` is another program's proxy: a DLL (a PE image) that is neither the loader's proxy nor AMD's library
bool file_is_other_proxy(const std::wstring& path);

}  // namespace sf6up
