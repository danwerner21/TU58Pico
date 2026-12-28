// SD card over SPI. Portable: the four sd_*() hooks come from the hardware.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SDCARD_H
#define SDCARD_H
#include <stdint.h>
#include <stdbool.h>
void     sd_select(bool on);                    // chip select, active low pin
void     sd_clock(bool fast);                   // false: 400 kHz or less
void     sd_xfer(const uint8_t *tx, uint8_t *rx, unsigned n);   // NULL tx sends FF
uint32_t sd_ms(void);
bool     plat_card_present(void);
bool     plat_card_locked(void);
#endif
