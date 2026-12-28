// Runs the firmware's own code on a PC, with a simulated SPI SD card.
//   host test            protocol, SD card and menu checks
//   host shots DIR       writes the screens as PPM pictures
//   host serve PORT IMG  connects to a SIMH telnet line; IMG is a card image
// The card image is a raw FAT file system, see mkcard.py.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <winsock2.h>
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef RGB
#include "gfx.h"
#include "ui.h"
#include "app.h"
#include "sdcard.h"
#include "ff.h"

static uint32_t clk; static bool real_time, verbose;
static uint32_t now(void) { return real_time ? GetTickCount() : clk; }
uint32_t sd_ms(void) { if (!real_time) { static int n; if (++n % 64 == 0) clk++; } return now(); }
void trace(const char *f, ...) { va_list a; if (!verbose) return; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }

// ---- simulated SD card, SPI mode ----------------------------------------
static uint8_t *disk; static uint32_t sectors;
static struct { bool sel, app, idle, sdsc, inited, dead; int init_left; uint8_t c[6]; int cn;
    uint8_t out[600]; int on, oi; int wr; uint32_t wsec; uint8_t wb[514]; int wn; int busy;
    int fail_reads, slow_clock_errors; bool fast; long reads, writes; } sd;
static bool present = true, locked;
bool plat_card_present(void) { return present; }
bool plat_card_locked(void) { return locked; }
void sd_clock(bool f) { sd.fast = f; }
void sd_select(bool on) { sd.sel = on; if (!on) { sd.cn = 0; sd.on = sd.oi = 0; sd.wr = 0; } }
static void q(uint8_t b) { sd.out[sd.on++] = b; }
static void card_cmd(void)
{
    uint8_t c = sd.c[0] & 0x3F; uint32_t a = sd.c[1] << 24 | sd.c[2] << 16 | sd.c[3] << 8 | sd.c[4];
    bool app = sd.app; uint8_t idle = sd.idle ? 1 : 0;
    sd.on = sd.oi = 0; sd.app = false; q(0xFF);                 // Ncr
    if (c == 0) { if (sd.c[5] != 0x95) { q(0x09); return; } sd.idle = true; sd.inited = false; sd.init_left = 5; q(1); return; }
    if (sd.fast && !sd.inited) sd.slow_clock_errors++;
    if (c == 8) { if (sd.sdsc) { q(5); return; } if (sd.c[5] != 0x87) { q(9); return; } q(1); q(0); q(0); q(1); q((uint8_t)a); return; }
    if (c == 55) { sd.app = true; q(idle); return; }
    if (app && c == 41) { if (!sd.sdsc && !(a >> 30 & 1)) { q(1); return; }
        if (sd.init_left-- > 0) { q(1); return; } sd.idle = false; sd.inited = true; q(0); return; }
    if (c == 58) { q(idle); q(sd.sdsc ? 0x80 : 0xC0); q(0xFF); q(0x80); q(0); return; }
    if (!sd.inited) { q(idle | 4); return; }
    if (c == 16) { q(a == 512 ? 0 : 0x40); return; }
    if (c == 13) { q(0); q(0); return; }
    if (c == 17 || c == 24) {
        if (sd.sdsc) { if (a % 512) { q(0x20); return; } a /= 512; }
        if (a >= sectors) { q(0x40); return; }
        q(0);
        if (c == 17) { sd.reads++; q(0xFF); q(0xFF); if (sd.fail_reads) { sd.fail_reads--; q(0x08); return; }
            q(0xFE); memcpy(sd.out + sd.on, disk + (size_t)a * 512, 512); sd.on += 512; q(0x12); q(0x34); }
        else { sd.wr = 1; sd.wsec = a; }
        return;
    }
    q(4);
}
static uint8_t card_byte(uint8_t in)
{
    uint8_t o = 0xFF;
    if (!sd.sel || !present || sd.dead) return 0xFF;
    if (sd.oi < sd.on) { o = sd.out[sd.oi++]; if (sd.oi == sd.on && sd.wr == 1) sd.wr = 2; return o; }
    if (sd.busy) { sd.busy--; return 0; }
    if (sd.wr == 2) { if (in == 0xFE) { sd.wr = 3; sd.wn = 0; } return 0xFF; }
    if (sd.wr == 3) { sd.wb[sd.wn++] = in;
        if (sd.wn == 514) { memcpy(disk + (size_t)sd.wsec * 512, sd.wb, 512); sd.writes++; sd.wr = 0; sd.on = sd.oi = 0; q(0xE5); sd.busy = 20; }
        return 0xFF; }
    if (sd.cn == 0 && (in & 0xC0) != 0x40) return 0xFF;
    sd.c[sd.cn++] = in; if (sd.cn == 6) { sd.cn = 0; card_cmd(); }
    return o;
}
void sd_xfer(const uint8_t *t, uint8_t *r, unsigned n)
{ for (unsigned i = 0; i < n; i++) { uint8_t b = card_byte(t ? t[i] : 0xFF); if (r) r[i] = b; } }
static void load_card(const char *f)
{
    FILE *h = fopen(f, "rb"); long n; if (!h) { printf("no %s\n", f); exit(2); }
    fseek(h, 0, SEEK_END); n = ftell(h); rewind(h); free(disk); disk = malloc(n); fread(disk, 1, n, h); fclose(h); sectors = n / 512;
}
static void save_card(const char *f) { FILE *h = fopen(f, "wb"); fwrite(disk, 512, sectors, h); fclose(h); }

