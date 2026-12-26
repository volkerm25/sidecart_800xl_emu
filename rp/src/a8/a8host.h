/**
 * File: a8host.h
 * Description: Runs the Atari core (MCUME pico800 + a8machine) on core 1 of
 * the RP2040 and reports how fast it runs.
 * License: GPL v3
 */

#ifndef A8HOST_H
#define A8HOST_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Speed figures, measured on core 1 over windows of A8HOST_WINDOW_FRAMES
// emulated frames. The core is paced to the PAL Atari's frame rate; "busy"
// is the time it spends emulating, the rest it waits for the next frame.
#define A8HOST_WINDOW_FRAMES 100
// A PAL Atari frame: 312 lines of 114 cycles at 1,773,447 Hz = 20,056 us.
#define A8HOST_FRAME_US 20056

typedef struct {
  bool running;           // core 1 has been started
  int machine;            // A8MACHINE_*
  bool romsInRam;         // ROMs copied to RAM (A8_ROMS_IN_RAM)
  uint32_t frames;        // frames emulated since the start
  uint32_t lastWindowUs;  // duration of the last complete window
  uint32_t busyWindowUs;  // time spent emulating in the last window
  uint32_t worstFrameUs;  // longest a single frame took to emulate so far
  uint32_t videoWindowUs; // core 1's time handing lines to the converter
                          // on core 0 in the last window
  // The 6502 as core 0 sees it now (read while core 1 runs, for diagnosis):
  // registers and the three bytes at the program counter.
  uint16_t pc;
  uint8_t a, x, y, sp, p;
  uint8_t code[3];
  uint8_t portb;          // PORTB as the XL memory control sees it
  uint8_t nmien, irqen;   // ANTIC NMIEN, POKEY IRQEN
  uint8_t dmactl;         // ANTIC DMACTL
  uint16_t dlist;         // ANTIC display list address
  uint16_t ypos;          // ANTIC scan line
  uint8_t audf[4], audc[4], audctl;  // POKEY sound registers
} A8HostStats;

// Bring the ROMs from the SD card (a8roms), cold-start the Atari and start
// emulating it on core 1. Call once. False, with nothing started, when
// there are no usable ROMs (a8roms_status says why).
bool a8host_start(void);

// Hold core 1 in reset. Call before anything that writes the flash or
// leaves this app: core 1 executes from flash (XIP), which a flash write
// takes away, and a jump to Booster does not reset core 1.
void a8host_stop(void);

// Core 0: hold the Atari between two frames (true) or let it run on.
// Pausing waits up to 100 ms until core 1 has stopped.
void a8host_setPaused(bool paused);

// Core 0, with the Atari paused: change between 800XL and 130XE and
// cold-start it with BASIC. False with the 800's OS-B, or if not paused.
bool a8host_switchModel(void);

// Core 0: run the Atari at up to twice its speed (music and games too), or
// not. The ST then gets every second frame.
void a8host_setTurbo(bool on);
bool a8host_isTurbo(void);

// Core 0: cold-start the Atari at the next frame, with BASIC or without
// (OPTION held, for games and XEX files; only the XL has BASIC built in).
void a8host_boot(bool withBasic);

// Core 0: cold-start the Atari at the next frame without BASIC and boot
// the cassette in the drive (START held, a key at the OS's beep).
void a8host_bootCassette(void);

// Core 0: take the cartridge out at the next cold start (a8host_boot).
void a8host_ejectCartridge(void);

// Core 0: put the cartridge file A8_FOLDER/name into the slot (into flash)
// and cold-start the Atari with it; core 1 starts afresh. NULL, or why it
// failed (the Atari then starts without a cartridge).
const char *a8host_insertCartridge(const char *name);

// A copy of the current speed figures.
void a8host_getStats(A8HostStats *stats);

// Core 0: pause the Atari and write its state (CPU, PORTB, ANTIC, GTIA,
// POKEY, then the 64 KB of RAM) to the file path, then let it run on (do
// not call with the menu open). False if the file could not be written.
bool a8host_writeDump(const char *path);

// A saved state's file names (in A8_FOLDER), "" for none.
#define A8HOST_NAME_SIZE 64
typedef struct {
  char game[A8HOST_NAME_SIZE];   // the file the game was started from
  char drive[A8HOST_NAME_SIZE];  // what drive 1 held
  char cart[A8HOST_NAME_SIZE];   // the cartridge in the slot
} A8HostStateNames;

// Core 0, menu closed: pause the Atari, write its state (a8state) with the
// names to the file path, then let it run on. NULL, or why it failed.
const char *a8host_saveState(const char *path, const A8HostStateNames *names);

// Core 0: the names in the state file path. NULL, or why it cannot be
// loaded (no such file, not a state, saved on the other machine).
const char *a8host_readStateNames(const char *path, A8HostStateNames *names);

// Core 0, menu closed: pause the Atari, load the state file path into it,
// then let it run on from there. The caller puts the drive and the
// cartridge the names say in place first. NULL, or why it failed; a file
// that breaks off while loading cold-starts the Atari.
const char *a8host_loadState(const char *path);

// One row (0..23) of the Atari's text screen (SAVMSC) as ASCII, 40
// characters plus terminator. Inverse video (the cursor) comes out as '_'.
void a8host_getScreenRow(int row, char *out);

#ifdef __cplusplus
}
#endif

#endif  // A8HOST_H
