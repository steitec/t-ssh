#include "Display.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "config.h"

namespace {
TFT_eSPI tftDev;
lv_display_t* disp = nullptr;
bool lvglOn = true;
constexpr int kBufLines = 40;

uint32_t tickCb() { return millis(); }

void flushCb(lv_display_t* d, const lv_area_t* area, uint8_t* px) {
    if (lvglOn) {
        const uint32_t w = lv_area_get_width(area);
        const uint32_t h = lv_area_get_height(area);
        tftDev.startWrite();
        tftDev.setAddrWindow(area->x1, area->y1, w, h);
        tftDev.pushColors(reinterpret_cast<uint16_t*>(px), w * h, true);
        tftDev.endWrite();
    }
    lv_display_flush_ready(d);
}
}  // namespace

namespace Display {
void begin() {
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);
    pinMode(PIN_RADIO_CS, OUTPUT);
    digitalWrite(PIN_RADIO_CS, HIGH);

    tftDev.begin();
    tftDev.setRotation(SCREEN_ROTATION);
    tftDev.fillScreen(TFT_BLACK);
    setBacklight(true);

    lv_init();
    lv_tick_set_cb(tickCb);
    const size_t bytes = SCREEN_W * kBufLines * sizeof(uint16_t);
    void* b1 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    void* b2 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    disp = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_flush_cb(disp, flushCb);
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
}

TFT_eSPI& tft() { return tftDev; }
SPIClass& spi() { return tftDev.getSPIinstance(); }

void setBacklight(bool on) {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, on ? HIGH : LOW);
}

void setLvglActive(bool on) {
    if (on == lvglOn) return;
    lvglOn = on;
    if (on) lv_obj_invalidate(lv_screen_active());
}

bool lvglActive() { return lvglOn; }
}  // namespace Display
