# TU58 emulator for the desktop

A small box that behaves like DEC's **TU58 DECtape II** drive. It plugs into a PDP-11 serial port and serves tape images from a full-size SD card. A Raspberry Pi Pico runs it, with a colour display and five buttons on the front.

![The case](images/case_front.png)

**Status, 2026-12-27: design complete, nothing built yet.** The firmware compiles and works in simulation ([what was tested](#what-has-been-tested)). It has not run on a real Pico, the boards are routed but not made, and the case has not been printed.

| Folder | Contents |
|---|---|
| [firmware/](firmware/) | C source, ready-built `.uf2` files, PC test program |
| [hardware/](hardware/) | KiCad 10 projects: schematics, routed boards, PDFs and gerbers |
| [case/](case/) | Example case for OpenSCAD |
| [images/](images/) | Pictures used in this document |

## Requirements

| # | Requirement | How it is met |
|---|---|---|
| 1 | Work with unmodified PDP-11 software | Speaks the TU58's serial protocol. RT-11 and XXDP see `DD0:` and `DD1:` |
| 2 | Two drives | DD0 and DD1, each with its own image and write protect |
| 3 | Raspberry Pi Pico controller | Pico, or Pico 2 with its own `.uf2` |
| 4 | Full-size SD card | SDSC, SDHC and SDXC cards, formatted FAT16, FAT32 or exFAT |
| 5 | Colour display | 0.96" SPI TFT, 80 x 160 pixels, ST7735S controller |
| 6 | Used without a PC | Choose, eject, protect and create tapes from the front panel |
| 7 | Look like a vintage desktop drive | Display, buttons and card slot on the front of a printed case |
| 8 | Safe with a 5 V PDP-11 | Level shifting both ways |
| 9 | No finished write is lost | Data is on the card before the PDP-11 is told that the write succeeded |

## Screens

These pictures were drawn by the firmware's own screen code, enlarged three times.

| | |
|---|---|
| ![](images/screen_splash.png) | **Power-on.** Shown for two seconds. |
| ![](images/screen_ready.png) | **Ready.** Amber is always DD0 and teal is always DD1, on the screen and on the buttons. The number is the tape position in blocks. The green lamp means that the PDP-11 has talked to the drive. |
| ![](images/screen_read.png) | **Reading.** The active drive is outlined, its reels turn, and tape moves from one reel to the other as the block number rises. |
| ![](images/screen_write.png) | **Writing.** The square turns red. |
| ![](images/screen_protect.png) | **Write protected.** |
| ![](images/screen_empty.png) | **No cartridges yet.** |
| ![](images/screen_pick.png) | **Choosing a tape,** after pressing DD1. |
| ![](images/screen_pick_top.png) | **The same list, scrolled up,** with the eject, write protect and new tape actions. |
| ![](images/screen_newtape.png) | **Making a blank tape.** |
| ![](images/screen_message.png) | **A refused action.** One tape cannot be in both drives. |
| ![](images/screen_setup.png) | **Setup.** |
| ![](images/screen_line.png) | **Serial line page,** for bring-up and fault finding. |
| ![](images/screen_nocard.png) | **No SD card.** |

## Using it

### Prepare a card

1. Format the card as FAT32. A new card is normally usable as it is.
2. Copy the tape images to the top folder, or to a folder named `TU58`. If that folder exists, only it is used.
3. Insert the card with its **label facing down**. The socket is a reverse type, the same as on the DISKEmu64 card. Push it in until it clicks, and push again to release it.

The list shows files ending in `.DSK`, `.IMG`, `.DD` or `.TU58` that are no larger than a tape: 262,144 bytes (512 blocks of 512 bytes). Larger disk images are left out. Names may have up to 31 characters.

### Buttons

| Button | Ready screen | In a list or in setup |
|---|---|---|
| **DD0**, **DD1** | Open that drive's tape list | Same drive again: go back. Other drive: switch to its list |
| **UP**, **DOWN** | Switch to the serial line page and back | Move. Hold to repeat |
| **ENTER** | Open setup | Select, or change the value |

The menus close by themselves after 30 seconds. The tapes, write protect settings, speed and brightness are kept in `TU58.INI` on the card, which you can also edit on a PC.

### Boot a PDP-11 from it

For the CPU V2-3TH and PDP11PC boards:

1. Connect the box as described in [Connecting to the PDP-11](#connecting-to-the-pdp-11).
2. Set the same speed on both sides. On the CPU board, J11 sets the second port. The box starts at 9600 baud.
3. Load an RT-11 or XXDP tape in DD0. Leave it **write enabled** for RT-11, which rewrites one of its own blocks at start-up.
4. Enter the boot loader in ODT, as described in the README of `PDP11-disk-images`. `2000G` boots DD0 and `2020G` boots DD1.

A new blank tape holds only zeros. Prepare it in RT-11 with `INITIALIZE DD1:`.

At 9600 baud, reading a whole tape takes about five minutes. At 38400 it takes a little over one.

### Good to know

- Wait for READY before you remove the card or switch off. An interrupted write can leave a file half updated, as on a real drive.
- The PDP-11 is not told when you change a tape. Finish what you were doing with the old one first.

## Hardware

There are two boards, joined by a 14-way ribbon cable: the main board lies flat in the case, and the front panel board stands behind the bezel. You can also build a first version on a breadboard with a ready-made SD module.

![Main board schematic](images/TU58-main.svg)

![Front panel schematic](images/TU58-panel.svg)

Schematic PDFs: [main board](hardware/TU58-main/SchematicV1.0.pdf), [front panel](hardware/TU58-panel/schematicV1.0.pdf). Board PDFs: [main board](hardware/TU58-main/pcbV1.0.pdf), [front panel](hardware/TU58-panel/PCBV1.0.pdf). Both pass KiCad's electrical rules check without errors or warnings.

### Design choices

- **Serial levels.** The PDP-11 side uses 5 V TTL, and the Pico's inputs must stay near 3.3 V. One 74AHCT125 handles both directions. Its inputs accept TTL levels, so it also works if the PDP-11's output does not reach 5 V. R3 and R4 then divide its output for the Pico. Use an **HCT or AHCT** part; plain HC is not suitable.
- **Idle line.** R2 and R5 hold the lines at the idle level when nothing drives them. Otherwise an unplugged cable would look like an endless BREAK.
- **PDP-11 switched off.** R1 limits the current that the box can push into an unpowered PDP-11 to about 5 mA.
- **Power.** The box runs from the PDP-11's +5 V or from the Pico's USB socket. Two diodes keep them apart, so both may be connected. Allow 500 mA on the 5 V supply.
- **SD socket.** This is the Hirose DM1B-DSF-PEJ(92) that the DISKEmu64 card uses, with your existing `Custom` symbol and footprint. It has card-detect and LOCK switches, and both are used.
- **Display.** The design uses the [XIITIA 0.96" module](https://www.amazon.com/dp/B0DFWKD2JP): 30 x 24 mm, 8 pins, ST7735S. It has its own backlight transistor, so the Pico drives BLK directly.
- **RS-232.** U2 and J2 are optional and make the box usable with a PDP-11 that has RS-232 ports. J2 is wired so that a straight cable fits a PC-style port. Many DEC ports use other connectors, so check the pinout. JP1 selects which port the box listens to.

### Pico pins

| GPIO | Pin | Signal | GPIO | Pin | Signal |
|---|---|---|---|---|---|
| 0 | 1 | Serial, to the PDP-11 | 13 | 17 | Display CS |
| 1 | 2 | Serial, from the PDP-11 | 14 | 19 | Display DC |
| 2 | 4 | DD0 button | 15 | 20 | Display backlight |
| 3 | 5 | DD1 button | 16 | 21 | SD data out (MISO) |
| 4 | 6 | UP button | 17 | 22 | SD chip select |
| 5 | 7 | DOWN button | 18 | 24 | SD clock |
| 6 | 9 | ENTER button | 19 | 25 | SD data in (MOSI) |
| 10 | 14 | Display clock (SCL) | 20 | 26 | SD card detect |
| 11 | 15 | Display data (SDA) | 21 | 27 | SD LOCK switch |
| 12 | 16 | Display reset | 7-9, 22, 26-28 | | Free |

If the layout is easier with other pins, change them in [board.h](firmware/src/board.h). The serial, SD and display signals must stay on pins that carry the same function: UART0, SPI0 and SPI1.

### Front panel connector

J4 on the main board and J1 on the panel board are connected pin to pin.

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | +3.3 V | 2 | Ground |
| 3 | LCD_SCL | 4 | Ground |
| 5 | LCD_SDA | 6 | LCD_RES |
| 7 | LCD_DC | 8 | LCD_CS |
| 9 | LCD_BLK | 10 | BTN_DD0 |
| 11 | BTN_DD1 | 12 | BTN_UP |
| 13 | BTN_DOWN | 14 | BTN_ENTER |

### Parts

| Qty | Reference | Part |
|---|---|---|
| **Main board** | | |
| 1 | A1 | Raspberry Pi Pico (or Pico 2), with two 20-pin sockets |
| 1 | U1 | 74AHCT125 or 74HCT125, DIP-14 |
| 1 | D1 | 1N5817 |
| 1 | F1 | 500 mA resettable fuse |
| 1 | J1 | 4-pin header, 0.1", right angle |
| 1 | J3 | Hirose DM1B-DSF-PEJ(92) SD socket |
| 1 | J4 | 2x7 box header |
| 1 | JP1 | 3-pin header with jumper |
| 1 / 1 / 1 | R1 / R3 / R4 | 1 k / 1.8 k / 3.3 k |
| 7 | R2, R5 to R10 | 10 k |
| 3 | C1, C4, C11 | 100 nF |
| 2 / 1 | C2, C3 / C10 | 47 µF / 10 µF, 10 V or more |
| **RS-232, optional** | | |
| 1 | U2 | MAX3232, DIP-16. Not a plain MAX232, which needs 5 V |
| 5 | C5 to C9 | 100 nF |
| 1 | J2 | DE-9 socket, right angle, with housing and board locks |
| **Front panel board** | | |
| 1 | J2 | XIITIA 0.96" display module, in a standard 8-pin socket (8.5 mm high) |
| 2 | H5, H6 | M2 **nylon** spacers, 11 mm, optional support for the display |
| 5 | SW1 to SW5 | 6 x 6 mm push button, 13 mm high |
| 1 / 1 | C1 / C2 | 100 nF / 10 µF, both with 2.5 mm pin spacing |
| 1 | J1 | 2x7 box header, on the back |

### Where the capacitors go

Short tracks matter here. Each capacitor belongs directly beside the part it serves.

**Main board**

| Capacitor | Belongs beside | Connects |
|---|---|---|
| C1, 100 nF | U1 | Pin 14 (VSYS) to ground |
| C2, 47 µF | Pico | VSYS to ground |
| C3, 47 µF and C4, 100 nF | Anywhere on the 3.3 V supply | +3V3 to ground |
| C5, 100 nF | U2 | Pins 1 and 3 |
| C6, 100 nF | U2 | Pins 4 and 5 |
| C7, 100 nF | U2 | Pin 2 to ground |
| C8, 100 nF | U2 | Pin 6 to ground |
| C9, 100 nF | U2 | Pin 16 (+3V3) to ground |
| C10, 10 µF and C11, 100 nF | SD socket J3 | Pin 4 (+3V3) to pin 3 or 6 (ground) |

**Front panel board:** C1 and C2 are on the display's 3.3 V supply.

**Open point on main board V1.0:** C1, C8, C9, C10 and C11 are too far from their parts. Move them before ordering, and export the gerbers again. C10 and C11 matter most, because an SD card draws current in bursts and can cause read errors or reset the Pico. On a V1.0 board that is already made, solder 10 µF and 100 nF across J3 pins 4 and 3, and 100 nF across U1 pins 14 and 7.

### Board files

Both boards are routed at V1.0. The parts whose position is set by the case are locked. The pictures show only those parts, with the case around them.

![Main board outline](images/pcb_main.png)

![Front panel board outline](images/pcb_panel.png)

| | Main board | Front panel board |
|---|---|---|
| Size | 120 x 90 mm | 78 x 42 mm |
| Mounting holes | 4 x M3, 110 x 77 mm apart | 4 x M3, 70.5 x 34.5 mm apart |
| Placed and locked | Pico, SD socket J3, TTL header J1, RS-232 socket J2 | Display J2, buttons SW1 to SW5, display supports H5 and H6 |
| Free to move | Everything else, including J4 | J1 (on the back), C1, C2 |

Grey drawings on the layer **User.Drawings** show the bezel, the back wall and its openings, the card, the panel board above, the display module and its picture, the button caps and the mounting posts. They are not manufactured.

If you move a locked part, change the matching number at the top of the case file, and the other way round.

### Layout notes

- **Measure your display module first.** Its pin, hole and picture positions were measured from the seller's photo, and should be good to about 0.3 mm. Its overall size and pin order are as published.
- The main board is drawn from above with the front edge at the bottom. The panel board is drawn from the front, as you see it on the desk.
- Under the panel board, from the front edge to the line on the drawing, parts must stay below 4 mm.
- J1 on the panel board goes on the **back**. Keep it clear of the solder joints of the display and buttons, and check that pin 1 still meets pin 1 through the cable.
- J1 on the main board, J2 and the Pico's USB socket reach over the back edge on purpose. KiCad gives silkscreen warnings for this, which are harmless.
- Keep SD_SCK and LCD_SCL short and over ground.
- On the panel board, the +3V3 track passes under the edge of the spacer at H6. Use nylon spacers there, not metal ones.
- Keep the RS-232 parts away from the SD socket.

## Connecting to the PDP-11

On the CPU V2-3TH and PDP11PC boards, the second serial port uses the even pins of J13. J1 on the box has the same order, so a straight 4-wire cable works and the console pins stay free.

| Box J1 | CPU board J13 | Signal |
|---|---|---|
| 1 | 2 | Ground |
| 2 | 4 | From the PDP-11 |
| 3 | 6 | To the PDP-11 |
| 4 | 8 | +5 V, only if JP3 on the CPU board is closed |

- To power the box from the PDP-11, close solder jumper **JP3** on the CPU board. Otherwise leave wire 4 out and use USB.
- Pin 1 of J1 is the one nearest the Pico.
- Keep a TTL cable short, about 1 m at most. For longer distances use RS-232 at both ends.
- The registers are at 17776500, with vectors 300 and 304.

## Firmware

### Install

1. Hold **BOOTSEL** on the Pico while you plug it into a PC. A drive named `RPI-RP2` appears (`RP2350` for a Pico 2).
2. Copy [tu58_pico.uf2](firmware/prebuilt/tu58_pico.uf2) to it, or [tu58_pico2.uf2](firmware/prebuilt/tu58_pico2.uf2) for a Pico 2.

Do this before the Pico goes into the case, because BOOTSEL is not reachable afterwards. Later updates may not need the button: opening the Pico's USB serial port at 1200 baud is meant to restart it in the same mode. That has not been tried yet.

### Build

Use the Raspberry Pi Pico extension for VS Code: import the `firmware` folder and press Compile. From a command line with the [Pico SDK](https://github.com/raspberrypi/pico-sdk), the Arm GCC compiler, CMake and Ninja:

```
cd firmware
cmake -G Ninja -B build -DPICO_SDK_PATH=<path to pico-sdk> -DPICO_BOARD=pico
cmake --build build
```

For a Pico 2, use `-DPICO_BOARD=pico2` and a separate build folder. The files here were built with SDK 2.3.1 and Arm GCC 14.2.

### Structure

| File | Purpose |
|---|---|
| [tu58.c](firmware/src/tu58.c) | TU58 protocol. Never waits, so the screen and buttons keep working |
| [app.c](firmware/src/app.c) | Tapes, SD card, settings |
| [ui.c](firmware/src/ui.c), [gfx.c](firmware/src/gfx.c) | Screens, menus, font |
| [sdcard.c](firmware/src/sdcard.c) | SD card driver |
| [main.c](firmware/src/main.c), [board.h](firmware/src/board.h) | Pico hardware, pins and options |
| [fatfs/](firmware/fatfs/) | FatFs R0.16 by ChaN |
| [test/](firmware/test/) | PC test program |

Only `main.c` touches the Pico's hardware. The other files also compile on a PC, which is how the tests and the screen pictures were made. The serial port is interrupt driven in both directions, so a slow SD card does not lose characters.

### Protocol notes

- 8 data bits, no parity, 1 stop bit, 300 to 38400 baud.
- After power-on the box sends an INIT flag ten times a second until the PDP-11 sends something.
- BREAK, or two INIT flags in a row, stops whatever is in progress.
- Supported commands: boot, read, write, seek, NOP, initialize, diagnose, and get and set status. The 128-byte block mode also works.
- **Not supported:** MRSP, the variant in which the PDP-11 acknowledges every single byte. The box reports itself as a drive without it.
- Transfers run at full line speed. The slow tape movement of a real TU58 is not imitated.

### Display adjustments

If the picture is wrong, change these in [board.h](firmware/src/board.h) and rebuild:

| Symptom | Setting |
|---|---|
| Colours look like a photo negative | `LCD_INVERT` |
| Red and blue are swapped | `LCD_BGR` |
| Picture shifted, or a noisy line at an edge | `LCD_XOFS`, `LCD_YOFS`. Usual pairs are 1, 26 and 0, 24 |
| Upside down | `LCD_FLIP` |
| Brightness works backwards | `LCD_BLK_ACTIVE` |

## Case

![Exploded view](images/case_exploded.png)

[tu58_case.scad](case/tu58_case.scad) has a base, a cover, a front bezel and five button caps. It is 150 x 100 x 68 mm, and matches the board files described above. If a board or part changes, change the numbers in the first part of the file.

| Front | Back |
|---|---|
| ![](images/case_face.png) | ![](images/case_back.png) |

1. Measure the display module and the switches, and correct the sizes if needed.
2. Set `part = "coupon"` and print it. It is only the front skin, to check the window, button holes and card slot.
3. Print `bezel`, `base`, `cover` and `buttons`. They are already turned the right way up for printing: the bezel lies on its face, the cover on its top.
4. Paint or fill the engraved letters and the three stripes. Beige for the shell and black for the bezel suit the period.
5. Put the caps into the bezel from behind, then screw the panel board to its four posts.
6. Screw the main board to the base, connect the ribbon cable, screw the bezel to the base, and lower the cover over the connectors.
7. Fix the cover with two screws through the bezel and four from below.

All holes are for M3 self-tapping screws: up to 8 mm for the boards and bezel, 16 mm from below. To check for collisions after a change, set `part = "clash"` and step `pair` from 1 to 6. Only flat faces that touch should appear, with no solid overlap.

## First power-up

1. With the Pico, U1, U2 and the display out, feed 5 V to J1 pin 4 (ground on pin 1). Check for about 4.7 V at U1 pin 14, and no short between the 3.3 V pads and ground.
2. Remove power, fit all parts, and power the Pico from USB. The start screen should appear. If the picture is wrong, see [Display adjustments](#display-adjustments).
3. Insert a card. The screen should change to the two drives. If it stays at NO CARD, measure GPIO 20: it should go **low** when a card is in. Set `SD_CD_ACTIVE` in `board.h` to match, or to `-1` to do without the switch.
4. Slide the LOCK tab on the card and insert it again. Both drives should show WP. According to the socket's drawing, GPIO 21 is **low** when the card is unlocked. If your SD socket has no such switch, set `SD_WP_ACTIVE` to `-1`, otherwise every tape is write protected.
5. Join J1 pins 2 and 3 and open the serial line page (UP). HOST should change to SEEN, because the box now hears its own INIT flags.
6. With the cable still off, measure J1 pin 3: about 5 V when idle.
7. Connect the PDP-11 and boot a tape. Watch COMMANDS and ERRORS on the serial line page.

The Pico's USB port also shows a log of every command, in any terminal program.

## What has been tested

| Test | Result |
|---|---|
| 58 checks of the protocol, SD driver, menus and settings, on a PC with a simulated SD card | All pass |
| RT-11 V5.7 in the SIMH PDP-11 simulator: boot from DD0, initialize DD1, copy files to it | Works, copies are identical |
| XXDP V2.5 in SIMH: boot from DD0 | Works |
| The compiled Pico `.uf2` in an RP2040 emulator (rp2040js) with a simulated card, display, buttons and serial line: menus, boot block, read, write, BREAK, LOCK switch, brightness, card removal | Works |
| Pico 2 build | Compiles, not run |
| Schematics: KiCad electrical rules check, connections compared with the pin list above | Clean |
| Boards: KiCad design rules check | V1.0 of both boards: no errors, everything connected |
| Case: every part is one solid, no overlap with the boards and placed parts | Clean |

**Still to be proven on real hardware:** signal levels and timing, the display settings, real SD cards, and the fit of the case.

To repeat the PC tests, open a Visual Studio x64 command prompt in `firmware`:

```
cl /O2 /I src /I fatfs /Fe:host.exe test\host.c src\tu58.c src\app.c src\ui.c src\gfx.c src\sdcard.c fatfs\ff.c fatfs\ffunicode.c ws2_32.lib
py test\mkcard.py card.img RT11.DSK XXDP25.DSK WORK.DSK
host test card.img
```

The tests need tapes with those three names, and each must be 262,144 bytes. With only these three on the card there are 55 checks; more files add more. `host shots card.img <folder>` draws the screens again.

## Ideas for later

- Imitate the speed and sound of a real drive
- MRSP support
- Change tapes from the PC through the USB port

## License

GNU General Public License v3.0 or later, see [LICENSE](LICENSE). FatFs has its own permissive license in [firmware/fatfs/LICENSE.txt](firmware/fatfs/LICENSE.txt). DEC's software is not included; keep licensed tape images out of public copies of this folder.
