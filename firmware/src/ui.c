// Screens and front-panel keys.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.h"
#include "gfx.h"
#include "app.h"
#include "tu58.h"
#include <stdio.h>
#include <string.h>

// 1970s computer-room colours
#define INK      RGB(18, 16, 20)        // background
#define PANEL    RGB(38, 34, 40)
#define MAROON   RGB(140, 28, 62)
#define CREAM    RGB(245, 235, 210)
#define DIM      RGB(150, 140, 128)
#define AMBER    RGB(255, 170, 30)      // DD0
#define TEAL     RGB(64, 200, 184)      // DD1
#define GREEN    RGB(90, 220, 90)
#define RED      RGB(240, 70, 50)
#define SHELL    RGB(208, 198, 172)     // cartridge
#define SHADE    RGB(150, 140, 116)
#define TAPE     RGB(128, 74, 44)

static const uint16_t accent[2] = { AMBER, TEAL };

typedef enum { V_SPLASH, V_HOME, V_LINE, V_PICK, V_SETUP } view_t;
static view_t   view;
static int      sel, unit;              // cursor row; drive of the picker
static uint32_t t_view, t_key, t_msg, t_seen;
static char     msg[27];
static bool     msg_on, edited;
static tu_op    seen_op;                // keeps short transfers visible
static int      seen_unit;

#define PICK_FIXED 3                    // rows before the file names
#define ROWS       5
#define SETUP_ROWS 3

void ui_init(uint32_t ms) { view = V_SPLASH; t_view = ms; }

void ui_message(const char *text, uint32_t ms)
{
    snprintf(msg, sizeof msg, "%s", text);
    msg_on = true;
    t_msg = ms;
}

static void centre(int y, const char *s, uint16_t c)
{
    g_text((SCR_W + 1 - 6 * (int)strlen(s)) / 2, y, s, c);
}

static void header(const char *left, const char *right, uint16_t c)
{
    g_rect(0, 0, SCR_W, 11, c);
    g_text(3, 2, left, c == MAROON ? CREAM : INK);
    g_text(SCR_W - 2 - 6 * (int)strlen(right), 2, right, c == MAROON ? CREAM : INK);
}

// "RT11.DSK" -> "RT11"
static void base_name(char *to, const char *name, int max)
{
    const char *dot = strrchr(name, '.');
    int n = dot && dot != name ? (int)(dot - name) : (int)strlen(name);
    if (n > max) n = max;
    memcpy(to, name, (size_t)n);
    to[n] = 0;
}

static void reel(int cx, int cy, int r2, int phase, uint16_t bg)
{
    static const int8_t sp[4][2] = { {0,-3}, {2,-2}, {3,0}, {2,2} };
    g_disc(cx, cy, 24, bg);
    g_disc(cx, cy, r2, TAPE);
    g_disc(cx, cy, 8, CREAM);
    g_line(cx - sp[phase][0], cy - sp[phase][1], cx + sp[phase][0], cy + sp[phase][1], INK);
}

static void cartridge(int x, int y, uint16_t col, int block, int phase)
{
    uint16_t win = RGB(58, 52, 54);
    g_round(x, y, 62, 35, SHADE);
    g_round(x, y, 62, 33, SHELL);
    g_rect(x + 4, y + 3, 54, 2, col);                   // label stripe
    g_round(x + 3, y + 6, 56, 25, win);
    reel(x + 17, y + 18, 23 - block * 13 / 512, phase, win);
    reel(x + 45, y + 18, 10 + block * 13 / 512, phase, win);
    g_line(x + 7, y + 29, x + 55, y + 29, TAPE);        // tape path past the head
    g_rect(x + 28, y + 29, 7, 4, SHADE);
}

