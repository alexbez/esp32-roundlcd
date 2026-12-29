#pragma once

#include <stdint.h>

namespace config {
// Example wiring, using GPIO numbers, NOT physical header positions.
constexpr int8_t sclk = 12;
constexpr int8_t mosi = 11;
constexpr int8_t cs = 10;
constexpr int8_t dc = 9;
constexpr int8_t reset = 8;
// Set to -1 when the backlight is powered directly by the display module.
// Only connect this GPIO to a module's logic-level backlight control input.
constexpr int8_t backlight = -1;
constexpr bool backlightActiveHigh = true;
constexpr uint8_t brightness = 220;
constexpr uint32_t spiFrequency = 40000000;
constexpr uint8_t rotation = 0;
constexpr bool inverted = true;  // Common GC9A01 IPS modules need inversion ON.
constexpr uint16_t width = 240;
constexpr uint16_t height = 240;
constexpr uint32_t sceneDurationMs = 9000;
constexpr uint32_t frameIntervalMs = 33;  // Target cap, not guaranteed panel FPS.
}  // namespace config