// ---- serial line --------------------------------------------------------
static uint8_t tx[1 << 20]; static unsigned txn; static SOCKET sk = INVALID_SOCKET; static uint32_t set_baud; static bool hold;
void line_tx(const uint8_t *p, unsigned n)
{
    if (sk != INVALID_SOCKET) { static uint8_t b[600]; unsigned k = 0;
        for (unsigned i = 0; i < n; i++) { b[k++] = p[i]; if (p[i] == 255) b[k++] = 255; }
        send(sk, (char *)b, k, 0); return; }
    memcpy(tx + txn, p, n); txn += n;
}
unsigned line_tx_queued(void) { return 0; }
void line_tx_abort(void) { }
void line_tx_hold(bool h) { hold = h; }
void plat_set_baud(uint32_t b) { set_baud = b; }
void plat_set_bright(int l) { (void)l; }

// ---- pictures -----------------------------------------------------------
static void shot(const char *dir, const char *name)
{
    char p[300]; FILE *f; sprintf(p, "%s/%s.ppm", dir, name); f = fopen(p, "wb"); fprintf(f, "P6 160 80 255\n");
    ui_draw(clk);
    for (int y = 0; y < 80; y++) for (int x = 0; x < 160; x++) { unsigned v = fb[y][x];
        fputc((v >> 11) * 255 / 31, f); fputc((v >> 5 & 63) * 255 / 63, f); fputc((v & 31) * 255 / 31, f); }
    fclose(f);
}
static void key(key_id k) { clk += 100; ui_key(k, clk); }
static void run(int ms) { while (ms-- > 0) { clk++; tu58_poll(clk); app_poll(clk); } }

// ---- host side of the protocol, written from the packet format ------------
static void host_bytes(const uint8_t *p, int n) { while (n--) { clk++; tu58_rx(*p++, clk); tu58_poll(clk); } }
static void sum(uint8_t *p, int n)
{ unsigned s = 0; for (int i = 0; i < n; i += 2) { s += p[i] | (i + 1 < n ? p[i + 1] << 8 : 0); if (s > 65535) s -= 65535; } p[n] = s & 255; p[n + 1] = s >> 8; }
static void host_cmd(int op, int mod, int un, int cnt, int blk)
{ uint8_t p[14] = { 2, 10, (uint8_t)op, (uint8_t)mod, (uint8_t)un, 0, 0, 0, (uint8_t)cnt, (uint8_t)(cnt >> 8), (uint8_t)blk, (uint8_t)(blk >> 8) }; sum(p, 12); txn = 0; host_bytes(p, 14); }
static uint8_t got[300000]; static int gotn, endc, endcount;
static bool collect(void)       // parse everything sent: data packets, then one end packet
{
    unsigned i = 0; gotn = 0; endc = 99;
    while (i < txn) { uint8_t c[2]; int n = tx[i + 1]; uint8_t t[140];
        if (tx[i] == 16) { i++; continue; }
        if (tx[i] != 1 && tx[i] != 2) return false;
        memcpy(t, tx + i, n + 2); sum(t, n + 2); memcpy(c, t + n + 2, 2);
        if (memcmp(c, tx + i + n + 2, 2)) return false;
        if (tx[i] == 1) { memcpy(got + gotn, tx + i + 2, n); gotn += n; }
        else { if (tx[i + 2] != 64 || n != 10) return false; endc = (int8_t)tx[i + 3]; endcount = tx[i + 8] | tx[i + 9] << 8; }
        i += n + 4; }
    return true;
}
static int fails, checks;
static void ok(bool c, const char *w) { checks++; if (!c) { fails++; printf("FAIL %s (end %d count %d got %d tx %u)\n", w, endc, endcount, gotn, txn); } }
static void do_write(int un, int mod, int blk, const uint8_t *d, int cnt)
{
    host_cmd(3, mod, un, cnt, blk);
    while (cnt > 0 && txn && tx[txn - 1] == 16 && txn < 3) { uint8_t p[132]; int n = cnt > 128 ? 128 : cnt;
        p[0] = 1; p[1] = (uint8_t)n; memcpy(p + 2, d, n); sum(p, n + 2); txn = 0; host_bytes(p, n + 4); d += n; cnt -= n; }
    run(3);
}
static uint8_t *file_on_card(const char *n, uint32_t *len)
{ FIL f; UINT r; static uint8_t b[262144]; *len = 0; if (f_open(&f, n, FA_READ)) return b; f_read(&f, b, sizeof b, &r); f_close(&f); *len = r; return b; }

