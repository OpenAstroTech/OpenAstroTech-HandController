#pragma once
#include "Constants.hpp"

#define DEBUG_SERIAL_PORT Serial

// Guards allow build flags (e.g. the native test env) to override these.
#ifndef DEBUG_LEVEL
#define DEBUG_LEVEL (DEBUG_NONE)
#endif

#ifndef INFO_DISPLAY
#define INFO_DISPLAY 1
#endif

// Rotary encoder with push button (CLK, DT, SW) - the only on-device input,
// driving the menu. D9/D10/D11 (GP9/10/11), three adjacent header pins; the
// library pulls them up internally, so the encoder's common pin goes to GND.
// Board pins that must stay clear: GP16/17/18 (USB host D+/D-/VBUS enable for
// the mount port), GP2/3 (I2C - the OLED on the STEMMA QT), GP7 (BOOT
// button), GP13 (LED), GP20/21 (NeoPixel power/data); GP19/22/23 are not
// broken out at all.
#ifndef ROTARY_ENCODER_CLK_PIN
#define ROTARY_ENCODER_CLK_PIN 9
#endif
#ifndef ROTARY_ENCODER_DT_PIN
#define ROTARY_ENCODER_DT_PIN 10
#endif
#ifndef ROTARY_ENCODER_SW_PIN
#define ROTARY_ENCODER_SW_PIN 11
#endif
// Set to 1 to invert the encoder's rotation direction in software (swaps A/B
// quadrature phases without moving the physical CLK/DT wires on D9/D10).
#ifndef ROTARY_ENCODER_INVERT
#define ROTARY_ENCODER_INVERT 1
#endif

// SSD1306 OLED on I²C, board-default SDA/SCL pins.
#ifndef DISPLAY_SSD1306_I2C_ADDRESS
#define DISPLAY_SSD1306_I2C_ADDRESS 0x3C
#endif
