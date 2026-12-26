/**
 * File: a8state.c
 * Description: The Atari's state as a stream of bytes (see a8state.h).
 * License: GPL v3
 *
 * The core writes and reads its state through Atari800's StateSav_*
 * functions; here they hand the bytes to the caller's io, as they are in
 * memory (the RP2040 and the PC test are both little-endian with 32-bit
 * int, so a file moves between them).
 */

#include "a8state.h"

#include <string.h>

#include "a8core.h"
#include "a8machine.h"
#include "antic.h"
#include "atari.h"
#include "cpu.h"
#include "gtia.h"
#include "pokey.h"

// GTIA_StateRead reads the trigger latches from version 7 on.
#define GTIA_STATE_VERSION 7

static A8StateIo stateIo;
static bool stateOk;

static void transfer(void *data, unsigned size) {
  if (stateOk && !stateIo(data, size)) stateOk = false;
}

void StateSav_SaveUBYTE(const UBYTE *data, int num) {
  transfer((void *)data, (unsigned)num);
}

void StateSav_SaveUWORD(const UWORD *data, int num) {
  transfer((void *)data, (unsigned)num * sizeof(UWORD));
}

void StateSav_SaveINT(const int *data, int num) {
  transfer((void *)data, (unsigned)num * sizeof(int));
}

void StateSav_ReadUBYTE(UBYTE *data, int num) {
  transfer(data, (unsigned)num);
}

void StateSav_ReadUWORD(UWORD *data, int num) {
  transfer(data, (unsigned)num * sizeof(UWORD));
}

void StateSav_ReadINT(int *data, int num) {
  transfer(data, (unsigned)num * sizeof(int));
}

bool a8state_save(A8StateIo io) {
  stateIo = io;
  stateOk = true;
  CPU_StateSave(0);  // with the memory (MEMORY_StateSave)
  ANTIC_StateSave();
  GTIA_StateSave();
  POKEY_StateSave();
  // Atari800 leaves out where POKEY's random number generator stands; with
  // it, a game runs on from a loaded state exactly as it did.
  ULONG random = POKEY_GetRandomCounter();
  transfer(&random, sizeof(random));
  // Last, so a state from before the 130XE is this one without it.
  transfer(a8machine_xeRam, sizeof(a8machine_xeRam));
  return stateOk;
}

bool a8state_load(A8StateIo io, bool withXe) {
  stateIo = io;
  stateOk = true;
  CPU_StateRead(0, 0);
  ANTIC_StateRead();
  GTIA_StateRead(GTIA_STATE_VERSION);
  POKEY_StateRead();
  ULONG random = 0;
  transfer(&random, sizeof(random));
  POKEY_SetRandomCounter(random);
  if (withXe) {
    transfer(a8machine_xeRam, sizeof(a8machine_xeRam));
  } else {
    memset(a8machine_xeRam, 0, sizeof(a8machine_xeRam));
  }
  return stateOk;
}