static void tests(const char *img)
{
    static uint8_t ref[262144], pat[262144]; uint32_t n; uint8_t b2[2] = { 4, 4 }, x;
    for (int sdsc = 0; sdsc < 2; sdsc++) {
        load_card(img); memset(&sd, 0, sizeof sd); sd.sdsc = sdsc; card = CARD_NONE; memset(drive, 0, sizeof drive);
        app_init(); ok(card == CARD_OK, "mount"); ok(sd.slow_clock_errors == 0, "init clock slow"); ok(app_scan() >= 3, "scan");
    }
    for (int i = 0; i < app_files(); i++) ok(strcmp(app_file(i), "BIGDISK.DSK") && strcmp(app_file(i), "NOTES.TXT"), "filter");
    txn = 0; run(350); ok(txn == 3 && tx[0] == 4 && !tu.online, "announces with INIT");
    txn = 0; host_bytes(b2, 2); ok(txn == 1 && tx[0] == 16 && tu.online, "INIT INIT -> CONT");
    txn = 0; run(500); ok(txn == 0, "announcing stops");
    host_cmd(2, 0, 0, 512, 0); run(2); collect(); ok(endc == -9, "no cartridge");
    ok(!app_load(0, "RT11.DSK"), "load"); ok(app_load(1, "RT11.DSK") != NULL, "same tape twice refused"); ok(!app_load(1, "XXDP25.DSK"), "load 2");
    memcpy(ref, file_on_card("RT11.DSK", &n), 262144); ok(n == 262144, "tape size");
    host_cmd(2, 0, 0, 0xFE00, 0); run(5); ok(collect() && endc == 0 && endcount == 0xFE00 && gotn == 0xFE00 && !memcmp(got, ref, gotn), "read 127 blocks");
    host_cmd(2, 0, 0, 700, 511); run(2); ok(collect() && endc == -2 && endcount == 512 && gotn == 512 && !memcmp(got, ref + 511 * 512, 512), "read past the end");
    host_cmd(2, 0x80, 0, 300, 5); run(2); ok(collect() && endc == 0 && gotn == 300 && !memcmp(got, ref + 640, 300), "128-byte addressing");
    host_cmd(2, 0, 0, 512, 512); run(2); ok(collect() && endc == -55, "bad block");
    host_cmd(2, 0, 2, 512, 0); run(2); ok(collect() && endc == -8, "bad unit");
    host_cmd(77, 0, 0, 0, 0); run(2); ok(collect() && endc == -48, "bad opcode");
    host_cmd(5, 0, 1, 0, 100); run(2); ok(collect() && endc == 0 && tu.block == 100, "seek");
    host_cmd(8, 0, 0, 0, 0); ok(collect() && endc == 0, "get status"); host_cmd(7, 0, 0, 0, 0); ok(collect() && endc == 0, "diagnose");
    host_cmd(10, 0, 0, 0, 0); ok(collect() && gotn == 24 && endc == 99, "characteristics");
    { uint8_t p[14] = { 2, 10, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 1, 1 }; txn = 0; host_bytes(p, 14); ok(collect() && endc == -17, "bad command checksum"); }
    { uint8_t p[2] = { 8, 0 }; txn = 0; host_bytes(p, 2); run(5); ok(txn == 512 && !memcmp(tx, ref, 512), "boot block"); }
    { uint8_t p[2] = { 8, 5 }; txn = 0; host_bytes(p, 2); run(5); ok(txn == 0 && !tu58_busy(), "boot from a bad unit"); }
    for (int i = 0; i < 262144; i++) pat[i] = (uint8_t)(rand() >> 4);
    do_write(0, 0, 300, pat, 2560); ok(collect() && endc == 0 && endcount == 2560, "write 5 blocks"); memcpy(ref + 300 * 512, pat, 2560);
    do_write(0, 0, 310, pat, 700); ok(collect() && endc == 0 && endcount == 700, "short write"); memset(ref + 310 * 512, 0, 1024); memcpy(ref + 310 * 512, pat, 700);
    do_write(0, 0x80, 1281, pat, 130); ok(collect() && endc == 0, "short 128-byte write"); memset(ref + 1281 * 128, 0, 256); memcpy(ref + 1281 * 128, pat, 130);
    do_write(0, 0, 511, pat, 512); ok(collect() && endc == 0, "last block"); memcpy(ref + 511 * 512, pat, 512);
    do_write(0, 0, 511, pat + 9, 1024); ok(collect() && endc == -2 && endcount == 512, "write past the end"); memcpy(ref + 511 * 512, pat + 9, 512);
    ok(!memcmp(file_on_card("RT11.DSK", &n), ref, 262144), "tape file matches after the writes");
    { uint8_t p[6] = { 1, 2, 7, 7, 0, 0 }; host_cmd(3, 0, 0, 512, 20); txn = 0; host_bytes(p, 6); ok(collect() && endc == -17, "bad data checksum"); }
    host_cmd(3, 0, 0, 1024, 20); txn = 0; host_bytes(b2, 2); ok(txn == 1 && tx[0] == 16 && !tu58_busy(), "INIT INIT stops a write");
    host_cmd(3, 0, 0, 1024, 20); { uint8_t p[9] = { 1, 128 }; host_bytes(p, 9); } ok(tu58_busy(), "write in progress"); tu58_rx(TU_BREAK, ++clk); ok(!tu58_busy() && tu.breaks == 1, "BREAK stops a write");
    host_cmd(3, 0, 0, 1024, 20); { uint8_t p[9] = { 1, 128 }; host_bytes(p, 9); } run(2100); ok(!tu58_busy(), "half a packet times out");
    ok(!memcmp(file_on_card("RT11.DSK", &n), ref, 262144), "stopped writes changed nothing");
    x = 1; txn = 0; host_bytes(&x, 1); for (int i = 0; i < 131; i++) { x = 2; host_bytes(&x, 1); } run(60); ok(txn == 2 && tx[0] == 4 && tx[1] == 4 && !tu58_busy(), "stray data packet is skipped, then INIT INIT");
    app_toggle_wp(0); do_write(0, 0, 0, pat, 512); ok(collect() && endc == -11, "write protect"); app_toggle_wp(0);
    locked = true; do_write(0, 0, 0, pat, 512); ok(collect() && endc == -11, "SD LOCK tab"); ok(app_new_tape(1) != NULL, "no new tape when locked"); locked = false;
    sd.fail_reads = 2; host_cmd(2, 0, 0, 512, 40); run(2); ok(collect() && endc == 0 && !memcmp(got, ref + 40 * 512, 512), "read retry");
    sd.fail_reads = 3; host_cmd(2, 0, 0, 512, 60); run(2); ok(collect() && endc == -17, "read error is reported"); sd.fail_reads = 0;
    app_load(0, "RT11.DSK");
    ok(!app_new_tape(1), "new tape"); run(200); ok(fmt_unit < 0 && !strcmp(drive[1].name, "TAPE01.DSK") && drive[1].size == 262144, "new tape loaded");
    host_cmd(2, 0, 1, 1024, 500); run(2); ok(collect() && endc == 0 && !got[0] && !got[1023], "new tape reads as zeros");
    app_set_baud(38400); app_toggle_wp(1);
    present = false; run(5); ok(card == CARD_NONE, "card removed"); host_cmd(2, 0, 0, 512, 0); run(2); ok(collect() && endc == -9, "no card -> no cartridge");
    cfg_baud = 9600; present = true; sd.idle = false; sd.inited = false; run(400);
    ok(card == CARD_OK && cfg_baud == 38400 && set_baud == 38400 && !strcmp(drive[0].name, "RT11.DSK") && !strcmp(drive[1].name, "TAPE01.DSK") && drive[1].wp && !drive[0].wp, "settings come back");
    sd.dead = true; host_cmd(2, 0, 0, 512, 77); run(2); ok(collect() && endc == -17, "dead card gives an error"); sd.dead = false;
    printf("%d checks, %d failed\n", checks, fails);
}

