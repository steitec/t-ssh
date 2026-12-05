#include "DebugConsole.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include <string>

#include "App.h"
#include "TermFonts.h"
#include "config.h"
#include "hw/Input.h"
#include "storage/Store.h"
#include "term/TermView.h"
#include "ui/Ui.h"

namespace {
std::string line;

void sendShot() {
    uint16_t* px = static_cast<uint16_t*>(heap_caps_malloc(SCREEN_W * SCREEN_H * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!px) {
        Serial.println("ERR no memory");
        return;
    }
    if (App::inTerminal()) {
        TermView::snapshot(px);
    } else {
        lv_draw_buf_t* buf = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
        if (!buf) {
            free(px);
            Serial.println("ERR snapshot failed");
            return;
        }
        for (int y = 0; y < SCREEN_H; ++y)
            memcpy(px + y * SCREEN_W, buf->data + y * buf->header.stride, SCREEN_W * 2);
        lv_draw_buf_destroy(buf);
    }
    static const char hex[] = "0123456789abcdef";
    char out[2 + SCREEN_W * 4 + 2];
    Serial.printf("SHOT %d %d\n", SCREEN_W, SCREEN_H);
    for (int y = 0; y < SCREEN_H; ++y) {
        char* o = out;
        *o++ = 'D';
        *o++ = ' ';
        for (int x = 0; x < SCREEN_W; ++x) {
            const uint16_t c = px[y * SCREEN_W + x];
            *o++ = hex[c >> 12];
            *o++ = hex[(c >> 8) & 15];
            *o++ = hex[(c >> 4) & 15];
            *o++ = hex[c & 15];
        }
        *o++ = '\n';
        Serial.write(reinterpret_cast<const uint8_t*>(out), o - out);
    }
    Serial.println("END");
    free(px);
}

std::string unescape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char n = s[++i];
            o += n == 'n' ? '\r' : n == 'b' ? '\b' : n == 'e' ? '\x1b' : n;
        } else {
            o += s[i];
        }
    }
    return o;
}

void run(const std::string& cmd) {
    const size_t sp = cmd.find(' ');
    const std::string name = cmd.substr(0, sp);
    const std::string arg = sp == std::string::npos ? "" : cmd.substr(sp + 1);
    if (name == "shot") {
        sendShot();
        return;
    }
    if (name == "key") Input::injectKeys(unescape(arg).c_str());
    else if (name == "tb") {
        const size_t sp2 = arg.find(' ');
        const std::string dir = arg.substr(0, sp2);
        const int n = (sp2 == std::string::npos ? 1 : atoi(arg.c_str() + sp2 + 1)) * TB_STEP;
        Input::injectTrackball(dir == "right" ? n : dir == "left" ? -n : 0, dir == "down" ? n : dir == "up" ? -n : 0);
    } else if (name == "click") Input::injectClick(arg.empty() ? 80 : atoi(arg.c_str()));
    else if (name == "demo") {
        Store::loadDemoHosts();
        if (!App::inTerminal()) Ui::showHostList();
    } else if (name == "demoterm") App::enterDemoTerminal(atoi(arg.c_str()));
    else if (name == "font") {  // for this session only (not saved)
        Store::settings().font = static_cast<uint8_t>(constrain(atoi(arg.c_str()), 0, kTermFontCount - 1));
        TermView::setFont(Store::settings().font);
        if (App::inTerminal()) TermView::redraw();
    }
    else if (name == "show") {
        if (App::inTerminal()) {
            Serial.println("ERR in terminal");
            return;
        }
        if (arg == "list") Ui::showHostList();
        else if (arg == "edit") Ui::showHostEdit(Store::hosts().hosts().empty() ? 0 : Store::hosts().hosts()[0].id);
        else if (arg == "new") Ui::showHostEdit(0);
        else if (arg == "quick") Ui::showQuickConnect();
        else if (arg == "wifi") Ui::showWifi();
        else if (arg == "settings") Ui::showSettings();
        else if (arg == "menu") Ui::showSessionMenu();
        else {
            Serial.println("ERR unknown screen");
            return;
        }
    } else {
        Serial.println("ERR unknown command");
        return;
    }
    Serial.println("OK");
}
}  // namespace

namespace DebugConsole {
void poll() {
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            if (!line.empty()) run(line);
            line.clear();
        } else if (line.size() < 256) {
            line += c;
        }
    }
}
}  // namespace DebugConsole
