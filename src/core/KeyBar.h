#pragma once
// The row of special keys under the terminal (like JuiceSSH): modifiers, cursor keys and
// the characters that are awkward to type on the T-Deck keyboard.
#include <stdint.h>
#include "KeyEncoder.h"

struct BarKey {
    enum Kind : uint8_t { Key, Text, Ctrl, Alt, Menu };
    const char* label;
    Kind kind;
    TermKey key;       // for Kind::Key
    const char* text;  // for Kind::Text
};

const BarKey* keyBarKeys();
int keyBarCount();