static void shots(const char *img, const char *dir)
{
    static uint8_t z[2048]; uint8_t b2[2] = { 4, 4 };
    clk = 1000; ui_init(clk); shot(dir, "splash"); clk += 2500;
    present = false; app_init(); shot(dir, "nocard"); present = true;
    load_card(img); run(400); shot(dir, "empty");
    host_bytes(b2, 2); app_load(0, "RT11.DSK"); app_load(1, "WORK.DSK"); clk += 500; shot(dir, "ready");
    tu.op = OP_READ; tu.unit = 0; tu.block = 137; clk += 130; shot(dir, "read");
    tu.op = OP_WRITE; tu.unit = 1; tu.block = 302; clk += 100; shot(dir, "write"); tu.op = OP_IDLE; clk += 600;
    app_toggle_wp(0); shot(dir, "protect"); app_toggle_wp(0);
    key(K_DD1); shot(dir, "pick"); key(K_UP); key(K_UP); key(K_UP); key(K_UP); key(K_UP); shot(dir, "pick_top"); key(K_DD1);
    key(K_ENTER); shot(dir, "setup"); key(K_DD0);
    do_write(1, 0, 3, z, 2048); host_cmd(2, 0, 0, 512, 0); run(3); key(K_UP); shot(dir, "line"); key(K_UP);
    app_new_tape(1); run(38); clk += 500; shot(dir, "newtape"); run(100);
    ui_message(app_load(1, "RT11.DSK"), clk); shot(dir, "message");
}

