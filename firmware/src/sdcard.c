// SD card over SPI, as the disk layer of FatFs. SDSC, SDHC and SDXC.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sdcard.h"
#include "ff.h"
#include "diskio.h"

#define R1_IDLE 0x01

static bool ready, block_addr;

static uint8_t get(void) { uint8_t b; sd_xfer(0, &b, 1); return b; }

static void release(void) { sd_select(false); get(); }  // 8 clocks free the data line

static bool wait_ready(uint32_t limit)
{
    uint32_t t = sd_ms();
    do if (get() == 0xFF) return true; while (sd_ms() - t < limit);
    return false;
}

// Leaves the card selected so that the caller can read more
static uint8_t cmd(uint8_t c, uint32_t arg)
{
    uint8_t f[6] = { (uint8_t)(0x40 | c), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16),
                     (uint8_t)(arg >> 8), (uint8_t)arg, 0x01 }, r = 0xFF;
    if (c == 0) f[5] = 0x95;            // only these two need a real CRC
    if (c == 8) f[5] = 0x87;
    release();
    sd_select(true);
    if (c && !wait_ready(500)) return 0xFF;
    sd_xfer(f, 0, 6);
    for (int i = 0; i < 10 && (r = get()) & 0x80; i++) ;
    return r;
}

static uint8_t acmd(uint8_t c, uint32_t arg)
{
    uint8_t r = cmd(55, 0);
    return r > R1_IDLE ? r : cmd(c, arg);
}

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv || !plat_card_present()) return STA_NOINIT | STA_NODISK;
    return (ready ? 0 : STA_NOINIT) | (plat_card_locked() ? STA_PROTECT : 0);
}

DSTATUS disk_initialize(BYTE pdrv)
{
    uint8_t r[4], ocr[4];
    uint32_t t;
    bool v2 = false;

    ready = false;
    if (pdrv || !plat_card_present()) return STA_NOINIT | STA_NODISK;
    sd_clock(false);
    sd_select(false);
    for (int i = 0; i < 12; i++) get(); // at least 74 clocks, deselected

    t = sd_ms();
    while (cmd(0, 0) != R1_IDLE)
        if (sd_ms() - t > 500) { release(); return STA_NOINIT; }
    if (cmd(8, 0x1AA) == R1_IDLE) {
        sd_xfer(0, r, 4);
        if ((r[2] & 0x0F) != 0x01 || r[3] != 0xAA) { release(); return STA_NOINIT; }
        v2 = true;
    }
    t = sd_ms();
    while (acmd(41, v2 ? 0x40000000 : 0) != 0)
        if (sd_ms() - t > 1500) { release(); return STA_NOINIT; }
    block_addr = false;
    if (v2) {
        if (cmd(58, 0)) { release(); return STA_NOINIT; }
        sd_xfer(0, ocr, 4);
        block_addr = ocr[0] & 0x40;
    }
    if (!block_addr && cmd(16, 512)) { release(); return STA_NOINIT; }
    release();
    sd_clock(true);
    ready = true;
    return disk_status(0);
}

static bool read1(uint8_t *to, uint32_t sector)
{
    uint8_t crc[2], tok;
    uint32_t t;
    if (cmd(17, block_addr ? sector : sector * 512)) return false;
    t = sd_ms();
    while ((tok = get()) == 0xFF)
        if (sd_ms() - t > 300) return false;
    if (tok != 0xFE) return false;
    sd_xfer(0, to, 512);
    sd_xfer(0, crc, 2);
    return true;
}

static bool write1(const uint8_t *from, uint32_t sector)
{
    static const uint8_t start[2] = { 0xFF, 0xFE };
    if (cmd(24, block_addr ? sector : sector * 512)) return false;
    sd_xfer(start, 0, 2);
    sd_xfer(from, 0, 512);
    sd_xfer(0, 0, 2);                   // CRC, not checked
    if ((get() & 0x1F) != 0x05) return false;
    if (!wait_ready(1000)) return false;
    return cmd(13, 0) == 0 && get() == 0;       // did the write succeed?
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    bool ok = true;
    if (disk_status(pdrv) & STA_NOINIT) return RES_NOTRDY;
    for (; count && ok; count--, sector++, buff += 512) {
        ok = false;
        for (int i = 0; i < 3 && !ok; i++) { ok = read1(buff, (uint32_t)sector); release(); }
    }
    return ok ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    bool ok = true;
    DSTATUS s = disk_status(pdrv);
    if (s & STA_NOINIT) return RES_NOTRDY;
    if (s & STA_PROTECT) return RES_WRPRT;
    for (; count && ok; count--, sector++, buff += 512) {
        ok = false;
        for (int i = 0; i < 3 && !ok; i++) { ok = write1(buff, (uint32_t)sector); release(); }
    }
    return ok ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd_, void *buff)
{
    bool ok;
    (void)buff;
    if (disk_status(pdrv) & STA_NOINIT) return RES_NOTRDY;
    if (cmd_ != CTRL_SYNC) return RES_PARERR;
    sd_select(true);
    ok = wait_ready(1000);
    release();
    return ok ? RES_OK : RES_ERROR;
}