static void home(uint32_t ms)
{
    static int pos[2];
    static char was[2][NAME_MAX_];
    char s[40];
    bool active = tu.op != OP_IDLE;
    if (active) { seen_op = tu.op; seen_unit = tu.unit; t_seen = ms; }
    if (ms - t_seen > 400) seen_op = OP_IDLE;
    if (seen_op != OP_IDLE || tu.op != OP_IDLE) pos[seen_unit] = (int)tu.block;

    snprintf(s, sizeof s, "%lu BAUD", (unsigned long)cfg_baud);
    header("TU58", s, MAROON);
    g_disc(34, 5, 5, tu.online ? GREEN : RGB(80, 20, 40));

    for (int u = 0; u < 2; u++) {
        int x = u * 81;
        bool run = seen_op != OP_IDLE && seen_unit == u;
        drive_t *d = &drive[u];
        if (strcmp(was[u], d->name)) { strcpy(was[u], d->name); pos[u] = run ? (int)tu.block : 0; }
        g_rect(x, 12, 79, 57, PANEL);
        if (run) g_frame(x, 12, 79, 57, accent[u]);
        g_rect(x + 2, 14, 21, 9, accent[u]);
        g_text(x + 4, 15, u ? "DD1" : "DD0", INK);
        if (fmt_unit == u) {
            g_text(x + 26, 15, "NEW TAPE", CREAM);
            g_frame(x + 8, 36, 63, 9, DIM);
            g_rect(x + 10, 38, 59 * fmt_done / 512, 5, accent[u]);
            snprintf(s, sizeof s, "BLOCK %d", fmt_done);
            g_text(x + 15, 50, s, DIM);
            continue;
        }
        if (!d->loaded) {
            pos[u] = 0;
            g_frame(x + 9, 25, 62, 30, RGB(90, 82, 84));
            g_text(x + 25, 37, "EMPTY", DIM);
            g_text(x + 7, 58, u ? "PRESS DD1" : "PRESS DD0", DIM);
            continue;
        }
        if (!tape_writable(u)) {
            g_text(x + 43, 15, "WP", RED);
            g_rect(x + 58, 17, 9, 6, RED);              // padlock
            g_frame(x + 60, 14, 5, 5, RED);
        } else {
            snprintf(s, sizeof s, "%03d", pos[u]);
            g_text(x + 58, 15, s, DIM);                 // tape counter
        }
        cartridge(x + 8, 23, accent[u], pos[u], run ? (int)(ms / 90 % 4) : 0);
        base_name(s, d->name, 12);
        g_text(x + (80 - 6 * (int)strlen(s)) / 2, 60, s, CREAM);
    }

    g_rect(0, 70, SCR_W, 10, INK);
    if (seen_op != OP_IDLE) {
        static const char *const n[] = { "", "READ", "WRITE", "SEEK", "BOOT" };
        g_rect(2, 71, 7, 7, seen_op == OP_WRITE ? RED : GREEN);
        snprintf(s, sizeof s, "%-5s DD%d  BLOCK %03u", n[seen_op], seen_unit, tu.block);
        g_text(13, 71, s, accent[seen_unit]);
    } else {
        g_rect(2, 71, 7, 7, RGB(40, 90, 40));
        g_text(13, 71, tu.online ? "READY" : "WAITING FOR HOST", tu.online ? GREEN : DIM);
    }
}

static void line_view(void)
{
    char s[32];
    header("SERIAL LINE", "8N1", MAROON);
    snprintf(s, sizeof s, "SPEED     %lu", (unsigned long)cfg_baud);        g_text(4, 14, s, CREAM);
    snprintf(s, sizeof s, "HOST      %s", tu.online ? "SEEN" : "NOT SEEN"); g_text(4, 23, s, tu.online ? GREEN : AMBER);
    snprintf(s, sizeof s, "COMMANDS  %lu", (unsigned long)tu.commands);     g_text(4, 32, s, CREAM);
    snprintf(s, sizeof s, "BLOCKS R  %lu", (unsigned long)tu.blocks_rd);    g_text(4, 41, s, CREAM);
    snprintf(s, sizeof s, "BLOCKS W  %lu", (unsigned long)tu.blocks_wr);    g_text(4, 50, s, CREAM);
    snprintf(s, sizeof s, "BREAKS    %lu", (unsigned long)tu.breaks);       g_text(4, 59, s, CREAM);
    snprintf(s, sizeof s, "ERRORS    %lu  LAST %d", (unsigned long)tu.errors, tu.last_code);
    g_text(4, 68, s, tu.errors ? RED : CREAM);
}

