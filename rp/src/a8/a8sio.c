/**
 * File: a8sio.c
 * Description: The emulator's traps on core 1: SIO for drive 1 and the XEX
 * loader (see a8sio.h).
 * License: GPL v3
 */

#include "a8sio.h"

#include <stdbool.h>
#include <string.h>

#include "a8core.h"
#include "a8machine.h"
#include "a8media.h"
#include "cpu.h"

// OS addresses.
#define DDEVIC 0x0300
#define DUNIT 0x0301
#define DCOMND 0x0302
#define DSTATS 0x0303
#define DBUFLO 0x0304
#define DBYTLO 0x0308
#define DAUX1 0x030A
#define RUNAD 0x02E0
#define INITAD 0x02E2

// SIO results (DSTATS, and Y on return).
#define SIO_OK 1
#define SIO_TIMEOUT 138  // no device answered
#define SIO_NAK 139      // the device refused the command
#define SIO_CHECKSUM 143 // the data's checksum is wrong
#define SIO_ERROR 144    // the device reported an error (write protect)

#define DEVICE_DISK 0x31
#define DEVICE_CASSETTE 0x60

// The XEX boot sector, loaded at $0100 (see a8sio.h):
//   $0100  flags 0, 1 sector, load address $0100, DOSINI $010F (an RTS)
//   $0106  LDA #$10 / STA DOSVEC / LDA #$01 / STA DOSVEC+1 / CLC / RTS
//   $0110  loader: ESC $40          ; A: 0 next, 1 INITAD, 2 RUNAD
//   $0112  CMP #1 / BCC loader / BNE run
//   $0118  JSR doinit / JMP loader
//   $011E  doinit: JMP (INITAD)
//   $0121  run: JMP (RUNAD)
//   $0124  halt: JMP halt          ; RUNAD of a file that is no XEX
#define XEX_INIT_RTS 0x010F
#define XEX_HALT 0x0124
static const uint8_t xexBootSector[] = {
    0x00, 0x01, 0x00, 0x01, 0x0F, 0x01,              // header
    0xA9, 0x10, 0x85, 0x0A, 0xA9, 0x01, 0x85, 0x0B,  // DOSVEC = $0110
    0x18, 0x60,                                      // CLC, RTS
    0xF2, A8SIO_ESC_XEX,                             // $0110 ESC $40
    0xC9, 0x01, 0x90, 0xFA, 0xD0, 0x09,              // CMP, BCC, BNE
    0x20, 0x1E, 0x01, 0x4C, 0x10, 0x01,              // JSR, JMP
    0x6C, 0xE2, 0x02,                                // $011E JMP (INITAD)
    0x6C, 0xE0, 0x02,                                // $0121 JMP (RUNAD)
    0x4C, 0x24, 0x01,                                // $0124 JMP $0124
};

// The loader's answers in A.
#define XEX_NEXT 0
#define XEX_CALL_INIT 1
#define XEX_RUN 2

static uint32_t sectorReads;
static uint32_t xexSegments;

// Where the cassette stands: the file offset of the next chunk.
static uint32_t casOffset;

// Where the XEX load stands.
static bool xexStarted;
static bool xexDone;
static uint32_t xexOffset;
static uint16_t xexFirstStart;
static bool xexHaveFirst;

// The XL OS's two checksums: of $C002-$DFFF, kept at $C000, and of
// $E000-$FFF7 and $FFFA-$FFFF, kept at $FFF8.
typedef struct {
  uint16_t stored;
  uint16_t first, last, skipFirst, skipLast;
} Checksum;

static const Checksum checksums[] = {
    {0xC000, 0xC002, 0xDFFF, 0, 0},
    {0xFFF8, 0xE000, 0xFFFF, 0xFFF8, 0xFFF9},
};

static uint16_t sumOf(const uint8_t *os16k, const Checksum *c) {
  uint32_t sum = 0;
  for (uint32_t a = c->first; a <= c->last; a++) {
    if (a >= c->skipFirst && a <= c->skipLast) continue;
    sum += os16k[a - 0xC000];
  }
  return (uint16_t)sum;
}

static uint16_t storedSum(const uint8_t *os16k, const Checksum *c) {
  const uint8_t *p = os16k + (c->stored - 0xC000);
  return (uint16_t)(p[0] | (p[1] << 8));
}

bool a8sio_patchOs(uint8_t *os16k) {
  const uint8_t *siov = os16k + (A8SIO_SIOV - 0xC000);
  if (siov[0] != 0x4C) return false;
  uint16_t target = (uint16_t)(siov[1] | (siov[2] << 8));
  if (target < 0xC000 || target > 0xFFF0 ||
      (target >= 0xD000 && target < 0xD800)) {
    return false;
  }
  bool right[2];
  for (int i = 0; i < 2; i++) {
    right[i] = sumOf(os16k, &checksums[i]) == storedSum(os16k, &checksums[i]);
  }
  os16k[target - 0xC000] = 0xD2;  // ESCRTS: ESC, then RTS
  os16k[target - 0xC000 + 1] = A8SIO_ESC_SIOV;
  for (int i = 0; i < 2; i++) {
    if (!right[i]) continue;
    uint16_t sum = sumOf(os16k, &checksums[i]);
    uint8_t *p = os16k + (checksums[i].stored - 0xC000);
    p[0] = (uint8_t)sum;
    p[1] = (uint8_t)(sum >> 8);
  }
  return true;
}

