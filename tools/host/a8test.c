/**
 * File: a8test.c
 * Description: Host (Linux PC) test of the Atari core as the firmware builds
 * it: MCUME pico800's CPU, ANTIC, GTIA and POKEY with rp/src/a8/a8machine.c.
 * Runs a number of frames as fast as it can, then prints the speed, the
 * CPU state and the Atari's text screen, and writes the last frame as a
 * PPM picture. Only for development: the ROMs come from files given on the
 * command line (or MCUME's arrays, see build.sh), never from this repo.
 *
 *   tools/host/build.sh && tools/host/a8test [frames] [out.ppm]
 *
 * License: GPL v3
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "a8machine.h"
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

void emu_DrawVsync(void) { frames++; }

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
  A8MachineRoms roms = {A8TEST_MACHINE, os16k, NULL};
  a8machine_init(&roms);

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
  printf("SAVMSC %04X\n", savmsc);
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
