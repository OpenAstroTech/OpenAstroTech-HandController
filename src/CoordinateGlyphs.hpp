#pragma once
#include <Arduino.h>
#include <string.h>

// The Bitmap7x15 coordinate font (the mount InfoDisplay's big font, now in
// the OledMenu font table) draws the RA/DEC labels and the h/m/s units as
// custom glyphs at punctuation positions. The mount's own display remaps
// these letters before drawing (SSD1306_128x64_Display.cpp drawCoordinate);
// this is the same mapping, so the HandController's coordinate lines render
// identically.
inline void remapCoordinateGlyphs(const char* text, char* out, size_t outSize)
{
    if (out == nullptr || outSize == 0)
    {
        return;
    }
    size_t n = 0;
    for (const char* p = text; *p != '\0' && n < outSize - 1; p++)
    {
        char c = *p;
        switch (c)
        {
            case 'R': c = '!'; break;
            case 'A': c = '&'; break;
            case 'D': c = '#'; break;
            case 'E': c = '$'; break;
            case 'C': c = '%'; break;
            case 'h': c = '<'; break;
            case 'm': c = ';'; break;
            case 's': c = '='; break;
            case '@': c = '('; break;
            default: break;
        }
        out[n++] = c;
    }
    out[n] = '\0';
}
