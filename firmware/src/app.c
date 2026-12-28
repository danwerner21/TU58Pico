// Cartridges, SD card and settings.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"
#include "ff.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INI      "TU58.INI"
#define INI_NEW  "TU58.NEW"

card_t   card;
drive_t  drive[TU_UNITS];
uint32_t cfg_baud = 9600;
int      cfg_bright = 8;
int      fmt_unit = -1, fmt_done;

const uint32_t baud_list[] = { 300, 600, 1200, 2400, 4800, 9600, 19200, 38400 };
const int      baud_count = sizeof baud_list / sizeof *baud_list;

static FATFS fs;
static FIL   fil[TU_UNITS], ffmt;
static char  files[FILES_MAX][NAME_MAX_];
static int   nfiles;
static char  dir[8];                    // "" or "TU58/"
static char  fmt_name[NAME_MAX_];
static bool  present, seen_present;
static uint32_t t_present;

static bool ends_with(const char *s, const char *e)
{
    size_t a = strlen(s), b = strlen(e);
    if (a <= b) return false;
    for (s += a - b; *e; s++, e++)
        if ((*s >= 'a' && *s <= 'z' ? *s - 32 : *s) != *e) return false;
    return true;
}

static bool same(const char *a, const char *b)
{
    for (; *a || *b; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return false;
    }
    return true;
}

static void path(char *p, size_t n, const char *name) { snprintf(p, n, "%s%s", dir, name); }

// ---- tape access for the protocol ---------------------------------------

int tape_status(int u)
{
    return card == CARD_OK && drive[u].loaded && plat_card_present() ? TU_OK : TU_NOCART;
}
uint32_t tape_size(int u) { return drive[u].size; }
bool tape_writable(int u) { return !drive[u].wp && !drive[u].ro && !plat_card_locked(); }

int tape_read(int u, uint32_t ofs, void *buf, unsigned len)
{
    UINT n;
    if (tape_status(u) != TU_OK) return TU_NOCART;
    if (f_lseek(&fil[u], ofs) || f_read(&fil[u], buf, len, &n) || n != len) return TU_DATAERR;
    return TU_OK;
}

int tape_write(int u, uint32_t ofs, const void *buf, unsigned len)
{
    UINT n;
    if (tape_status(u) != TU_OK) return TU_NOCART;
    if (f_lseek(&fil[u], ofs) || f_write(&fil[u], buf, len, &n) || n != len) return TU_DATAERR;
    return TU_OK;
}

int tape_sync(int u) { return f_sync(&fil[u]) ? TU_DATAERR : TU_OK; }

// ---- cartridges ---------------------------------------------------------

static int by_name(const void *a, const void *b) { return strcmp(a, b); }

int app_scan(void)
{
    DIR d;
    static FILINFO fi;
    nfiles = 0;
    if (card != CARD_OK || f_opendir(&d, dir[0] ? "TU58" : "")) return 0;
    while (nfiles < FILES_MAX && !f_readdir(&d, &fi) && fi.fname[0]) {
        if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS) || fi.fname[0] == '.') continue;
        if (strlen(fi.fname) >= NAME_MAX_) continue;
        if (!ends_with(fi.fname, ".DSK") && !ends_with(fi.fname, ".TU58") &&
            !ends_with(fi.fname, ".IMG") && !ends_with(fi.fname, ".DD")) continue;
        if (!fi.fsize || fi.fsize > TAPE_BYTES || fi.fsize % TU_BLOCK) continue;
        strcpy(files[nfiles++], fi.fname);
    }
    f_closedir(&d);
    qsort(files, (size_t)nfiles, NAME_MAX_, by_name);
    return nfiles;
}

int app_files(void) { return nfiles; }
const char *app_file(int i) { return i >= 0 && i < nfiles ? files[i] : ""; }

static bool in_use(int u) { return tu58_busy() && tu.op != OP_IDLE && tu.unit == u; }

