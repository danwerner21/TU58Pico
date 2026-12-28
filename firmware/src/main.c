// TU58 emulator: hardware layer and main loop for the Raspberry Pi Pico.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "hardware/watchdog.h"
#include "board.h"
#include "gfx.h"
#include "sdcard.h"
#include "app.h"
#include "ui.h"
#include "tu58.h"

static uint32_t now(void) { return to_ms_since_boot(get_absolute_time()); }

// ---- serial line --------------------------------------------------------
// Both directions are interrupt driven, so a slow SD card or a screen update
// never loses a character.

#define RXN 1024                        // powers of two
#define TXN 1024
static volatile uint16_t rxq[RXN];
static volatile uint8_t  txq[TXN];
static volatile unsigned rxh, rxt, txh, txt;
static volatile bool     held;

static void __not_in_flash_func(tx_fill)(void)  // interrupt off or in the handler
{
    while (!held && txt != txh && uart_is_writable(uart0)) {
        uart_get_hw(uart0)->dr = txq[txt & (TXN - 1)];
        txt++;
    }
    if (held || txt == txh) hw_clear_bits(&uart_get_hw(uart0)->imsc, UART_UARTIMSC_TXIM_BITS);
    else hw_set_bits(&uart_get_hw(uart0)->imsc, UART_UARTIMSC_TXIM_BITS);
}

static void __not_in_flash_func(uart_isr)(void)
{
    while (uart_is_readable(uart0)) {
        uint32_t d = uart_get_hw(uart0)->dr;
        uint16_t c = d & 0xFF;
        if (d & UART_UARTDR_BE_BITS) c = TU_BREAK;
        else if (d & UART_UARTDR_FE_BITS) continue;     // damaged character
        if (rxh - rxt < RXN) rxq[rxh++ & (RXN - 1)] = c;
    }
    tx_fill();
}

void line_tx(const uint8_t *p, unsigned n)
{
    uint32_t s;
    while (n-- && txh - txt < TXN) { txq[txh & (TXN - 1)] = *p++; txh++; }
    s = save_and_disable_interrupts();
    tx_fill();
    restore_interrupts(s);
}

unsigned line_tx_queued(void) { return txh - txt; }

void line_tx_abort(void)
{
    uint32_t s = save_and_disable_interrupts();
    txt = txh;
    restore_interrupts(s);
}

void line_tx_hold(bool hold)
{
    uint32_t s = save_and_disable_interrupts();
    held = hold;
    tx_fill();
    restore_interrupts(s);
}

void plat_set_baud(uint32_t baud)
{
    uart_tx_wait_blocking(uart0);
    uart_set_baudrate(uart0, baud);
}

static void serial_init(void)
{
    uart_init(uart0, 9600);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(uart0, true);
    gpio_set_function(PIN_HOST_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_HOST_RX, GPIO_FUNC_UART);
    gpio_pull_up(PIN_HOST_RX);
    irq_set_exclusive_handler(UART0_IRQ, uart_isr);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irq_enables(uart0, true, false);
}

// ---- SD card ------------------------------------------------------------

void sd_select(bool on) { gpio_put(PIN_SD_CS, !on); }
void sd_clock(bool fast) { spi_set_baudrate(spi0, fast ? SD_HZ : 400000); }
uint32_t sd_ms(void) { return now(); }

void sd_xfer(const uint8_t *tx, uint8_t *rx, unsigned n)
{
    static uint8_t junk[512];
    if (tx && rx) spi_write_read_blocking(spi0, tx, rx, n);
    else if (tx) spi_write_blocking(spi0, tx, n);
    else spi_read_blocking(spi0, 0xFF, rx ? rx : junk, n);
}

static bool switch_on(int pin, int active) { return gpio_get(pin) == (active == 1); }
bool plat_card_present(void) { return SD_CD_ACTIVE < 0 || switch_on(PIN_SD_CD, SD_CD_ACTIVE); }
bool plat_card_locked(void)  { return SD_WP_ACTIVE >= 0 && switch_on(PIN_SD_WP, SD_WP_ACTIVE); }

static void sd_init(void)
{
    spi_init(spi0, 400000);
    gpio_set_function(PIN_SD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_MISO, GPIO_FUNC_SPI);
    gpio_pull_up(PIN_SD_MISO);
    gpio_init(PIN_SD_CS);
    gpio_put(PIN_SD_CS, 1);
    gpio_set_dir(PIN_SD_CS, GPIO_OUT);
    gpio_init(PIN_SD_CD); gpio_pull_up(PIN_SD_CD);
    gpio_init(PIN_SD_WP); gpio_pull_up(PIN_SD_WP);
}

// ---- display ------------------------------------------------------------

static void lcd_cmd(uint8_t c, const uint8_t *d, unsigned n)
{
    gpio_put(PIN_LCD_DC, 0);
    gpio_put(PIN_LCD_CS, 0);
    spi_write_blocking(spi1, &c, 1);
    gpio_put(PIN_LCD_DC, 1);
    if (n) spi_write_blocking(spi1, d, n);
    gpio_put(PIN_LCD_CS, 1);
}
#define LCD(c, ...) do { static const uint8_t d_[] = { __VA_ARGS__ }; lcd_cmd(c, d_, sizeof d_); } while (0)

static void lcd_out(int pin, bool v) { gpio_init(pin); gpio_put(pin, v); gpio_set_dir(pin, GPIO_OUT); }

