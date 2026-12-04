/* D4..D6 WS2812B on IO18 (core 0 only). */
#pragma once
#include <stdint.h>

struct Rgb { uint8_t r, g, b; };
static const Rgb C_OFF = {0, 0, 0}, C_RED = {255, 0, 0}, C_GREEN = {0, 255, 0}, C_BLUE = {0, 0, 255},
                 C_AMBER = {255, 110, 0}, C_WHITE = {200, 200, 200}, C_CYAN = {0, 200, 200}, C_MAGENTA = {200, 0, 200};

void leds_begin();
void leds_set(int i, Rgb c, uint8_t level = 255);   /* level scales the colour */
void leds_fill(Rgb c, uint8_t level = 255);
void leds_show();                                     /* sends only if something changed */
