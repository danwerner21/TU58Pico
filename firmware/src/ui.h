// Screens and front-panel keys. Portable: draws into fb[].
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef UI_H
#define UI_H
#include <stdint.h>
typedef enum { K_DD0, K_DD1, K_UP, K_DOWN, K_ENTER, K_COUNT } key_id;
void ui_init(uint32_t ms);
void ui_key(key_id k, uint32_t ms);
void ui_draw(uint32_t ms);
void ui_message(const char *text, uint32_t ms);
#endif
