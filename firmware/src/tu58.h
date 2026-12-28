// TU58 DECtape II, Radial Serial Protocol (RSP), device side.
// Portable C: no hardware access and no blocking calls.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TU58_H
#define TU58_H
#include <stdint.h>
#include <stdbool.h>

#define TU_UNITS   2
#define TU_BLOCK   512u
#define TU_BREAK   0x100        // pass this to tu58_rx() for a line BREAK

// End packet success codes
enum {
    TU_OK = 0, TU_PARTIAL = -2, TU_BADUNIT = -8, TU_NOCART = -9,
    TU_WPROT = -11, TU_DATAERR = -17, TU_BADOP = -48, TU_BADBLK = -55
};

typedef enum { OP_IDLE, OP_READ, OP_WRITE, OP_SEEK, OP_BOOT } tu_op;

// What the screen shows
typedef struct {
    tu_op    op;                // command in progress
    int      unit;              // unit of the last command
    unsigned block;             // tape position, 512-byte blocks
    bool     online;            // the host has talked to us
    int8_t   last_code;         // success code of the last end packet
    uint32_t commands, blocks_rd, blocks_wr, errors, breaks;
} tu_status;
extern tu_status tu;

void tu58_reset(void);                  // power-up state: announce with INITs
void tu58_rx(unsigned c, uint32_t ms);  // one received byte, or TU_BREAK
void tu58_poll(uint32_t ms);            // call often
bool tu58_busy(void);

// Supplied by the rest of the program ------------------------------------
int      tape_status(int unit);         // TU_OK or TU_NOCART
uint32_t tape_size(int unit);           // bytes
bool     tape_writable(int unit);
int      tape_read(int unit, uint32_t ofs, void *buf, unsigned len);
int      tape_write(int unit, uint32_t ofs, const void *buf, unsigned len);
int      tape_sync(int unit);           // data must be on the card on return

void     line_tx(const uint8_t *p, unsigned n); // queue, never blocks
unsigned line_tx_queued(void);          // bytes not sent yet
void     line_tx_abort(void);           // drop what is queued
void     line_tx_hold(bool hold);       // XOFF / XON
void     trace(const char *fmt, ...);
#endif
