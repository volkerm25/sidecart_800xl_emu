/**
 * File: a8state.h
 * Description: The Atari's state (CPU, memory, PIA, cartridge banks, ANTIC,
 * GTIA, POKEY) as a stream of bytes, to save and load a game's position.
 * License: GPL v3
 *
 * The stream comes from the core's own state saving (Atari800's
 * *_StateSave and *_StateRead in cpu.c, antic.c, gtia.c and pokey.c) and
 * a8machine's memory (MEMORY_StateSave). Call both with core 1 stopped
 * between two frames. What the drive holds is not part of it.
 */

#ifndef A8STATE_H
#define A8STATE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Moves size bytes to (save) or from (load) where the stream goes. False
// when that failed; the transfer then stops.
typedef bool (*A8StateIo)(void *data, unsigned size);

// Write the state through io, the 130XE's extended memory last. False if
// io failed.
bool a8state_save(A8StateIo io);

// Read a state written by a8state_save through io. withXe false: a state
// from before the 130XE, which ends before the extended memory; it reads as
// zeros. False if io failed; the machine then holds part of it.
bool a8state_load(A8StateIo io, bool withXe);

#ifdef __cplusplus
}
#endif

#endif  // A8STATE_H
