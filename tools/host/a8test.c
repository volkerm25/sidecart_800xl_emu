/**
 * File: a8test.c
 * Description: Host (Linux PC) test of the Atari core as the firmware builds
 * it: MCUME pico800's CPU (patched as in the firmware), ANTIC, GTIA and
 * POKEY with rp/src/a8/a8machine.c, a8sio.c and a8sound.c. Runs a number of frames as
 * fast as it can, then prints the speed, the CPU state and the Atari's text
 * screen, and writes the last frame as a PPM picture. With a file (ATR or
 * XEX) it boots that, without BASIC, as the firmware's menu does. Only for
 * development: the OS ROMs are MCUME's arrays (see build.sh), never part of
 * this repo or the firmware.
 *
 *   tools/host/build.sh && tools/host/a8test-xl [frames] [out.ppm] [file]
 *
 * License: GPL v3
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "a8machine.h"
#include "a8media.h"
#include "a8sio.h"
#include "a8sound.h"
#include "a8window.h"
#include "pokey.h"
#include "antic.h"
#include "atari.h"
#include "colours.h"
#include "cpu.h"

#define PROGMEM
#if defined(A8TEST_OS_XL)
#include "romatarixl.h"
#define A8TEST_MACHINE A8MACHINE_XL
#else
#include "romatariosb.h"
#define A8TEST_MACHINE A8MACHINE_800
#endif

static uint8_t os16k[16384];
static uint8_t frame[240][320];
static unsigned long frames;

void emu_printf(const char *text) { (void)text; }

void emu_DrawLinePal16(unsigned char *VBuf, int width, int height, int line) {
  (void)height;
  if (line >= 0 && line < 240) memcpy(frame[line], VBuf, (size_t)width);
}

uint8_t a8test_window[0x10000];

void emu_DrawVsync(void) {
  a8sound_frame();
  frames++;
}

// The drive, from a file on the PC (the firmware reads the SD card on
// core 0 instead, a8media.c).
static FILE *media;
static A8MediaInfo mediaInfo;

void a8media_info(A8MediaInfo *info) { *info = mediaInfo; }

int a8media_read(uint32_t offset, uint8_t *dest, uint32_t length) {
  if (media == NULL || fseek(media, (long)offset, SEEK_SET) != 0) return -1;
  return (int)fread(dest, 1, length, media);
}

static int mount(const char *path) {
  media = fopen(path, "rb");
  if (media == NULL) return 0;
  size_t n = strlen(path);
  if (n > 4 && strcasecmp(path + n - 4, ".atr") == 0) {
    uint8_t h[16];
    if (fread(h, 1, 16, media) != 16 || h[0] != 0x96 || h[1] != 0x02) return 0;
    uint32_t size = ((uint32_t)h[2] | ((uint32_t)h[3] << 8) |
                     ((uint32_t)h[6] << 16)) * 16u;
    mediaInfo.type = A8MEDIA_ATR;
    mediaInfo.sectorSize = (uint16_t)(h[4] | (h[5] << 8));
    mediaInfo.sectors = mediaInfo.sectorSize == 128 ? size / 128
                                                    : 3 + (size - 384) / 256;
  } else {
    mediaInfo.type = A8MEDIA_XEX;
    mediaInfo.sectorSize = 128;
    mediaInfo.sectors = 1;
  }
  return 1;
}

// Atari internal screen codes to ASCII: 0x00-0x3F are ' '..'_', 0x60-0x7F
// lower case, 0x40-0x5F graphics ('#'); inverse video (bit 7) as '_'
// unless it is a space (the cursor).
static char screenCodeToAscii(uint8_t code) {
  if (code & 0x80) return '_';
  if (code < 0x40) return (char)(code + 0x20);
  if (code >= 0x60) return (char)code;
  return '#';
}

static void writePpm(const char *path) {
  FILE *f = fopen(path, "wb");
  if (f == NULL) return;
  fprintf(f, "P6\n320 240\n255\n");
  for (int y = 0; y < 240; y++) {
    for (int x = 0; x < 320; x++) {
      unsigned int rgb = colourtable[frame[y][x]];
      fputc((rgb >> 16) & 0xFF, f);
      fputc((rgb >> 8) & 0xFF, f);
      fputc(rgb & 0xFF, f);
    }
  }
  fclose(f);
}

int main(int argc, char **argv) {
  int count = argc > 1 ? atoi(argv[1]) : 300;
  const char *ppm = argc > 2 ? argv[2] : "a8test.ppm";

  memset(os16k, 0xFF, sizeof(os16k));
  if (sizeof(romos) == 16384) {
    memcpy(os16k, romos, 16384);
  } else {
    memcpy(os16k + 0x1800, romos, sizeof(romos));  // OS-B at $D800
  }
  // The SIO trap, as a8roms puts it into the flash copy, with the XL OS's
  // checksum over $E000-$FFFF (at $FFF8) corrected.
  uint32_t before = 0;
  for (uint32_t a = 0xE000; a <= 0xFFFF; a++) {
    if (a != 0xFFF8 && a != 0xFFF9) before += os16k[a - 0xC000];
  }
  os16k[A8SIO_SIOV - 0xC000] = 0xD2;
  os16k[A8SIO_SIOV - 0xC000 + 1] = A8SIO_ESC_SIOV;
  os16k[A8SIO_SIOV - 0xC000 + 2] = 0x60;
  uint16_t storedSum = (uint16_t)(os16k[0x3FF8] | (os16k[0x3FF9] << 8));
  if ((uint16_t)before == storedSum) {
    uint16_t sum = (uint16_t)(before - 0x4C - 0x33 - 0xC9 + 0xD2 + 0x60);
    sum = (uint16_t)(sum + A8SIO_ESC_SIOV);
    os16k[0x3FF8] = (uint8_t)sum;
    os16k[0x3FF9] = (uint8_t)(sum >> 8);
  }
  if (argc > 3 && !mount(argv[3])) {
    fprintf(stderr, "cannot mount %s\n", argv[3]);
    return 1;
  }
  A8MachineRoms roms = {A8TEST_MACHINE, os16k, NULL};
  a8machine_init(&roms);
  if (argc > 3) {
    a8machine_holdOption(120);
    a8sio_reset();
    a8machine_coldStart();
  }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);
  for (int i = 0; i < count; i++) a8machine_frame();
  clock_gettime(CLOCK_MONOTONIC, &t1);
  double s = (double)(t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;

  printf("%s, %lu frames in %.3f s = %.0f fps (host)\n",
         A8TEST_MACHINE == A8MACHINE_XL ? "800XL" : "800", frames, s,
         frames / s);
  printf("PC %04X A%02X X%02X Y%02X S%02X P%02X PORTB %02X\n", CPU_regPC,
         CPU_regA, CPU_regX, CPU_regY, CPU_regS, CPU_regP,
         a8machine_portb());
  uint16_t savmsc =
      (uint16_t)(a8machine_peek(0x58) | (a8machine_peek(0x59) << 8));
  printf("SAVMSC %04X  sector reads %u  XEX segments %u\n", savmsc,
         (unsigned)a8sio_sectorReads(), (unsigned)a8sio_xexSegments());
  const volatile uint16_t *ym = A8WINDOW_WORDS(A8WINDOW_YM_OFFSET);
  printf("POKEY AUDF %02X %02X %02X %02X AUDC %02X %02X %02X %02X AUDCTL %02X\n",
         POKEY_AUDF[0], POKEY_AUDF[1], POKEY_AUDF[2], POKEY_AUDF[3],
         POKEY_AUDC[0], POKEY_AUDC[1], POKEY_AUDC[2], POKEY_AUDC[3],
         POKEY_AUDCTL[0]);
  printf("YM");
  for (int i = 0; i < 6; i++) printf(" %02X %02X", ym[i] >> 8, ym[i] & 0xFF);
  printf("\n");
  for (int row = 0; row < 24; row++) {
    char line[41];
    for (int col = 0; col < 40; col++) {
      line[col] =
          screenCodeToAscii(a8machine_peek((uint16_t)(savmsc + row * 40 + col)));
    }
    line[40] = '\0';
    printf("|%s|\n", line);
  }
  writePpm(ppm);
  return 0;
}
