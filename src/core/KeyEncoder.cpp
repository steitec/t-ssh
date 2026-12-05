#include "KeyEncoder.h"

std::string encodeKey(TermKey key, bool appCursor, bool alt) {
    std::string s;
    const char* csi = appCursor ? "\x1bO" : "\x1b[";
    switch (key) {
        case TermKey::Up: s = std::string(csi) + "A"; break;
        case TermKey::Down: s = std::string(csi) + "B"; break;
        case TermKey::Right: s = std::string(csi) + "C"; break;
        case TermKey::Left: s = std::string(csi) + "D"; break;
        case TermKey::Home: s = std::string(csi) + "H"; break;
        case TermKey::End: s = std::string(csi) + "F"; break;
        case TermKey::PageUp: s = "\x1b[5~"; break;
        case TermKey::PageDown: s = "\x1b[6~"; break;
        case TermKey::Insert: s = "\x1b[2~"; break;
        case TermKey::Delete: s = "\x1b[3~"; break;
        case TermKey::F1: s = "\x1bOP"; break;
        case TermKey::F2: s = "\x1bOQ"; break;
        case TermKey::F3: s = "\x1bOR"; break;
        case TermKey::F4: s = "\x1bOS"; break;
        case TermKey::F5: s = "\x1b[15~"; break;
        case TermKey::F6: s = "\x1b[17~"; break;
        case TermKey::F7: s = "\x1b[18~"; break;
        case TermKey::F8: s = "\x1b[19~"; break;
        case TermKey::F9: s = "\x1b[20~"; break;
        case TermKey::F10: s = "\x1b[21~"; break;
        case TermKey::F11: s = "\x1b[23~"; break;
        case TermKey::F12: s = "\x1b[24~"; break;
        case TermKey::Escape: s = "\x1b"; break;
        case TermKey::Tab: s = "\t"; break;
        case TermKey::BackTab: s = "\x1b[Z"; break;
        case TermKey::Enter: s = "\r"; break;
        case TermKey::Backspace: s = "\x7f"; break;
    }
    if (alt) s.insert(0, "\x1b");
    return s;
}

std::string encodeChar(char c, bool ctrl, bool alt) {
    char out = c;
    if (ctrl) {
        if (c >= 'a' && c <= 'z') out = static_cast<char>(c - 'a' + 1);
        else if (c >= '@' && c <= '_') out = static_cast<char>(c - '@');  // A-Z [ \ ] ^ _
        else if (c == ' ' || c == '2') out = 0;
        else if (c == '3') out = 0x1b;
        else if (c == '4') out = 0x1c;
        else if (c == '5') out = 0x1d;
        else if (c == '6') out = 0x1e;
        else if (c == '7' || c == '/' || c == '-') out = 0x1f;
        else if (c == '8' || c == '?') out = 0x7f;
    }
    std::string s(1, out);
    if (alt) s.insert(0, "\x1b");
    return s;
}
