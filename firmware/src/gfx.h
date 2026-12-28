// Small RGB565 frame buffer. Portable.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#define SCR_W 160
#define SCR_H 80
#define RGB(r,g,b) ((uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3))
extern uint16_t fb[SCR_H][SCR_W];
void g_rect(int x, int y, int w, int h, uint16_t c);
void g_frame(int x, int y, int w, int h, uint16_t c);
void g_round(int x, int y, int w, int h, uint16_t c);   // filled, corners cut
void g_disc(int cx, int cy, int r2, uint16_t c);        // r2 = radius in half pixels
void g_line(int x0, int y0, int x1, int y1, uint16_t c);
int  g_text(int x, int y, const char *s, uint16_t c);   // 5x7 cells, 6 pitch
int  g_textn(int x, int y, const char *s, int max, uint16_t c);
void g_big(int x, int y, const char *s, int scale, uint16_t c);
#endif
