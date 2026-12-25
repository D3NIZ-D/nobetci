// Text received over the air is untrusted: it passes through here before reaching the screen or a file.
#pragma once
#include <stddef.h>

namespace core {

// Turns control characters, broken UTF-8 and glyphs missing from the font into '?'; never splits a multi-byte character.
void sanitize(const char* in, size_t len, char* out, size_t outSize);

// CSV cell: quotes the text and neutralises spreadsheet formula injection (=, +, -, @).
void csvCell(const char* in, char* out, size_t outSize);

// Approximate percentage from voltage for a single-cell Li-Po.
int batteryPercent(int millivolts);

}  // namespace core
