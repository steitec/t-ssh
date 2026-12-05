// Renders a sample session with all three fonts. With TSSH_PREVIEW_DIR set, writes
// preview-<font>.ppm (320x218 px, the terminal area) there to look at the result.
#include <stdio.h>
#include <stdlib.h>
#include <unity.h>

#include <string>
#include <vector>

#include "TermRender.h"

void setUp() {}
void tearDown() {}

static const char* kSample =
    "\x1b[1;32mpi@raspberrypi\x1b[0m:\x1b[1;34m~ $\x1b[0m ls --color\r\n"
    "\x1b[1;34mDocuments\x1b[0m  \x1b[1;32mscript.sh\x1b[0m  notes.txt  \x1b[1;36mlink\x1b[0m\r\n"
    "\xe2\x94\x8c\xe2\x94\x80 htop \xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x90  "
    "\xe2\x95\x94\xe2\x95\x90\xe2\x95\x90\xe2\x95\x97 \xe2\x94\x8f\xe2\x94\x81\xe2\x94\x93\r\n"
    "\xe2\x94\x82 CPU \x1b[32m||||\x1b[31m||\x1b[0m \xe2\x94\x82  \xe2\x95\x9a\xe2\x95\x90\xe2\x95\x90\xe2\x95\x9d "
    "\xe2\x94\x97\xe2\x94\x81\xe2\x94\x9b\r\n"
    "\xe2\x94\x94\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
    "\xe2\x94\x80\xe2\x94\x98  \xe2\x96\x91\xe2\x96\x92\xe2\x96\x93\xe2\x96\x88 \xe2\x96\x81\xe2\x96\x82\xe2\x96\x83\xe2\x96\x84"
    "\xe2\x96\x85\xe2\x96\x86\xe2\x96\x87\xe2\x96\x88\r\n"
    "\x1b(0lqqqwqqqk\x1b(B DEC graphics\r\n"
    "\x1b(0x   x   x\x1b(B \x1b[7m reverse \x1b[0m \x1b[4munderline\x1b[0m\r\n"
    "\x1b(0mqqqvqqqj\x1b(B \x1b[1mbold\x1b[0m \xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f \xc2\xb0 \xe2\x82\xac\r\n";

static void colorBar(Terminal& t) {
    std::string s;
    for (int i = 0; i < 16; ++i) s += "\x1b[48;5;" + std::to_string(i) + "m  ";
    s += "\x1b[0m\r\n";
    for (int i = 16; i < 232; i += 6) s += "\x1b[48;5;" + std::to_string(i) + "m ";
    s += "\x1b[0m\r\n";
    t.write(s);
}

void test_render_all_fonts() {
    const char* dir = getenv("TSSH_PREVIEW_DIR");
    for (int f = 0; f < kTermFontCount; ++f) {
        const TermFont& font = kTermFonts[f];
        const int cols = 320 / font.width, rows = 218 / font.height;
        Terminal t(cols, rows, 10);
        t.write(kSample);
        colorBar(t);
        t.write("\x1b[1;32mpi@raspberrypi\x1b[0m:\x1b[1;34m~ $\x1b[0m ");
        const int stride = cols * font.width;
        std::vector<uint16_t> img(static_cast<size_t>(stride) * rows * font.height, 0);
        for (int y = 0; y < rows; ++y) renderTermRow(t, y, font, img.data() + y * font.height * stride, stride);
        // the prompt glyph 'p' must have lit pixels in the first cell
        bool lit = false;
        for (int py = 0; py < font.height; ++py)
            for (int px = 0; px < font.width; ++px) lit |= img[py * stride + px] != 0;
        TEST_ASSERT_TRUE(lit);
        if (!dir) continue;
        const std::string path = std::string(dir) + "/preview-" + font.name + ".ppm";
        FILE* fp = fopen(path.c_str(), "wb");
        TEST_ASSERT_NOT_NULL(fp);
        fprintf(fp, "P6\n%d %d\n255\n", stride, rows * font.height);
        for (uint16_t c : img) {
            const unsigned char rgb[3] = {static_cast<unsigned char>((c >> 11) << 3),
                                          static_cast<unsigned char>(((c >> 5) & 0x3F) << 2),
                                          static_cast<unsigned char>((c & 0x1F) << 3)};
            fwrite(rgb, 1, 3, fp);
        }
        fclose(fp);
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_render_all_fonts);
    return UNITY_END();
}