static void row(int i, const char *text, const char *right, bool on, uint16_t col, uint16_t ink)
{
    int y = 13 + i * 11;
    if (on) g_rect(0, y, SCR_W - 4, 11, col);
    g_textn(5, y + 2, text, right[0] ? 17 : 24, on ? INK : ink);
    g_text(SCR_W - 8 - 6 * (int)strlen(right), y + 2, right, on ? INK : DIM);
}

static void scrollbar(int top, int total, uint16_t col)
{
    int h = ROWS * 11;
    g_rect(SCR_W - 3, 13, 3, h, PANEL);
    if (total > ROWS) {
        int k = h * ROWS / total;
        if (k < 5) k = 5;
        g_rect(SCR_W - 3, 13 + (h - k) * top / (total - ROWS), 3, k, col);
    }
}

static int first_row(int total)
{
    int top = sel - ROWS / 2;
    if (top > total - ROWS) top = total - ROWS;
    return top < 0 ? 0 : top;
}

static void pick(void)
{
    char s[24];
    int total = PICK_FIXED + app_files(), top = first_row(total);
    snprintf(s, sizeof s, "%d TAPE%s", app_files(), app_files() == 1 ? "" : "S");
    header(unit ? "DD1 CARTRIDGE" : "DD0 CARTRIDGE", s, accent[unit]);
    for (int i = 0; i < ROWS && top + i < total; i++) {
        int r = top + i;
        bool on = r == sel;
        if (r == 0)      row(i, "EJECT", "", on, accent[unit], accent[unit]);
        else if (r == 1) row(i, "WRITE PROTECT", drive[unit].loaded ? tape_writable(unit) ? "OFF" : "ON" : "-",
                             on, accent[unit], accent[unit]);
        else if (r == 2) row(i, "NEW BLANK TAPE", "", on, accent[unit], accent[unit]);
        else {
            const char *f = app_file(r - PICK_FIXED), *in = "";
            for (int u = 0; u < 2; u++)
                if (drive[u].loaded && !strcmp(drive[u].name, f)) in = u ? "DD1" : "DD0";
            row(i, f, in, on, accent[unit], CREAM);
        }
    }
    scrollbar(top, total, accent[unit]);
    g_text(5, 71, "ENTER=OK", DIM);
    g_text(97, 71, unit ? "DD1=BACK" : "DD0=BACK", DIM);
}

static void setup(void)
{
    char s[12];
    header("SETUP", "V" FW_VERSION, MAROON);
    snprintf(s, sizeof s, "%lu", (unsigned long)cfg_baud);
    row(0, "BAUD RATE", s, sel == 0, CREAM, CREAM);
    snprintf(s, sizeof s, "%d", cfg_bright);
    row(1, "BRIGHTNESS", s, sel == 1, CREAM, CREAM);
    row(2, "EXIT", "", sel == 2, CREAM, CREAM);
    g_text(5, 60, sel == 2 ? "" : "ENTER CHANGES THE VALUE", DIM);
    g_text(5, 71, "DD0=BACK", DIM);
}

static void splash(void)
{
    static const uint16_t bar[5] = { MAROON, RGB(200, 72, 40), AMBER, CREAM, TEAL };
    for (int i = 0; i < 5; i++) g_rect(0, 12 + i * 3, SCR_W, 2, bar[i]);
    g_rect(28, 6, 104, 30, INK);
    g_big(33, 8, "TU58", 4, CREAM);
    centre(44, "DECTAPE II EMULATOR", AMBER);
    centre(56, "2 DRIVES  512 BLOCKS EACH", DIM);
    centre(68, "FIRMWARE " FW_VERSION, DIM);
}

static void no_card(void)
{
    header("TU58", card == CARD_BAD ? "CARD ERROR" : "NO CARD", MAROON);
    g_round(16, 20, 34, 44, SHADE);                     // SD card
    g_round(16, 20, 34, 42, SHELL);
    g_rect(42, 20, 8, 3, INK); g_rect(45, 23, 5, 3, INK); g_rect(48, 26, 2, 3, INK);
    for (int i = 0; i < 5; i++) g_rect(20 + i * 5, 23, 3, 7, AMBER);
    g_rect(20, 38, 26, 18, MAROON);
    g_text(28, 44, "SD", CREAM);
    if (card == CARD_BAD) {
        g_text(62, 24, "CANNOT READ", RED);
        g_text(62, 34, "THIS SD CARD", RED);
        g_text(62, 50, "FORMAT IT AS", CREAM);
        g_text(62, 60, "FAT32", CREAM);
    } else {
        g_text(62, 32, "INSERT AN", CREAM);
        g_text(62, 42, "SD CARD WITH", CREAM);
        g_text(62, 52, "TAPE IMAGES", CREAM);
    }
}

