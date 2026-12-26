/**
 * File: a8window.h
 * Description: The emulator's part of the cartridge window, which the ST
 * reads at $FA0000 + offset. Mirrored in target/atarist/src/userfw.s.
 * License: GPL v3
 *
 *   SCREEN   38400 B  the Atari picture (320x240) as an ST low-res screen
 *   FRAME        2 B  number of the last finished frame (counts up, wraps)
 *   PALETTE     32 B  the 16 ST palette words for that frame
 *   STAMPS     480 B  per line: number of the frame that last changed it
 *   YM          12 B  YM2149 registers 0..11, written by the ST every VBL
 *   QUIT         2 B  counts the requests to leave the viewer
 *   BOOT_ID      2 B  a number the RP picks at each boot, never 0
 *
 * The ST never writes back. See a8video.h for the screen protocol. The
 * viewer notes QUIT and BOOT_ID at its start: when QUIT changes it returns
 * to the desktop, when BOOT_ID changes (the RP restarted, SELECT) it resets
 * the ST into the setup menu.
 */

#ifndef A8WINDOW_H
#define A8WINDOW_H

#include <stdint.h>

#ifdef A8_HOST_TEST
// The PC test (tools/host) keeps the window in an array of its own.
#define CHANDLER_APP_FREE_OFFSET 0x2300
extern uint8_t a8test_window[];
#define A8WINDOW_BASE a8test_window
#else
#include "chandler.h"
#include "constants.h"
#define A8WINDOW_BASE ((uint8_t *)&__rom_in_ram_start__)
#endif

#define A8WINDOW_LINES 240  // all the lines ANTIC renders
#define A8WINDOW_LINE_BYTES 160
#define A8WINDOW_SCREEN_SIZE (A8WINDOW_LINES * A8WINDOW_LINE_BYTES)

#define A8WINDOW_SCREEN_OFFSET CHANDLER_APP_FREE_OFFSET
#define A8WINDOW_FRAME_OFFSET (A8WINDOW_SCREEN_OFFSET + A8WINDOW_SCREEN_SIZE)
#define A8WINDOW_PALETTE_OFFSET (A8WINDOW_FRAME_OFFSET + 2)
#define A8WINDOW_STAMPS_OFFSET (A8WINDOW_PALETTE_OFFSET + 32)
#define A8WINDOW_YM_OFFSET (A8WINDOW_STAMPS_OFFSET + 2 * A8WINDOW_LINES)
#define A8WINDOW_QUIT_OFFSET (A8WINDOW_YM_OFFSET + 12)
#define A8WINDOW_BOOT_ID_OFFSET (A8WINDOW_QUIT_OFFSET + 2)
#define A8WINDOW_END_OFFSET (A8WINDOW_BOOT_ID_OFFSET + 2)
// From here to the terminal's framebuffer the window holds two of the core's
// tables (memmap_rp.ld, .a8spare), not read by the ST.
#define A8WINDOW_SPARE_OFFSET 0xBC00
_Static_assert(A8WINDOW_END_OFFSET <= A8WINDOW_SPARE_OFFSET,
               "the window's layout runs into .a8spare (memmap_rp.ld)");

// The ROM4 engine serves each 16-bit halfword of ROM_IN_RAM as one m68k
// word, so a native uint16_t store is the word the ST reads.
#define A8WINDOW_WORDS(offset) \
  ((volatile uint16_t *)(A8WINDOW_BASE + (offset)))

#endif  // A8WINDOW_H