static void lcd_init(void)
{
    spi_init(spi1, LCD_HZ);
    gpio_set_function(PIN_LCD_SCL, GPIO_FUNC_SPI);
    gpio_set_function(PIN_LCD_SDA, GPIO_FUNC_SPI);
    lcd_out(PIN_LCD_CS, 1);
    lcd_out(PIN_LCD_DC, 1);
    lcd_out(PIN_LCD_RES, 0);
    sleep_ms(20);
    gpio_put(PIN_LCD_RES, 1);
    sleep_ms(150);
    lcd_cmd(0x01, 0, 0); sleep_ms(150);                 // software reset
    lcd_cmd(0x11, 0, 0); sleep_ms(150);                 // sleep out
    LCD(0xB1, 0x05, 0x3C, 0x3C);                        // frame rate
    LCD(0xB4, 0x03);                                    // line inversion
    LCD(0xC0, 0x28, 0x08, 0x04);                        // power
    LCD(0xC1, 0xC0);
    LCD(0xC5, 0x1A);                                    // VCOM
    lcd_cmd(LCD_INVERT ? 0x21 : 0x20, 0, 0);
    LCD(0x3A, 0x05);                                    // 16 bits per pixel
    LCD(0x36, (LCD_FLIP ? 0xA0 : 0x60) | (LCD_BGR ? 0x08 : 0)); // landscape
}

static void lcd_show(void)                              // sends only changed rows
{
    static uint16_t old[SCR_H][SCR_W];
    static bool started;
    static uint8_t line[SCR_W * 2];
    int a = 0, b = SCR_H - 1;
    if (started) {
        while (a < SCR_H && !memcmp(fb[a], old[a], sizeof fb[a])) a++;
        if (a == SCR_H) return;
        while (!memcmp(fb[b], old[b], sizeof fb[b])) b--;
    }
    uint8_t cx[4] = { 0, LCD_XOFS, 0, LCD_XOFS + SCR_W - 1 };
    uint8_t cy[4] = { 0, (uint8_t)(LCD_YOFS + a), 0, (uint8_t)(LCD_YOFS + b) };
    lcd_cmd(0x2A, cx, 4);
    lcd_cmd(0x2B, cy, 4);
    lcd_cmd(0x2C, 0, 0);
    gpio_put(PIN_LCD_CS, 0);
    for (int y = a; y <= b; y++) {
        for (int x = 0; x < SCR_W; x++) {
            line[2 * x] = (uint8_t)(fb[y][x] >> 8);
            line[2 * x + 1] = (uint8_t)fb[y][x];
        }
        spi_write_blocking(spi1, line, sizeof line);
    }
    gpio_put(PIN_LCD_CS, 1);
    memcpy(old, fb, sizeof old);
    if (!started) { started = true; lcd_cmd(0x29, 0, 0); }      // display on
}

static bool lit;
void plat_set_bright(int level)
{
    static const uint16_t duty[11] = { 0, 20, 45, 80, 130, 200, 290, 410, 560, 760, 1000 };
    uint s = pwm_gpio_to_slice_num(PIN_LCD_BLK);
    unsigned d = lit ? duty[level] : 0;
    pwm_set_wrap(s, 999);
    pwm_set_clkdiv(s, 6.0f);                            // about 20 kHz
    pwm_set_gpio_level(PIN_LCD_BLK, LCD_BLK_ACTIVE ? d : 1000 - d);
    pwm_set_enabled(s, true);
    gpio_set_function(PIN_LCD_BLK, GPIO_FUNC_PWM);
}

// ---- buttons ------------------------------------------------------------

static const uint8_t btn[K_COUNT] = { PIN_BTN_DD0, PIN_BTN_DD1, PIN_BTN_UP, PIN_BTN_DOWN, PIN_BTN_ENTER };

static bool buttons(uint32_t ms)                        // every 5 ms
{
    static uint8_t hist[K_COUNT];
    static bool down[K_COUNT];
    static uint32_t rep[K_COUNT];
    bool any = false;
    for (int i = 0; i < K_COUNT; i++) {
        hist[i] = (uint8_t)(hist[i] << 1 | !gpio_get(btn[i]));
        if (!down[i] && (hist[i] & 0x0F) == 0x0F) {
            down[i] = any = true;
            rep[i] = ms + 450;
            ui_key((key_id)i, ms);
        } else if (down[i] && !(hist[i] & 0x0F)) down[i] = false;
        else if (down[i] && (i == K_UP || i == K_DOWN) && (int32_t)(ms - rep[i]) >= 0) {
            rep[i] = ms + 100;                          // held: repeat
            any = true;
            ui_key((key_id)i, ms);
        }
    }
    return any;
}

// ---- main ---------------------------------------------------------------

void trace(const char *fmt, ...)                        // USB serial port
{
    va_list a;
    if (!stdio_usb_connected()) return;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
}

int main(void)
{
    uint32_t t_btn = 0, t_draw = 0;

    stdio_init_all();
    serial_init();
    sd_init();
    lcd_init();
    for (int i = 0; i < K_COUNT; i++) { gpio_init(btn[i]); gpio_pull_up(btn[i]); }
#ifdef PICO_DEFAULT_LED_PIN
    lcd_out(PICO_DEFAULT_LED_PIN, 0);
#endif
    ui_init(now());
    ui_draw(now());
    lcd_show();
    lit = true;
    app_init();
    watchdog_enable(8000, true);

    for (;;) {
        uint32_t ms = now();
        bool draw = false;
        watchdog_update();
        while (rxt != rxh) { unsigned c = rxq[rxt & (RXN - 1)]; rxt++; tu58_rx(c, ms); }
        tu58_poll(ms);
        app_poll(ms);
#ifdef PICO_DEFAULT_LED_PIN
        gpio_put(PICO_DEFAULT_LED_PIN, tu.op != OP_IDLE);
#endif
        if (ms - t_btn >= 5) { t_btn = ms; draw = buttons(ms); }
        if (draw || ms - t_draw >= 80) { t_draw = ms; ui_draw(ms); lcd_show(); }
    }
}
