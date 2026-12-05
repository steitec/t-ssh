#pragma once
#include <SPI.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

// ST7789 through TFT_eSPI. LVGL draws the menus; the terminal draws straight to the TFT while
// LVGL is paused (Display::lvglActive() == false).
namespace Display {
void begin();
TFT_eSPI& tft();
SPIClass& spi();  // the SD card uses the display's SPI bus
void setBacklight(bool on);
// Hands the screen to LVGL (true, full redraw) or takes it away for direct drawing (false).
void setLvglActive(bool on);
bool lvglActive();
}
