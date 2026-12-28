// Pin assignments and part options. Change these to match your board.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef BOARD_H
#define BOARD_H

// Serial line to the PDP-11 (UART0)
#define PIN_HOST_TX   0         // to the PDP-11's receiver
#define PIN_HOST_RX   1         // from the PDP-11's transmitter

// Front-panel buttons, each to ground, internal pull-ups
#define PIN_BTN_DD0   2
#define PIN_BTN_DD1   3
#define PIN_BTN_UP    4
#define PIN_BTN_DOWN  5
#define PIN_BTN_ENTER 6

// Display, ST7735S 80x160 (SPI1)
#define PIN_LCD_SCL   10
#define PIN_LCD_SDA   11
#define PIN_LCD_RES   12
#define PIN_LCD_CS    13
#define PIN_LCD_DC    14
#define PIN_LCD_BLK   15        // PWM brightness
#define LCD_HZ        15000000

// SD card (SPI0)
#define PIN_SD_MISO   16
#define PIN_SD_CS     17
#define PIN_SD_SCK    18
#define PIN_SD_MOSI   19
#define PIN_SD_CD     20        // card detect switch
#define PIN_SD_WP     21        // LOCK tab switch
#define SD_HZ         12500000

// Socket switches. -1 = not wired, 0 = low when true, 1 = high when true
#ifndef SD_CD_ACTIVE
#define SD_CD_ACTIVE  0         // low: card present
#endif
#ifndef SD_WP_ACTIVE
#define SD_WP_ACTIVE  1         // high: locked (the DM1B switch is closed when unlocked)
#endif

// 0.96" modules differ. See "Display adjustments" in the README.
#ifndef LCD_XOFS
#define LCD_XOFS      1
#endif
#ifndef LCD_YOFS
#define LCD_YOFS      26
#endif
#ifndef LCD_INVERT
#define LCD_INVERT    1         // IPS panels need inversion on
#endif
#ifndef LCD_BGR
#define LCD_BGR       1
#endif
#ifndef LCD_FLIP
#define LCD_FLIP      0         // 1 = turn the picture by 180 degrees
#endif
#ifndef LCD_BLK_ACTIVE
#define LCD_BLK_ACTIVE 1        // level that turns the backlight on
#endif
#endif
