// SF6 OVERDRIVE MANAGER -- the letter shortcuts are bound to the PHYSICAL key (its scan code), and the key hints show the label that key has on
// the player's keyboard layout of the moment. On a US keyboard the shortcut "F" is the key labelled F; on a French AZERTY keyboard the key at the
// Q position is labelled A, and the hint bar says A for the action bound to the US "Q" position.
// keylabel.cpp. The key positions are named by the US letter that sits there (the names of the code: 'Q' 'E' 'F' ...), never by the layout's.
#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace keylabel {

// A WM_KEYDOWN's key as the position it is at: a letter key of the keyboard (any layout) comes back as the US letter of that position
// ('A'..'Z'); every other key keeps its virtual key. alt_or_ctrl: Ctrl / Alt held: the key keeps the layout's own meaning (Ctrl+V, Ctrl+Z
// are the character's shortcuts in Windows).
WPARAM physical(WPARAM vk, LPARAM lparam, bool alt_or_ctrl);

// What the key at the position of the US letter `us_letter` is labelled on `layout` (null: the layout of the UI thread, or the test layout
// set below). Capital letters for letters; a key that is not a letter shows its own sign (AZERTY's M position is ","). Never empty.
std::wstring label(wchar_t us_letter, HKL layout = nullptr);

// The same from a scan code (the self-test's input)
std::wstring label_of_scan(unsigned scan, HKL layout);

// A key hint's text: a single capital letter A..Z is a position name and is replaced by its label; anything else ("Esc", "Enter", arrows) as it is
std::wstring hint_text(const std::wstring& key);

// Tests: draw the hints as that layout (a KLID like "0000040C"), without activating it (LoadKeyboardLayoutW without KLF_ACTIVATE). Returns false when the layout cannot be loaded.
bool set_test_layout(const std::wstring& klid);
// The UI thread's layout changed (WM_INPUTLANGCHANGE): the next label asks again
void layout_changed();

// --key-selftest: the scan code -> label mapping on the US (00000409) and the French AZERTY (0000040C) layouts, and the position -> letter
// table; `say` gets one line per check. Returns the number of failures (a layout that is not installed on this PC is a failure too).
int selftest(const std::function<void(const std::string&)>& say);

}  // namespace keylabel
