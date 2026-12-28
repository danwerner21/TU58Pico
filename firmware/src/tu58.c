// TU58 DECtape II, Radial Serial Protocol (RSP), device side.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tu58.h"
#include <string.h>

enum { F_NULL = 0, F_DATA = 1, F_CTRL = 2, F_INIT = 4, F_BOOT = 8,
       F_CONT = 16, F_XON = 17, F_XOFF = 19 };
enum { C_NOP = 0, C_INIT = 1, C_READ = 2, C_WRITE = 3, C_SEEK = 5,
       C_DIAG = 7, C_GETSTAT = 8, C_SETSTAT = 9, C_GETCHAR = 10, C_END = 64 };

#define MOD_128      0x80       // 128-byte block addressing
#define PKT_DATA     128
#define CMD_LEN      10
#define GAP_MS       2000       // longest pause inside a packet
#define QUIET_MS     50         // silence that ends a resync
#define ANNOUNCE_MS  100

typedef enum { S_IDLE, S_BOOTUNIT, S_CMDLEN, S_CMDBODY, S_SEND, S_SENDRAW,
               S_WFLAG, S_WLEN, S_WBODY, S_RESYNC } state_t;

tu_status tu;

static state_t  st;
static uint8_t  pkt[2 + PKT_DATA + 2];  // flag, length, body, checksum
static unsigned pn;                     // bytes in pkt[]
static uint8_t  last;                   // previous flag, to spot INIT INIT
static bool     announce, resync_init;
static uint32_t t_rx, t_ann;

// Transfer in progress
static uint8_t  op, unit;
static uint32_t base;                   // byte offset on the tape
static uint32_t want, done;             // bytes to move, bytes moved
static uint32_t padto;                  // size after zero fill (write)
static int      endcode;                // code to send when it completes
static uint8_t  blk[TU_BLOCK];
static unsigned bn;                     // bytes waiting in blk[] (write)
static uint32_t bofs;                   // tape offset held in blk[]
static bool     bvalid;                 // blk[] holds data for a read

static unsigned get16(const uint8_t *p) { return p[0] | p[1] << 8; }

static unsigned checksum(const uint8_t *p, unsigned n)
{
    uint32_t s = 0;
    for (unsigned i = 0; i < n; i++) {
        s += (i & 1) ? (uint32_t)p[i] << 8 : p[i];
        s = (s & 0xFFFF) + (s >> 16);
    }
    return s & 0xFFFF;
}

static void put1(uint8_t c) { line_tx(&c, 1); }

static void send_packet(uint8_t *p, unsigned body)      // p has room for +2
{
    unsigned c = checksum(p, body + 2);
    p[body + 2] = (uint8_t)c;
    p[body + 3] = (uint8_t)(c >> 8);
    line_tx(p, body + 4);
}

static void end_packet(int code, unsigned count)
{
    uint8_t e[14] = { F_CTRL, CMD_LEN, C_END, (uint8_t)code, unit };
    e[8] = (uint8_t)count;
    e[9] = (uint8_t)(count >> 8);
    send_packet(e, CMD_LEN);
    tu.last_code = (int8_t)code;
    if (code < 0) tu.errors++;
    trace("  end %d count %u\n", code, count);
    tu.op = OP_IDLE;
    st = S_IDLE;
    last = 0;
}

static void go_resync(bool send_init) { st = S_RESYNC; resync_init = send_init; }

static void abandon(void)
{
    st = S_IDLE;
    last = 0;
    tu.op = OP_IDLE;
    bvalid = false;
}

void tu58_reset(void)
{
    abandon();
    announce = true;
    tu.online = false;
    tu.last_code = 0;
    line_tx_abort();
    line_tx_hold(false);
}

bool tu58_busy(void) { return tu.op != OP_IDLE || st != S_IDLE; }

// ---- commands -----------------------------------------------------------

// Checks unit, cartridge and block. Returns TU_OK with base/want/endcode set.
static int set_up(unsigned mod, unsigned block, unsigned count)
{
    uint32_t bs = (mod & MOD_128) ? TU_BLOCK / 4 : TU_BLOCK, size;
    int r;
    if (unit >= TU_UNITS) return TU_BADUNIT;
    if ((r = tape_status(unit)) != TU_OK) return r;
    size = tape_size(unit);
    base = block * bs;
    if (base >= size) return TU_BADBLK;
    want = count;
    done = 0;
    endcode = TU_OK;
    if (count > size - base) {          // runs off the end of the tape
        want = size - base;
        endcode = TU_PARTIAL;
    }
    padto = (want + bs - 1) / bs * bs;
    if (padto > size - base) padto = size - base;
    tu.block = base / TU_BLOCK;
    return TU_OK;
}

