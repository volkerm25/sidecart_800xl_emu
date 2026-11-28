/**
 * File: a8cartstore.h
 * Description: Puts a cartridge from a CAR or ROM file in A8_FOLDER into
 * the flash the code leaves free (memmap_rp.ld) and into the slot
 * (a8cart). The Atari reads its ROM straight from flash. Blank and
 * repeated 8 KB banks are kept once, so a 1 MB cartridge fits when it is
 * mostly empty.
 * License: GPL v3
 *
 * Writing the flash takes away core 1 (it executes from flash), so the
 * caller stops core 1 around a8cartstore_insert and starts it afresh. A
 * cartridge already in flash (same file name, size and date, same build
 * layout) is not written again.
 */

#ifndef A8CARTSTORE_H
#define A8CARTSTORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Core 0, core 1 stopped: make A8_FOLDER/name the cartridge, writing it to
// flash unless it is there already. scratch (at least 9 KB) is RAM nobody
// uses meanwhile. NULL, or why it failed (the slot is empty then).
const char *a8cartstore_insert(const char *name, uint8_t *scratch,
                               size_t scratchSize);

// The inserted cartridge's file name, or NULL.
const char *a8cartstore_name(void);

// Forget the name (the slot was emptied).
void a8cartstore_forget(void);

#ifdef __cplusplus
}
#endif

#endif  // A8CARTSTORE_H
