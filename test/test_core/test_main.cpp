// Host tests of the hardware-free logic: pio test -e native
#include <stdio.h>
#include <unity.h>

#include "HostList.h"
#include "KeyEncoder.h"
#include "Terminal.h"

void setUp() {}
void tearDown() {}

// --- terminal -----------------------------------------------------------------------------

void test_plain_text_and_newline() {
    Terminal t(20, 5);
    t.write("hello\r\nworld");
    TEST_ASSERT_EQUAL_STRING("hello", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("world", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL(5, t.cursorX());
    TEST_ASSERT_EQUAL(1, t.cursorY());
}

void test_deferred_wrap() {
    Terminal t(5, 3);
    t.write("abcde");
    TEST_ASSERT_EQUAL(4, t.cursorX());
    TEST_ASSERT_EQUAL(0, t.cursorY());
    t.write("\r\nx");  // exactly full line + CRLF must not leave an empty line
    TEST_ASSERT_EQUAL_STRING("abcde", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("x", t.rowText(1).c_str());
    t.write("\r\n12345678");  // wraps on row 2 and scrolls one line
    TEST_ASSERT_EQUAL_STRING("x", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("12345", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL_STRING("678", t.rowText(2).c_str());
}

void test_wrap_scrolls_into_history() {
    Terminal t(5, 3, 10);
    t.write("1\r\n2\r\n3\r\n4");
    TEST_ASSERT_EQUAL_STRING("2", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("4", t.rowText(2).c_str());
    TEST_ASSERT_EQUAL(1, t.historySize());
    t.scrollView(5);
    TEST_ASSERT_EQUAL(1, t.viewOffset());
    TEST_ASSERT_EQUAL('1', t.viewRow(0)[0].ch);
    t.scrollToBottom();
    TEST_ASSERT_EQUAL('2', t.viewRow(0)[0].ch);
}

void test_cursor_movement_and_erase() {
    Terminal t(10, 4);
    t.write("abcdefghij\r\n0123456789");
    t.write("\x1b[1;3H");  // row 1, col 3
    TEST_ASSERT_EQUAL(2, t.cursorX());
    TEST_ASSERT_EQUAL(0, t.cursorY());
    t.write("\x1b[K");
    TEST_ASSERT_EQUAL_STRING("ab", t.rowText(0).c_str());
    t.write("\x1b[2;5H\x1b[1K");
    TEST_ASSERT_EQUAL_STRING("     56789", t.rowText(1).c_str());
    t.write("\x1b[2J");
    TEST_ASSERT_EQUAL_STRING("", t.rowText(1).c_str());
}

void test_insert_delete_chars() {
    Terminal t(10, 2);
    t.write("abcdef\x1b[1;3H\x1b[2@");
    TEST_ASSERT_EQUAL_STRING("ab  cdef", t.rowText(0).c_str());
    t.write("\x1b[3P");
    TEST_ASSERT_EQUAL_STRING("abdef", t.rowText(0).c_str());
}

void test_scroll_region() {
    Terminal t(5, 5, 10);
    t.write("a\r\nb\r\nc\r\nd\r\ne");
    t.write("\x1b[2;4r");   // region rows 2..4
    t.write("\x1b[4;1H\n"); // LF at bottom of region scrolls only the region
    TEST_ASSERT_EQUAL_STRING("a", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("c", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL_STRING("d", t.rowText(2).c_str());
    TEST_ASSERT_EQUAL_STRING("", t.rowText(3).c_str());
    TEST_ASSERT_EQUAL_STRING("e", t.rowText(4).c_str());
    TEST_ASSERT_EQUAL(0, t.historySize());
    t.write("\x1b[2;1H\x1bM");  // reverse index at top of region
    TEST_ASSERT_EQUAL_STRING("", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL_STRING("c", t.rowText(2).c_str());
}

void test_insert_delete_lines() {
    Terminal t(5, 4);
    t.write("1\r\n2\r\n3\r\n4\x1b[2;1H\x1b[L");
    TEST_ASSERT_EQUAL_STRING("1", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL_STRING("2", t.rowText(2).c_str());
    TEST_ASSERT_EQUAL_STRING("3", t.rowText(3).c_str());
    t.write("\x1b[M\x1b[M");
    TEST_ASSERT_EQUAL_STRING("3", t.rowText(1).c_str());
    TEST_ASSERT_EQUAL(0, t.historySize());
}

void test_sgr_colors() {
    Terminal t(10, 2);
    t.write("\x1b[1;31;44mA\x1b[0mB\x1b[38;5;200mC\x1b[38;2;255;0;0mD\x1b[7;92mE");
    const Cell* r = t.screenRow(0);
    TEST_ASSERT_EQUAL(1, r[0].fg);
    TEST_ASSERT_EQUAL(4, r[0].bg);
    TEST_ASSERT_TRUE(r[0].attr & kAttrBold);
    TEST_ASSERT_EQUAL(kDefaultFg, r[1].fg);
    TEST_ASSERT_EQUAL(0, r[1].attr);
    TEST_ASSERT_EQUAL(200, r[2].fg);
    TEST_ASSERT_EQUAL(196, r[3].fg);  // pure red in the cube
    TEST_ASSERT_EQUAL(10, r[4].fg);
    TEST_ASSERT_TRUE(r[4].attr & kAttrReverse);
}

void test_utf8_and_box_drawing() {
    Terminal t(10, 2);
    t.write("\xc3\xa4\xe2\x94\x8c\xe2\x94\x80x");  // ä ┌ ─ x
    const Cell* r = t.screenRow(0);
    TEST_ASSERT_EQUAL(0xE4, r[0].ch);
    TEST_ASSERT_EQUAL(kGlyphBox + 0x0C, r[1].ch);
    TEST_ASSERT_EQUAL(kGlyphBox + 0x00, r[2].ch);
    TEST_ASSERT_EQUAL('x', r[3].ch);
    TEST_ASSERT_EQUAL(4, t.cursorX());
}

void test_wide_char_takes_two_cells() {
    Terminal t(10, 2);
    t.write("\xe4\xb8\xad" "a");  // 中a
    TEST_ASSERT_EQUAL(kGlyphWideTail, t.screenRow(0)[1].ch);
    TEST_ASSERT_EQUAL('a', t.screenRow(0)[2].ch);
}

void test_dec_graphics() {
    Terminal t(10, 2);
    t.write("\x1b(0lqk\x1b(Bq");
    const Cell* r = t.screenRow(0);
    TEST_ASSERT_EQUAL(kGlyphBox + 0x0C, r[0].ch);  // ┌
    TEST_ASSERT_EQUAL(kGlyphBox + 0x00, r[1].ch);  // ─
    TEST_ASSERT_EQUAL(kGlyphBox + 0x10, r[2].ch);  // ┐
    TEST_ASSERT_EQUAL('q', r[3].ch);
}

void test_alt_screen() {
    Terminal t(10, 3, 10);
    t.write("main");
    t.write("\x1b[?1049h");
    TEST_ASSERT_TRUE(t.altScreen());
    TEST_ASSERT_EQUAL_STRING("", t.rowText(0).c_str());
    t.write("\x1b[Hvim");
    t.write("\x1b[?1049l");
    TEST_ASSERT_FALSE(t.altScreen());
    TEST_ASSERT_EQUAL_STRING("main", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL(4, t.cursorX());
}

void test_responses() {
    Terminal t(10, 5);
    t.write("\x1b[3;4H\x1b[6n\x1b[c");
    TEST_ASSERT_EQUAL_STRING("\x1b[3;4R\x1b[?1;2c", t.takeResponse().c_str());
    TEST_ASSERT_EQUAL_STRING("", t.takeResponse().c_str());
}

void test_osc_title_and_ignored_strings() {
    Terminal t(10, 2);
    t.write("\x1b]0;my title\x07" "a\x1b]2;other\x1b\\b\x1bP1$r\x1b\\c");
    TEST_ASSERT_EQUAL_STRING("other", t.title().c_str());
    TEST_ASSERT_EQUAL_STRING("abc", t.rowText(0).c_str());
}

void test_modes_and_cursor_keys() {
    Terminal t(10, 2);
    TEST_ASSERT_FALSE(t.appCursorKeys());
    t.write("\x1b[?1h\x1b[?25l");
    TEST_ASSERT_TRUE(t.appCursorKeys());
    TEST_ASSERT_FALSE(t.cursorVisible());
    TEST_ASSERT_EQUAL_STRING("\x1bOA", encodeKey(TermKey::Up, t.appCursorKeys()).c_str());
    TEST_ASSERT_EQUAL_STRING("\x1b[A", encodeKey(TermKey::Up, false).c_str());
}

void test_resize_keeps_cursor_row() {
    Terminal t(10, 5);
    t.write("1\r\n2\r\n3\r\n4\r\n5");
    t.resize(8, 3);
    TEST_ASSERT_EQUAL(8, t.cols());
    TEST_ASSERT_EQUAL(3, t.rows());
    TEST_ASSERT_EQUAL_STRING("3", t.rowText(0).c_str());
    TEST_ASSERT_EQUAL_STRING("5", t.rowText(2).c_str());
    TEST_ASSERT_EQUAL(2, t.cursorY());
    t.resize(12, 6);
    TEST_ASSERT_EQUAL_STRING("3", t.rowText(0).c_str());
}

void test_history_ring_wraps() {
    Terminal t(4, 2, 3);
    for (int i = 0; i < 20; ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d\r\n", i);
        t.write(buf);
    }
    TEST_ASSERT_EQUAL(3, t.historySize());
    t.scrollView(100);
    TEST_ASSERT_EQUAL('1', t.viewRow(0)[0].ch);  // history: 16 17 18, screen: 19 + empty
    TEST_ASSERT_EQUAL('6', t.viewRow(0)[1].ch);
}

void test_dirty_tracking() {
    Terminal t(10, 3);
    t.clearDirty();
    TEST_ASSERT_FALSE(t.anyDirty());
    t.write("\x1b[2;1Hx");
    TEST_ASSERT_FALSE(t.rowDirty(0));
    TEST_ASSERT_TRUE(t.rowDirty(1));
}

void test_split_sequences() {
    Terminal t(10, 2);
    const char* s = "\x1b[31mX\xc3\xa4";
    for (const char* p = s; *p; ++p) t.write(reinterpret_cast<const uint8_t*>(p), 1);
    TEST_ASSERT_EQUAL(1, t.screenRow(0)[0].fg);
    TEST_ASSERT_EQUAL(0xE4, t.screenRow(0)[1].ch);
}

// --- keys -----------------------------------------------------------------------------------

void test_encode_char_with_modifiers() {
    TEST_ASSERT_EQUAL_STRING("\x03", encodeChar('c', true, false).c_str());
    TEST_ASSERT_EQUAL_STRING("\x03", encodeChar('C', true, false).c_str());
    TEST_ASSERT_EQUAL_STRING("\x1b" "b", encodeChar('b', false, true).c_str());
    TEST_ASSERT_EQUAL_STRING("\x1b", encodeChar('[', true, false).c_str());
    TEST_ASSERT_EQUAL(1u, encodeChar(' ', true, false).size());
    TEST_ASSERT_EQUAL(0, encodeChar(' ', true, false)[0]);
    TEST_ASSERT_EQUAL_STRING("\x1b[15~", encodeKey(TermKey::F5, false).c_str());
}

// --- hosts ----------------------------------------------------------------------------------

void test_quick_connect_parsing() {
    Host h;
    TEST_ASSERT_TRUE(parseQuickConnect("pi@192.168.1.5:2222", h));
    TEST_ASSERT_EQUAL_STRING("pi", h.user.c_str());
    TEST_ASSERT_EQUAL_STRING("192.168.1.5", h.host.c_str());
    TEST_ASSERT_EQUAL(2222, h.port);
    TEST_ASSERT_TRUE(parseQuickConnect("ssh root@example.org", h));
    TEST_ASSERT_EQUAL(22, h.port);
    TEST_ASSERT_EQUAL_STRING("root", h.user.c_str());
    TEST_ASSERT_TRUE(parseQuickConnect("me@[fe80::1]:23", h));
    TEST_ASSERT_EQUAL_STRING("fe80::1", h.host.c_str());
    TEST_ASSERT_EQUAL(23, h.port);
    TEST_ASSERT_FALSE(parseQuickConnect("user@", h));
    TEST_ASSERT_FALSE(parseQuickConnect("", h));
}

void test_host_list_sort_and_json() {
    HostList l;
    Host a; a.name = "zeta"; a.host = "z"; a.favorite = true;
    Host b; b.name = "alpha"; b.host = "a"; b.favorite = true;
    Host c; c.name = "old"; c.host = "o";
    Host d; d.name = "recent"; d.host = "r"; d.password = "secret";
    l.upsert(a); l.upsert(b);
    const uint32_t ic = l.upsert(c);
    const uint32_t id = l.upsert(d);
    l.markUsed(ic);
    l.markUsed(id);
    auto s = l.sorted();
    TEST_ASSERT_EQUAL_STRING("alpha", s[0]->name.c_str());
    TEST_ASSERT_EQUAL_STRING("zeta", s[1]->name.c_str());
    TEST_ASSERT_EQUAL_STRING("recent", s[2]->name.c_str());
    TEST_ASSERT_EQUAL_STRING("old", s[3]->name.c_str());

    HostList l2;
    TEST_ASSERT_TRUE(l2.fromJson(l.toJson()));
    TEST_ASSERT_EQUAL(4, l2.hosts().size());
    TEST_ASSERT_EQUAL_STRING("secret", l2.find(id)->password.c_str());
    l2.markUsed(ic);
    TEST_ASSERT_EQUAL_STRING("old", l2.sorted()[2]->name.c_str());
    TEST_ASSERT_FALSE(l2.fromJson("not json"));
    TEST_ASSERT_EQUAL(4, l2.hosts().size());
    TEST_ASSERT_TRUE(l2.remove(ic));
    TEST_ASSERT_EQUAL(3, l2.hosts().size());
}

void test_host_labels() {
    Host h; h.host = "example.org"; h.user = "bob"; h.port = 2200;
    TEST_ASSERT_EQUAL_STRING("bob@example.org", h.label().c_str());
    TEST_ASSERT_EQUAL_STRING("bob@example.org:2200", h.address().c_str());
}

void test_known_hosts() {
    KnownHosts k;
    TEST_ASSERT_TRUE(k.check("Host", 22, "SHA256:aa") == KnownHosts::Result::Unknown);
    k.set("Host", 22, "SHA256:aa");
    TEST_ASSERT_TRUE(k.check("host", 22, "SHA256:aa") == KnownHosts::Result::Match);
    TEST_ASSERT_TRUE(k.check("host", 22, "SHA256:bb") == KnownHosts::Result::Changed);
    TEST_ASSERT_TRUE(k.check("host", 2222, "SHA256:aa") == KnownHosts::Result::Unknown);
    KnownHosts k2;
    k2.parse(k.serialize() + "# comment\n\nother:22 SHA256:cc\r\n");
    TEST_ASSERT_EQUAL(2, k2.size());
    TEST_ASSERT_TRUE(k2.check("other", 22, "SHA256:cc") == KnownHosts::Result::Match);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_plain_text_and_newline);
    RUN_TEST(test_deferred_wrap);
    RUN_TEST(test_wrap_scrolls_into_history);
    RUN_TEST(test_cursor_movement_and_erase);
    RUN_TEST(test_insert_delete_chars);
    RUN_TEST(test_scroll_region);
    RUN_TEST(test_insert_delete_lines);
    RUN_TEST(test_sgr_colors);
    RUN_TEST(test_utf8_and_box_drawing);
    RUN_TEST(test_wide_char_takes_two_cells);
    RUN_TEST(test_dec_graphics);
    RUN_TEST(test_alt_screen);
    RUN_TEST(test_responses);
    RUN_TEST(test_osc_title_and_ignored_strings);
    RUN_TEST(test_modes_and_cursor_keys);
    RUN_TEST(test_resize_keeps_cursor_row);
    RUN_TEST(test_history_ring_wraps);
    RUN_TEST(test_dirty_tracking);
    RUN_TEST(test_split_sequences);
    RUN_TEST(test_encode_char_with_modifiers);
    RUN_TEST(test_quick_connect_parsing);
    RUN_TEST(test_host_list_sort_and_json);
    RUN_TEST(test_host_labels);
    RUN_TEST(test_known_hosts);
    return UNITY_END();
}