static void next_data(void)             // ask for the next write packet
{
    put1(F_CONT);
    st = S_WFLAG;
    last = 0;
}

static void write_done(void)
{
    int r = TU_OK;
    if (padto > done) {                 // fill the last block with zeros
        unsigned n = (unsigned)(padto - done);
        while (n && r == TU_OK) {
            unsigned k = TU_BLOCK - bn < n ? TU_BLOCK - bn : n;
            memset(blk + bn, 0, k);
            bn += k; n -= k;
            if (bn == TU_BLOCK) {
                r = tape_write(unit, bofs, blk, bn);
                bofs += bn; bn = 0;
            }
        }
    }
    if (r == TU_OK && bn) r = tape_write(unit, bofs, blk, bn);
    if (r == TU_OK) r = tape_sync(unit);
    tu.blocks_wr += (padto + TU_BLOCK - 1) / TU_BLOCK;
    end_packet(r == TU_OK ? endcode : r, r == TU_OK ? done : 0);
}

static void command(void)
{
    unsigned mod = pkt[3], count = get16(pkt + 8), block = get16(pkt + 10);
    int r;

    op = pkt[2];
    unit = pkt[4];
    tu.commands++;
    if (unit < TU_UNITS) tu.unit = unit;
    trace("cmd %u unit %u block %u count %u mod %u\n", op, unit, block, count, mod);
    bvalid = false;

    switch (op) {
    case C_NOP: case C_INIT: case C_DIAG: case C_GETSTAT: case C_SETSTAT:
        end_packet(TU_OK, 0);
        break;
    case C_GETCHAR: {                   // all zero: a plain RSP drive, no MRSP
        uint8_t d[2 + 24 + 2] = { F_DATA, 24 };
        send_packet(d, 24);
        abandon();
        break;
    }
    case C_SEEK:
        r = set_up(mod, block, 0);
        end_packet(r, 0);
        break;
    case C_READ:
        if ((r = set_up(mod, block, count)) != TU_OK) { end_packet(r, 0); break; }
        tu.op = OP_READ;
        st = S_SEND;
        last = 0;
        break;
    case C_WRITE:
        if ((r = set_up(mod, block, count)) != TU_OK) { end_packet(r, 0); break; }
        if (!tape_writable(unit)) { end_packet(TU_WPROT, 0); break; }
        if (!want) { end_packet(TU_OK, 0); break; }
        tu.op = OP_WRITE;
        bn = 0;
        bofs = base;
        next_data();
        break;
    default:
        end_packet(TU_BADOP, 0);
    }
}

static void write_packet(void)          // a complete data packet has arrived
{
    unsigned n = pkt[1], i = 0;
    if (checksum(pkt, n + 2) != get16(pkt + 2 + n)) {
        end_packet(TU_DATAERR, 0);
        return;
    }
    if (n > want - done) n = (unsigned)(want - done);   // past end of tape
    while (i < n) {
        unsigned k = TU_BLOCK - bn < n - i ? TU_BLOCK - bn : n - i;
        memcpy(blk + bn, pkt + 2 + i, k);
        bn += k; i += k;
        if (bn == TU_BLOCK) {
            int r = tape_write(unit, bofs, blk, bn);
            if (r != TU_OK) { end_packet(r, 0); return; }
            bofs += bn; bn = 0;
        }
    }
    done += n;
    tu.block = (base + done - 1) / TU_BLOCK;
    if (done >= want) write_done(); else next_data();
}

static int fetch(uint32_t ofs, uint8_t *to, unsigned n) // read through blk[]
{
    while (n) {
        uint32_t b = ofs & ~(uint32_t)(TU_BLOCK - 1);
        unsigned at = (unsigned)(ofs - b), k = TU_BLOCK - at < n ? TU_BLOCK - at : n;
        if (!bvalid || bofs != b) {
            uint32_t left = tape_size(unit) - b;
            int r = tape_read(unit, b, blk, left < TU_BLOCK ? (unsigned)left : TU_BLOCK);
            bvalid = r == TU_OK;
            bofs = b;
            if (r != TU_OK) return r;
            tu.blocks_rd++;
        }
        memcpy(to, blk + at, k);
        to += k; ofs += k; n -= k;
    }
    return TU_OK;
}