static void serve(int port, const char *img, const char *t0, const char *t1)
{
    WSADATA w; struct sockaddr_in a = { 0 }; int iac = 0, lastdraw = 0; u_long nb = 1; uint8_t hello[6] = { 255, 251, 0, 255, 253, 0 };
    real_time = verbose = true; load_card(img); WSAStartup(0x202, &w);
    app_init(); ui_init(now()); app_load(0, t0); app_load(1, t1); app_scan();
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; ; i++) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); if (!connect(s, (void *)&a, sizeof a)) { sk = s; break; } closesocket(s); Sleep(300); if (i > 100) exit(3); }
    { int one = 1; setsockopt(sk, IPPROTO_TCP, TCP_NODELAY, (char *)&one, 4); }
    send(sk, (char *)hello, 6, 0); ioctlsocket(sk, FIONBIO, &nb); printf("connected\n"); fflush(stdout);
    for (;;) { uint8_t b[512]; int n = recv(sk, (char *)b, sizeof b, 0);
        if (n == 0 || (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK)) break;
        for (int i = 0; i < n; i++) { if (iac == 1) { iac = b[i] == 255 ? 0 : b[i] >= 251 && b[i] <= 254 ? 2 : 0; if (b[i] != 255) continue; }
            else if (iac == 2) { iac = 0; continue; } else if (b[i] == 255) { iac = 1; continue; } tu58_rx(b[i], now()); }
        tu58_poll(now()); app_poll(now()); if ((int)now() - lastdraw > 80) { lastdraw = now(); ui_draw(now()); }
        if (n <= 0) Sleep(1); }
    sk = INVALID_SOCKET; save_card(img); printf("card saved: %ld reads %ld writes\n", sd.reads, sd.writes);
}

int main(int c, char **v)
{
    if (c > 2 && !strcmp(v[1], "test")) { tests(v[2]); return fails != 0; }
    if (c > 3 && !strcmp(v[1], "shots")) { shots(v[2], v[3]); return 0; }
    if (c > 5 && !strcmp(v[1], "serve")) { serve(atoi(v[2]), v[3], v[4], v[5]); return 0; }
    puts("host test CARD | shots CARD DIR | serve PORT CARD TAPE0 TAPE1"); return 1;
}
