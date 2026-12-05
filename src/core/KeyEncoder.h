#pragma once
// Bytes a terminal sends for keys (xterm conventions).
#include <string>

enum class TermKey {
    Up, Down, Right, Left, Home, End, PageUp, PageDown, Insert, Delete,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Escape, Tab, BackTab, Enter, Backspace,
};

// appCursor: DECCKM (application cursor keys, set by vim/less/...). alt: prefix ESC.
std::string encodeKey(TermKey key, bool appCursor, bool alt = false);

// A typed character with optional Ctrl/Alt (sticky modifiers from the key bar).
// Ctrl+letter -> 0x01..0x1A, Ctrl+Space/@/2 -> NUL, Ctrl+[ -> ESC, Ctrl+? -> DEL, ...
std::string encodeChar(char c, bool ctrl, bool alt);
