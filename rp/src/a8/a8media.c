/**
 * File: a8media.c
 * Description: The disk image or program in drive 1 (see a8media.h).
 * License: GPL v3
 */

#include "a8media.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "a8roms.h"
#include "ff.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define NAME_SIZE 64

static FIL file;
static char mountedName[NAME_SIZE];
static A8MediaInfo info;  // written by core 0 with core 1 paused

// Core 1's read request, served by core 0.
#define REQUEST_IDLE 0
#define REQUEST_PENDING 1
#define REQUEST_DONE 2
static struct {
  volatile int state;
  uint32_t offset;
  uint32_t length;
  int result;  // bytes read, or -1
  uint8_t data[A8MEDIA_READ_MAX];
} request;

static bool endsWith(const char *name, const char *suffix) {
  size_t n = strlen(name);
  size_t s = strlen(suffix);
  return n >= s && strcasecmp(name + n - s, suffix) == 0;
}

// Check an ATR header and fill info from it. NULL, or what is wrong.
static const char *readAtrHeader(void) {
  uint8_t header[16];
  UINT got = 0;
  if (f_read(&file, header, sizeof(header), &got) != FR_OK ||
      got != sizeof(header)) {
    return "ATR too short";
  }
  if (header[0] != 0x96 || header[1] != 0x02) return "no ATR header";
  uint32_t size = ((uint32_t)header[2] | ((uint32_t)header[3] << 8) |
                   ((uint32_t)header[6] << 16)) * 16u;
  uint16_t sectorSize = (uint16_t)(header[4] | (header[5] << 8));
  info.sectorSize = sectorSize;
  info.fullBootSectors = false;
  if (sectorSize == 128) {
    info.sectors = size / 128u;
  } else if (sectorSize == 256) {
    // Usually the first three sectors take 128 bytes each; some images
    // store them as full 256-byte sectors.
    if (size >= 384 && (size - 384) % 256 == 0) {
      info.sectors = 3 + (size - 384) / 256;
    } else {
      info.fullBootSectors = true;
      info.sectors = size / 256u;
    }
  } else {
    return "ATR sector size not 128/256";
  }
  if (info.sectors == 0) return "ATR empty";
  return NULL;
}

void a8media_eject(void) {
  if (info.type != A8MEDIA_NONE) f_close(&file);
  info.type = A8MEDIA_NONE;
  mountedName[0] = '\0';
}

const char *a8media_mount(const char *name) {
  a8media_eject();
  char path[NAME_SIZE + 16];
  snprintf(path, sizeof(path), "%s/%s", A8_FOLDER, name);
  if (f_open(&file, path, FA_READ) != FR_OK) return "cannot open";
  const char *error = NULL;
  if (endsWith(name, ".atr")) {
    error = readAtrHeader();
    info.type = A8MEDIA_ATR;
  } else if (endsWith(name, ".xex") || endsWith(name, ".com") ||
             endsWith(name, ".exe")) {
    info.type = A8MEDIA_XEX;
    info.sectorSize = 128;
    info.sectors = 1;
    info.fullBootSectors = false;
  } else if (endsWith(name, ".cas")) {
    char magic[4];
    UINT got = 0;
    info.type = A8MEDIA_CAS;
    info.sectorSize = 0;
    info.sectors = 0;
    info.fullBootSectors = false;
    if (f_read(&file, magic, sizeof(magic), &got) != FR_OK ||
        got != sizeof(magic) || memcmp(magic, "FUJI", 4) != 0) {
      error = "no CAS header";
    }
  } else {
    error = "not ATR, XEX or CAS";
  }
  if (error != NULL) {
    f_close(&file);
    info.type = A8MEDIA_NONE;
    return error;
  }
  snprintf(mountedName, sizeof(mountedName), "%s", name);
  return NULL;
}

const char *a8media_name(void) {
  return info.type != A8MEDIA_NONE ? mountedName : NULL;
}

void a8media_info(A8MediaInfo *out) { *out = info; }

void a8media_poll(void) {
  if (request.state != REQUEST_PENDING) return;
  __dmb();
  int result = -1;
  if (info.type != A8MEDIA_NONE && f_lseek(&file, request.offset) == FR_OK) {
    UINT got = 0;
    if (f_read(&file, request.data, request.length, &got) == FR_OK) {
      result = (int)got;
    }
  }
  request.result = result;
  __dmb();
  request.state = REQUEST_DONE;
}

int a8media_read(uint32_t offset, uint8_t *dest, uint32_t length) {
  if (length > A8MEDIA_READ_MAX) length = A8MEDIA_READ_MAX;
  request.offset = offset;
  request.length = length;
  __dmb();
  request.state = REQUEST_PENDING;
  while (request.state != REQUEST_DONE) {
    tight_loop_contents();
  }
  __dmb();
  int result = request.result;
  if (result > 0) memcpy(dest, request.data, (size_t)result);
  request.state = REQUEST_IDLE;
  return result;
}
