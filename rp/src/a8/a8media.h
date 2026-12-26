/**
 * File: a8media.h
 * Description: The disk image or program in drive 1: an ATR image or a XEX
 * file from the SD card folder A8_FOLDER. Core 0 owns the SD card and the
 * open file; core 1 reads from it through a request that core 0 serves in
 * its main loop (a8media_poll), waiting meanwhile.
 * License: GPL v3
 */

#ifndef A8MEDIA_H
#define A8MEDIA_H

#include <stdbool.h>
#include <stdint.h>

#define A8MEDIA_NONE 0
#define A8MEDIA_ATR 1
#define A8MEDIA_XEX 2
#define A8MEDIA_CAS 3  // a cassette image: chunks, from "FUJI" on

// What is in the drive. For an ATR: the sector size (128 or 256), the
// number of sectors, and whether the first three sectors of a 256-byte
// image take 256 bytes each in the file (else 128, the usual layout).
typedef struct {
  int type;  // A8MEDIA_*
  uint16_t sectorSize;
  uint32_t sectors;
  bool fullBootSectors;
} A8MediaInfo;

// The largest single read.
#define A8MEDIA_READ_MAX 256

#ifdef __cplusplus
extern "C" {
#endif

// Core 0, with core 1 paused: put name (in A8_FOLDER) into the drive. NULL,
// or why it failed (the drive is empty then).
const char *a8media_mount(const char *name);

// Core 0, with core 1 paused: empty the drive.
void a8media_eject(void);

// Core 0: the name in the drive, or NULL.
const char *a8media_name(void);

// Core 0: serve core 1's read request, if there is one. Call from every
// loop core 0 may wait in.
void a8media_poll(void);

// Core 1 (and the host test): what is in the drive.
void a8media_info(A8MediaInfo *info);

// Core 1 (and the host test): length bytes (at most A8MEDIA_READ_MAX) of
// the file from offset into dest. Waits until core 0 has read them.
// Returns the number of bytes read; fewer at the end of the file.
int a8media_read(uint32_t offset, uint8_t *dest, uint32_t length);

#ifdef __cplusplus
}
#endif

#endif  // A8MEDIA_H