void a8sio_reset(void) {
  casOffset = 0;
  xexStarted = false;
  xexDone = false;
  xexOffset = 0;
  xexHaveFirst = false;
}

uint32_t a8sio_sectorReads(void) { return sectorReads; }
uint32_t a8sio_xexSegments(void) { return xexSegments; }

static uint16_t getWord(uint16_t addr) {
  return (uint16_t)(Atari_GetByte(addr) | (Atari_GetByte((uint16_t)(addr + 1)) << 8));
}

static void putWord(uint16_t addr, uint16_t value) {
  Atari_PutByte(addr, (uint8_t)value);
  Atari_PutByte((uint16_t)(addr + 1), (uint8_t)(value >> 8));
}

// ---------------------------------------------------------------------------
// SIO
// ---------------------------------------------------------------------------

// Where sector (from 1) starts in an ATR file, and how long it is.
static uint32_t atrOffset(const A8MediaInfo *info, uint32_t sector,
                          uint32_t *length) {
  if (info->sectorSize == 128) {
    *length = 128;
    return 16 + (sector - 1) * 128;
  }
  if (sector <= 3) {
    *length = 128;
    return 16 + (sector - 1) * (info->fullBootSectors ? 256u : 128u);
  }
  *length = info->sectorSize;
  return 16 + (info->fullBootSectors ? 3u * 256u : 3u * 128u) +
         (sector - 4) * info->sectorSize;
}

// Copy what a read returned into the Atari's memory at buffer, filling
// what is missing with zeros.
static void toAtari(uint16_t buffer, const uint8_t *data, uint32_t got,
                    uint32_t length) {
  for (uint32_t i = 0; i < length; i++) {
    Atari_PutByte((uint16_t)(buffer + i), i < got ? data[i] : 0);
  }
}

static int readSector(const A8MediaInfo *info, uint32_t sector,
                      uint16_t buffer, uint32_t wanted) {
  uint8_t data[A8MEDIA_READ_MAX];
  if (info->type == A8MEDIA_XEX) {
    if (sector != 1) return SIO_ERROR;
    uint32_t length = sizeof(xexBootSector);
    for (uint32_t i = 0; i < 128; i++) {
      data[i] = i < length ? xexBootSector[i] : 0;
    }
    toAtari(buffer, data, 128, wanted < 128 ? wanted : 128);
    return SIO_OK;
  }
  if (sector < 1 || sector > info->sectors) return SIO_ERROR;
  uint32_t length;
  uint32_t offset = atrOffset(info, sector, &length);
  if (wanted < length) length = wanted;
  int got = a8media_read(offset, data, length);
  if (got < 0) return SIO_ERROR;
  toAtari(buffer, data, (uint32_t)got, length);
  return SIO_OK;
}

static int diskCommand(const A8MediaInfo *info, uint8_t command,
                       uint16_t buffer, uint16_t length, uint16_t aux) {
  switch (command) {
    case 0x53: {  // 'S' status: motor on, density, write protected
      uint8_t status[4] = {0x18, 0xFF, 0xE0, 0x00};
      if (info->type == A8MEDIA_ATR && info->sectorSize == 256) {
        status[0] |= 0x20;
      }
      toAtari(buffer, status, 4, length < 4 ? length : 4);
      return SIO_OK;
    }
    case 0x52:  // 'R' read sector
      sectorReads++;
      return readSector(info, aux, buffer, length);
    case 0x50:  // 'P' put sector
    case 0x57:  // 'W' write sector
    case 0x21:  // '!' format
    case 0x22:  // '"' format enhanced
      return SIO_ERROR;  // write protected
    default:
      return SIO_NAK;
  }
}

