/**
 * File: a8machine.h
 * Description: The Atari 8-bit machine around the MCUME pico800 core: the
 * memory map (RAM, OS ROM, BASIC, self-test, XL PORTB banking), the PIA,
 * the console keys and joysticks, and the frame loop. Replaces MCUME's
 * atari800.c, which is not built.
 * License: GPL v3
 */

#ifndef A8MACHINE_H
#define A8MACHINE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The machine is chosen by the OS ROM found (a8roms).
#define A8MACHINE_800 0  // Atari 800, OS-B (10 KB at $D800), 48 KB RAM
#define A8MACHINE_XL 1   // XL OS (16 KB at $C000): 800XL (64 KB) or 130XE

// The ROM images the machine maps, as a8roms provides them. os16k is always
// the 16 KB from $C000 to $FFFF (for OS-B the first 6 KB are $FF); basic is
// 8 KB, or NULL.
typedef struct {
  int machine;  // A8MACHINE_*
  const uint8_t *os16k;
  const uint8_t *basic;
} A8MachineRoms;

// The Atari's 64 KB of RAM. Also the scratch buffer for a8roms before the
// core starts.
extern uint8_t a8machine_ram[0x10000];
// The 130XE's 64 KB more, four banks of 16 KB (used with the XL OS only).
#define A8MACHINE_XE_BANKS 4
#define A8MACHINE_XE_SIZE (A8MACHINE_XE_BANKS * 0x4000)
extern uint8_t a8machine_xeRam[A8MACHINE_XE_SIZE];

// Inputs, written by core 0, read by core 1 once per frame.
typedef struct {
  volatile uint8_t joy[2];   // bits 0-3 up, down, left, right (1 = pressed)
  volatile uint8_t trig[2];  // 1 = fire pressed
  volatile uint8_t consol;   // bits 0-2 START, SELECT, OPTION (1 = pressed)
  volatile int16_t key;      // POKEY key code (AKEY_*), -1 none
  volatile bool shift;
  volatile bool breakKey;
  volatile uint8_t reset;    // A8MACHINE_RESET_*, held while the key is
} A8MachineInput;

#define A8MACHINE_RESET_NONE 0
#define A8MACHINE_RESET_WARM 1  // the RESET key
#define A8MACHINE_RESET_COLD 2  // power off and on

extern A8MachineInput a8machine_input;

// Core 1: set up the chips and the memory map, then cold-start the Atari.
void a8machine_init(const A8MachineRoms *roms);

// With the XL OS, a 130XE (128 KB) or an 800XL (64 KB, the default). Core 0,
// with core 1 paused or not started; it takes effect at the next cold start
// or loaded state.
void a8machine_setXe(bool on);
// True for a 130XE (with the XL OS only).
bool a8machine_isXe(void);
// True with the XL OS (800XL or 130XE), false for the 800 with OS-B.
bool a8machine_isXl(void);

// Core 1: cold start (power on) with the ROMs given to a8machine_init.
void a8machine_coldStart(void);

// Core 1, from a8cart: the cartridge's banks changed; map them.
void a8machine_cartChanged(void);

// Core 1: hold OPTION for the next frames frames, as if the user did. Before
// a cold start of the XL, it starts without BASIC.
void a8machine_holdOption(int frames);

// Core 1: before a cold start, boot from the cassette (on) or not: START is
// held while the OS starts, then the space bar until the first record is
// read (a8machine_cassetteRead), which the OS waits for after its beep.
#define A8MACHINE_START_HOLD_FRAMES 100
void a8machine_bootCassette(bool on);
// Core 1, from the SIO trap: the cassette's first record was read.
void a8machine_cassetteRead(void);

// Core 1: one frame (312 PAL lines). The frame ends in emu_DrawVsync.
void a8machine_frame(void);

// The CPU-visible byte at addr without side effects (for diagnosis; I/O
// reads as $FF).
uint8_t a8machine_peek(uint16_t addr);

// The current PORTB output as the memory map sees it (XL), for diagnosis.
uint8_t a8machine_portb(void);

#ifdef __cplusplus
}
#endif

#endif  // A8MACHINE_H
