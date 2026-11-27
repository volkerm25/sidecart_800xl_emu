/**
 * File: a8roms.h
 * Description: The Atari's ROMs (OS, BASIC), copied from the SD card into a
 * reserved flash area (A8ROMS_FLASH in memmap_rp.ld). Atari's ROMs are not
 * part of this firmware.
 * License: GPL v3
 *
 * The files go into A8ROMS_FOLDER. The OS decides the machine:
 *   atarixl.rom (16 KB, XL/XE OS)       -> 800XL
 *   atariosb.rom (10 KB, or 12 KB with the unused 2 KB in front) -> 800
 * and basic.rom / ataribas.rom (8 KB, BASIC) is optional (800XL only for
 * now). Atari800's and Altirra's usual names are found too (see a8roms.c).
 * At every start they are compared with the copy in flash and written only
 * if they differ. Once in flash the Atari runs without them on the card.
 */

#ifndef A8ROMS_H
#define A8ROMS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "a8machine.h"

#define A8_FOLDER "/atari8"
#define A8ROMS_FOLDER A8_FOLDER "/roms"

#ifdef __cplusplus
extern "C" {
#endif

// Core 0, before the core starts: bring the ROMs from the SD card to flash
// if they differ. scratch (at least 24 KB) is RAM nobody else uses
// meanwhile. True if usable ROMs are in flash afterwards; then roms says
// what to map.
bool a8roms_load(uint8_t *scratch, size_t scratchSize, A8MachineRoms *roms);

// What a8roms_load found, for the setup menu: "800XL, BASIC", or why there
// are no ROMs (at most 28 characters).
const char *a8roms_status(void);

#ifdef __cplusplus
}
#endif

#endif  // A8ROMS_H