static void send_more(void)             // read and boot: as room allows
{
    while (st == S_SEND || st == S_SENDRAW) {
        uint8_t d[2 + PKT_DATA + 2];
        unsigned n = want - done < PKT_DATA ? (unsigned)(want - done) : PKT_DATA;
        int r;
        if (line_tx_queued() > PKT_DATA) return;    // stay one packet ahead
        if (!n) {
            if (st == S_SENDRAW) abandon(); else end_packet(endcode, done);
            return;
        }
        if ((r = fetch(base + done, d + 2, n)) != TU_OK) {
            if (st == S_SENDRAW) { tu.errors++; abandon(); } else end_packet(r, done);
            return;
        }
        tu.block = (base + done) / TU_BLOCK;
        if (st == S_SENDRAW) line_tx(d + 2, n);
        else { d[0] = F_DATA; d[1] = (uint8_t)n; send_packet(d, n); }
        done += n;
    }
}

// ---- received bytes -----------------------------------------------------

static bool common_flag(uint8_t c)      // flags that mean the same in any state
{
    switch (c) {
    case F_XOFF: line_tx_hold(true);  last = 0; return true;
    case F_XON:
    case F_CONT: line_tx_hold(false); last = 0; return true;
    case F_INIT:
        if (last == F_INIT) {
            line_tx_abort();
            line_tx_hold(false);
            abandon();
            put1(F_CONT);
        } else last = F_INIT;
        return true;
    case F_NULL: return true;           // a BREAK can also look like this
    }
    last = 0;
    return false;
}

void tu58_rx(unsigned c, uint32_t ms)
{
    uint8_t b = (uint8_t)c;
    t_rx = ms;
    if (announce) { announce = false; }
    tu.online = true;

    if (c & TU_BREAK) {
        line_tx_abort();
        line_tx_hold(false);
        abandon();
        tu.breaks++;
        return;
    }
    switch (st) {
    case S_IDLE:
        if (common_flag(b)) break;
        pkt[0] = b;
        if (b == F_CTRL) st = S_CMDLEN;
        else if (b == F_BOOT) st = S_BOOTUNIT;
        else if (b == F_DATA) go_resync(true);
        break;                          // anything else is line noise
    case S_BOOTUNIT:
        unit = b;
        trace("boot unit %u\n", unit);
        if (set_up(0, 0, TU_BLOCK) == TU_OK) {
            tu.unit = unit;
            tu.op = OP_BOOT;
            tu.commands++;
            bvalid = false;
            st = S_SENDRAW;
        } else { tu.errors++; abandon(); }
        break;
    case S_CMDLEN:
        pkt[1] = b;
        pn = 2;
        if (b == CMD_LEN) st = S_CMDBODY; else go_resync(true);
        break;
    case S_CMDBODY:
        pkt[pn++] = b;
        if (pn < CMD_LEN + 4) break;
        if (checksum(pkt, CMD_LEN + 2) == get16(pkt + CMD_LEN + 2)) command();
        else { unit = pkt[4]; end_packet(TU_DATAERR, 0); }
        break;
    case S_SEND:
    case S_SENDRAW:
        common_flag(b);
        break;
    case S_WFLAG:
        if (common_flag(b)) break;
        pkt[0] = b;
        if (b == F_DATA) st = S_WLEN;
        else if (b == F_CTRL) { tu.op = OP_IDLE; st = S_CMDLEN; }   // host gave up
        break;
    case S_WLEN:
        pkt[1] = b;
        pn = 2;
        if (b && b <= PKT_DATA) st = S_WBODY;
        else { end_packet(TU_DATAERR, 0); go_resync(false); }
        break;
    case S_WBODY:
        pkt[pn++] = b;
        if (pn == pkt[1] + 4u) write_packet();
        break;
    case S_RESYNC:
        if (b == F_INIT && last == F_INIT) common_flag(b);
        else last = b;
        break;
    }
}

void tu58_poll(uint32_t ms)
{
    send_more();
    switch (st) {
    case S_BOOTUNIT: case S_CMDLEN: case S_CMDBODY: case S_WLEN: case S_WBODY:
        if (ms - t_rx > GAP_MS) { tu.errors++; abandon(); }
        break;
    case S_RESYNC:
        if (ms - t_rx > QUIET_MS) {
            static const uint8_t ii[2] = { F_INIT, F_INIT };
            if (resync_init) line_tx(ii, 2);
            abandon();
        }
        break;
    default: break;
    }
    if (announce && ms - t_ann >= ANNOUNCE_MS) {
        t_ann = ms;
        put1(F_INIT);
    }
}
