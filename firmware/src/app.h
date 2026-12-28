// Cartridges, SD card and settings. Portable: uses only FatFs and plat_*().
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef APP_H
#define APP_H
#include <stdint.h>
#include <stdbool.h>
#include "tu58.h"

#define FW_VERSION  "1.0"
#define TAPE_BYTES  262144u     // 512 blocks of 512 bytes
#define NAME_MAX_   32          // file name, with the ending 0
#define FILES_MAX   200

typedef enum { CARD_NONE, CARD_BAD, CARD_OK } card_t;
typedef struct {
    bool     loaded;
    bool     wp;                // write protect chosen on the panel
    bool     ro;                // file is read-only
    uint32_t size;
    char     name[NAME_MAX_];
} drive_t;

extern card_t   card;
extern drive_t  drive[TU_UNITS];
extern uint32_t cfg_baud;
extern int      cfg_bright;     // 1 to 10
extern int      fmt_unit, fmt_done; // new tape: unit or -1, blocks written

extern const uint32_t baud_list[];
extern const int      baud_count;

void app_init(void);
void app_poll(uint32_t ms);

int         app_scan(void);     // reads the directory, returns the count
int         app_files(void);
const char *app_file(int i);

// These return NULL when it worked, or a short message for the screen
const char *app_load(int unit, const char *name);
const char *app_eject(int unit);
const char *app_toggle_wp(int unit);
const char *app_new_tape(int unit);
void        app_set_baud(uint32_t baud);
void        app_set_bright(int level);
void        app_save(void);

// Hardware layer -----------------------------------------------------------
bool plat_card_present(void);
bool plat_card_locked(void);    // LOCK tab on the SD card
void plat_set_baud(uint32_t baud);
void plat_set_bright(int level);
#endif