void ui_draw(uint32_t ms)
{
    g_rect(0, 0, SCR_W, SCR_H, INK);
    if (view == V_SPLASH && ms - t_view > 2000) view = V_HOME;
    if (view == V_PICK && card != CARD_OK) view = V_HOME;
    if ((view == V_PICK || view == V_SETUP) && ms - t_key > 30000) {
        if (edited) { app_save(); edited = false; }
        view = V_HOME;
    }
    switch (view) {
    case V_SPLASH: splash(); break;
    case V_HOME:   if (card == CARD_OK) home(ms); else no_card(); break;
    case V_LINE:   line_view(); break;
    case V_PICK:   pick(); break;
    case V_SETUP:  setup(); break;
    }
    if (msg_on && ms - t_msg > 2000) msg_on = false;
    if (msg_on) {
        int w = 6 * (int)strlen(msg) + 14, x = (SCR_W - w) / 2;
        g_rect(x - 1, 30, w + 2, 21, INK);
        g_rect(x, 31, w, 19, MAROON);
        g_frame(x, 31, w, 19, CREAM);
        g_text(x + 7, 37, msg, CREAM);
    }
}

static void open_pick(int u, uint32_t ms)
{
    if (card != CARD_OK) { ui_message("NO SD CARD", ms); return; }
    unit = u;
    view = V_PICK;
    app_scan();
    sel = app_files() ? PICK_FIXED : 2;
    for (int i = 0; i < app_files(); i++)
        if (drive[u].loaded && !strcmp(app_file(i), drive[u].name)) sel = PICK_FIXED + i;
}

static void result(const char *m, uint32_t ms) { if (m) ui_message(m, ms); else view = V_HOME; }

void ui_key(key_id k, uint32_t ms)
{
    int total;
    t_key = ms;
    if (msg_on) { msg_on = false; return; }             // any key clears a message
    switch (view) {
    case V_SPLASH:
        view = V_HOME;
        break;
    case V_HOME: case V_LINE:
        if (k == K_DD0 || k == K_DD1) open_pick(k == K_DD1, ms);
        else if (k == K_ENTER) { view = V_SETUP; sel = 0; }
        else view = view == V_HOME ? V_LINE : V_HOME;
        break;
    case V_PICK:
        total = PICK_FIXED + app_files();
        if (k == K_UP) sel = sel ? sel - 1 : total - 1;
        else if (k == K_DOWN) sel = sel + 1 < total ? sel + 1 : 0;
        else if (k != K_ENTER) {                        // same key: back, other key: other drive
            if ((k == K_DD1) == unit) view = V_HOME; else open_pick(k == K_DD1, ms);
        }
        else if (sel == 0) result(app_eject(unit), ms);
        else if (sel == 1) { const char *m = app_toggle_wp(unit); if (m) ui_message(m, ms); }
        else if (sel == 2) result(app_new_tape(unit), ms);
        else if (drive[unit].loaded && !strcmp(app_file(sel - PICK_FIXED), drive[unit].name)) view = V_HOME;
        else result(app_load(unit, app_file(sel - PICK_FIXED)), ms);
        break;
    case V_SETUP:
        if (k == K_UP) sel = (sel + SETUP_ROWS - 1) % SETUP_ROWS;
        else if (k == K_DOWN) sel = (sel + 1) % SETUP_ROWS;
        else if (k == K_ENTER && sel == 0) {
            int i = 0;
            if (tu58_busy()) { ui_message("TAPE IS MOVING", ms); break; }
            while (i < baud_count && baud_list[i] != cfg_baud) i++;
            app_set_baud(baud_list[(i + 1) % baud_count]);
        }
        else if (k == K_ENTER && sel == 1) { app_set_bright(cfg_bright % 10 + 1); edited = true; }
        else { if (edited) { app_save(); edited = false; } view = V_HOME; }
        break;
    }
}
