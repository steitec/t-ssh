#include "KeyBar.h"

namespace {
#define K(label, k) {label, BarKey::Key, TermKey::k, nullptr}
#define T(label, s) {label, BarKey::Text, TermKey::Enter, s}
const BarKey kKeys[] = {
    K("Esc", Escape),
    {"Ctrl", BarKey::Ctrl, TermKey::Enter, nullptr},
    {"Alt", BarKey::Alt, TermKey::Enter, nullptr},
    K("Tab", Tab),
    K("\x7f" "Up", Up),  // labels with \x7f prefix are drawn as arrows by the renderer
    K("\x7f" "Dn", Down),
    K("\x7f" "Lt", Left),
    K("\x7f" "Rt", Right),
    T("|", "|"),
    T("~", "~"),
    T("/", "/"),
    T("\\", "\\"),
    T("-", "-"),
    T("_", "_"),
    T("`", "`"),
    T("{", "{"),
    T("}", "}"),
    T("[", "["),
    T("]", "]"),
    T("<", "<"),
    T(">", ">"),
    T("$", "$"),
    T("&", "&"),
    T(";", ";"),
    T("*", "*"),
    T("=", "="),
    T("%", "%"),
    T("^", "^"),
    K("Home", Home),
    K("End", End),
    K("PgUp", PageUp),
    K("PgDn", PageDown),
    K("Del", Delete),
    K("Ins", Insert),
    K("F1", F1), K("F2", F2), K("F3", F3), K("F4", F4), K("F5", F5), K("F6", F6),
    K("F7", F7), K("F8", F8), K("F9", F9), K("F10", F10), K("F11", F11), K("F12", F12),
    {"Menu", BarKey::Menu, TermKey::Enter, nullptr},
};
#undef K
#undef T
}  // namespace

const BarKey* keyBarKeys() { return kKeys; }
int keyBarCount() { return static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])); }