static const char *open_tape(int u, const char *name)
{
    char p[NAME_MAX_ + 8];
    drive_t *d = &drive[u];
    FRESULT r;

    if (drive[!u].loaded && same(drive[!u].name, name)) return u ? "IN USE BY DD0" : "IN USE BY DD1";
    if (d->loaded) { f_close(&fil[u]); d->loaded = false; d->name[0] = 0; }
    path(p, sizeof p, name);
    d->ro = false;
    r = f_open(&fil[u], p, FA_READ | FA_WRITE);
    if (r == FR_DENIED || r == FR_WRITE_PROTECTED) {
        d->ro = true;
        r = f_open(&fil[u], p, FA_READ);
    }
    if (r) return "CANNOT OPEN FILE";
    if (!f_size(&fil[u]) || f_size(&fil[u]) > TAPE_BYTES || f_size(&fil[u]) % TU_BLOCK) {
        f_close(&fil[u]);
        return "NOT A TU58 TAPE";
    }
    d->size = (uint32_t)f_size(&fil[u]);
    snprintf(d->name, sizeof d->name, "%s", name);
    d->loaded = true;
    trace("DD%d: %s, %lu bytes\n", u, name, (unsigned long)d->size);
    return NULL;
}

const char *app_load(int u, const char *name)
{
    const char *m;
    if (card != CARD_OK) return "NO SD CARD";
    if (in_use(u) || fmt_unit == u) return "TAPE IS MOVING";
    m = open_tape(u, name);
    if (!m) { drive[u].wp = false; app_save(); }
    return m;
}

const char *app_eject(int u)
{
    if (in_use(u) || fmt_unit == u) return "TAPE IS MOVING";
    if (drive[u].loaded) f_close(&fil[u]);
    memset(&drive[u], 0, sizeof drive[u]);
    app_save();
    return NULL;
}

const char *app_toggle_wp(int u)
{
    if (!drive[u].loaded) return "NO CARTRIDGE";
    if (in_use(u)) return "TAPE IS MOVING";
    if (drive[u].wp && plat_card_locked()) return "SD CARD LOCKED";
    if (drive[u].wp && drive[u].ro) return "FILE IS READ-ONLY";
    drive[u].wp = !drive[u].wp;
    app_save();
    return NULL;
}

const char *app_new_tape(int u)
{
    char p[NAME_MAX_ + 8];
    FRESULT r = FR_EXIST;
    if (card != CARD_OK) return "NO SD CARD";
    if (plat_card_locked()) return "SD CARD LOCKED";
    if (fmt_unit >= 0 || in_use(u)) return "TAPE IS MOVING";
    for (int i = 1; i < 100 && r == FR_EXIST; i++) {
        snprintf(fmt_name, sizeof fmt_name, "TAPE%02d.DSK", i);
        path(p, sizeof p, fmt_name);
        r = f_open(&ffmt, p, FA_WRITE | FA_CREATE_NEW);
    }
    if (r) return r == FR_EXIST ? "NO FREE NAME" : "CANNOT CREATE";
    fmt_unit = u;
    fmt_done = 0;
    return NULL;
}

static void fmt_step(void)              // a few blocks at a time
{
    static const uint8_t zero[TU_BLOCK];
    char p[NAME_MAX_ + 8];
    UINT n = 0;
    int u = fmt_unit;
    for (int i = 0; i < 8 && fmt_done < (int)(TAPE_BYTES / TU_BLOCK); i++, fmt_done++)
        if (f_write(&ffmt, zero, TU_BLOCK, &n) || n != TU_BLOCK) {
            f_close(&ffmt);
            path(p, sizeof p, fmt_name);
            f_unlink(p);
            fmt_unit = -1;
            trace("new tape failed\n");
            return;
        }
    if (fmt_done < (int)(TAPE_BYTES / TU_BLOCK) || in_use(u)) return;
    fmt_unit = -1;
    if (!f_close(&ffmt)) app_load(u, fmt_name);
}

// ---- settings -----------------------------------------------------------