// The cassette: the OS reads one record at a time, 131 bytes (two sync
// bytes $55, the control byte, 128 data bytes) into its buffer; the CAS
// file's data chunks hold each with the checksum after it. Other chunks
// (FUJI, baud) are skipped. Writing is refused.
static int cassetteRead(uint16_t buffer, uint16_t length) {
  uint8_t data[A8MEDIA_READ_MAX];
  if ((uint32_t)length + 1 > sizeof(data)) return SIO_NAK;
  while (true) {
    uint8_t header[8];
    if (a8media_read(casOffset, header, sizeof(header)) != sizeof(header)) {
      return SIO_TIMEOUT;  // the end of the tape
    }
    uint32_t size = (uint32_t)header[4] | ((uint32_t)header[5] << 8);
    uint32_t at = casOffset + sizeof(header);
    casOffset = at + size;
    if (memcmp(header, "data", 4) != 0) continue;
    if (size < (uint32_t)length + 1) return SIO_ERROR;
    if (a8media_read(at, data, length + 1u) != length + 1) return SIO_TIMEOUT;
    sectorReads++;
    a8machine_cassetteRead();
    toAtari(buffer, data, length, length);
    // SIO's checksum: the sum with the carry added back in.
    uint32_t sum = 0;
    for (uint32_t i = 0; i < length; i++) {
      sum += data[i];
      if (sum > 0xFF) sum = (sum & 0xFF) + 1;
    }
    return sum == data[length] ? SIO_OK : SIO_CHECKSUM;
  }
}

static void sio(void) {
  uint8_t device = Atari_GetByte(DDEVIC);
  uint8_t unit = Atari_GetByte(DUNIT);
  int result = SIO_TIMEOUT;
  A8MediaInfo info;
  a8media_info(&info);
  bool disk = info.type == A8MEDIA_ATR || info.type == A8MEDIA_XEX;
  if (device == DEVICE_DISK && unit == 1 && disk) {
    result = diskCommand(&info, Atari_GetByte(DCOMND), getWord(DBUFLO),
                         getWord(DBYTLO), getWord(DAUX1));
  } else if (device == DEVICE_CASSETTE && info.type == A8MEDIA_CAS) {
    uint8_t command = Atari_GetByte(DCOMND);
    result = command == 0x52   ? cassetteRead(getWord(DBUFLO), getWord(DBYTLO))
             : command == 0x57 ? SIO_ERROR
                               : SIO_NAK;
  }
  Atari_PutByte(DSTATS, (uint8_t)result);
  CPU_regY = (UBYTE)result;
  CPU_regP = (UBYTE)(CPU_regP & ~(CPU_N_FLAG | CPU_Z_FLAG));
  if (result & 0x80) CPU_regP |= CPU_N_FLAG;
}

// ---------------------------------------------------------------------------
// XEX loader
// ---------------------------------------------------------------------------

static int xexRead(uint8_t *dest, uint32_t length) {
  int got = a8media_read(xexOffset, dest, length);
  if (got > 0) xexOffset += (uint32_t)got;
  return got;
}

static uint8_t xexFinish(void) {
  xexDone = true;
  if (getWord(RUNAD) == 0) {
    putWord(RUNAD, xexHaveFirst ? xexFirstStart : XEX_HALT);
  }
  return XEX_RUN;
}

// Load the next segment; the loader's next step.
static uint8_t xexNext(void) {
  A8MediaInfo info;
  a8media_info(&info);
  if (xexDone || info.type != A8MEDIA_XEX) return XEX_RUN;
  uint8_t header[4];
  if (!xexStarted) {
    xexStarted = true;
    xexOffset = 0;
    putWord(RUNAD, 0);
    if (xexRead(header, 2) != 2 || header[0] != 0xFF || header[1] != 0xFF) {
      return xexFinish();  // not a XEX: RUNAD is the halt loop
    }
  }
  if (xexRead(header, 4) != 4) return xexFinish();
  if (header[0] == 0xFF && header[1] == 0xFF) {  // $FFFF may come again
    header[0] = header[2];
    header[1] = header[3];
    if (xexRead(&header[2], 2) != 2) return xexFinish();
  }
  uint16_t start = (uint16_t)(header[0] | (header[1] << 8));
  uint16_t end = (uint16_t)(header[2] | (header[3] << 8));
  if (end < start) return xexFinish();
  if (!xexHaveFirst) {
    xexFirstStart = start;
    xexHaveFirst = true;
  }
  putWord(INITAD, XEX_INIT_RTS);
  uint32_t left = (uint32_t)(end - start) + 1u;
  uint16_t addr = start;
  uint8_t data[A8MEDIA_READ_MAX];
  while (left > 0) {
    uint32_t chunk = left < sizeof(data) ? left : sizeof(data);
    int got = xexRead(data, chunk);
    if (got <= 0) return xexFinish();
    for (int i = 0; i < got; i++) Atari_PutByte(addr++, data[i]);
    left -= (uint32_t)got;
    if ((uint32_t)got < chunk) return xexFinish();
  }
  xexSegments++;
  return getWord(INITAD) != XEX_INIT_RTS ? XEX_CALL_INIT : XEX_NEXT;
}

// ---------------------------------------------------------------------------
// The core's ESC hook (cpu.c, patched)
// ---------------------------------------------------------------------------

void a8esc_run(UBYTE code) {
  switch (code) {
    case A8SIO_ESC_SIOV:
      sio();
      break;
    case A8SIO_ESC_XEX:
      CPU_regA = xexNext();
      break;
    default:
      break;
  }
}
