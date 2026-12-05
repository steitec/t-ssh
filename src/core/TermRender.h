#pragma once
// Renders terminal rows to RGB565 pixels (no hardware access; host-testable).
#include <stdint.h>

#include "TermFonts.h"
#include "Terminal.h"

// Row y of the terminal's view into `out` (font.height lines of `stride` pixels, native byte order).
// Draws the cursor as an inverted block.
void renderTermRow(const Terminal& term, int y, const TermFont& font, uint16_t* out, int stride);