void app_save(void)
{
    char b[256];
    FIL f;
    UINT n;
    int len;
    FRESULT r;
    if (card != CARD_OK || plat_card_locked()) return;
    len = snprintf(b, sizeof b, "; TU58 emulator settings\r\n"
        "BAUD=%lu\r\nBRIGHT=%d\r\nDD0=%s\r\nDD0WP=%d\r\nDD1=%s\r\nDD1WP=%d\r\n",
        (unsigned long)cfg_baud, cfg_bright, drive[0].name, drive[0].wp,
        drive[1].name, drive[1].wp);
    if (f_open(&f, INI_NEW, FA_WRITE | FA_CREATE_ALWAYS)) return;
    r = f_write(&f, b, (UINT)len, &n);
    if (f_close(&f) || r || n != (UINT)len) return;
    f_unlink(INI);                      // keep the old file until the new one is whole
    f_rename(INI_NEW, INI);
}

static void load_ini(void)
{
    static char b[1024];
    char want[TU_UNITS][NAME_MAX_] = { "", "" };
    bool wp[TU_UNITS] = { false, false };
    FIL f;
    UINT n = 0;
    if (f_open(&f, INI, FA_READ) && f_open(&f, INI_NEW, FA_READ)) return;
    f_read(&f, b, sizeof b - 1, &n);
    f_close(&f);
    b[n] = 0;
    for (char *l = b; *l; ) {
        char *e = l + strcspn(l, "\r\n"), *v;
        if (*e) *e++ = 0;
        if (*l != ';' && (v = strchr(l, '=')) != NULL) {
            *v++ = 0;
            if (same(l, "BAUD")) {
                uint32_t x = strtoul(v, NULL, 10);
                for (int i = 0; i < baud_count; i++) if (baud_list[i] == x) cfg_baud = x;
            } else if (same(l, "BRIGHT")) {
                int x = atoi(v);
                if (x >= 1 && x <= 10) cfg_bright = x;
            } else if (same(l, "DD0")) snprintf(want[0], NAME_MAX_, "%s", v);
            else if (same(l, "DD1")) snprintf(want[1], NAME_MAX_, "%s", v);
            else if (same(l, "DD0WP")) wp[0] = atoi(v) != 0;
            else if (same(l, "DD1WP")) wp[1] = atoi(v) != 0;
        }
        l = e;
    }
    for (int u = 0; u < TU_UNITS; u++)
        if (want[u][0] && !open_tape(u, want[u])) drive[u].wp = wp[u];
}

void app_set_baud(uint32_t baud)
{
    cfg_baud = baud;
    plat_set_baud(baud);
    tu58_reset();
    app_save();
}

void app_set_bright(int level)          // saved by the caller
{
    cfg_bright = level < 1 ? 1 : level > 10 ? 10 : level;
    plat_set_bright(cfg_bright);
}

// ---- card ---------------------------------------------------------------

static void card_in(void)
{
    FILINFO fi;
    uint32_t old = cfg_baud;
    card = CARD_BAD;
    if (f_mount(&fs, "", 1)) { trace("SD card: cannot mount\n"); return; }
    card = CARD_OK;
    strcpy(dir, !f_stat("TU58", &fi) && (fi.fattrib & AM_DIR) ? "TU58/" : "");
    load_ini();
    if (cfg_baud != old) plat_set_baud(cfg_baud);
    plat_set_bright(cfg_bright);
    trace("SD card ready, %d tapes\n", app_scan());
}

static void card_out(void)
{
    card = CARD_NONE;
    fmt_unit = -1;
    nfiles = 0;
    memset(drive, 0, sizeof drive);
    f_unmount("");
    trace("SD card removed\n");
}

void app_init(void)
{
    plat_set_baud(cfg_baud);
    plat_set_bright(cfg_bright);
    tu58_reset();
    if (plat_card_present()) { present = seen_present = true; card_in(); }
}

void app_poll(uint32_t ms)
{
    bool p = plat_card_present();
    if (p != seen_present) { seen_present = p; t_present = ms; }
    if (p != present && (!p || ms - t_present > 300)) {     // settle on insertion only
        present = p;
        if (p) card_in(); else card_out();
    }
    if (fmt_unit >= 0) fmt_step();
}
