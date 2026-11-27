/**
 * File: a8host.c
 * Description: Runs the Atari core on core 1 and implements the MCUME
 * platform calls the core makes (see a8host.h). Phase 0: no picture, sound
 * or input reaches the ST yet; the host only paces the core to the PAL
 * frame rate and measures how long frames take.
 * License: GPL v3
 */

#include "a8host.h"

#include <string.h>

#include "a8core.h"
#include "a8machine.h"
#include "a8roms.h"
#include "antic.h"
#include "cpu.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pokey.h"

static A8MachineRoms roms;

// Written by core 1 only, read by core 0.
static volatile bool hostRunning = false;
static volatile uint32_t frameCount = 0;
static volatile uint32_t lastWindowUs = 0;
static volatile uint32_t busyWindowUs = 0;
static volatile uint32_t worstFrameUs = 0;
static uint32_t windowStartUs = 0;
static uint32_t busyUs = 0;  // emulating time in the current window
static uint32_t frameStartUs = 0;
static uint32_t nextFrameUs = 0;  // when the next frame may start

// ---------------------------------------------------------------------------
// MCUME platform calls
// ---------------------------------------------------------------------------

void emu_printf(const char *text) { (void)text; }

// ANTIC hands over 240 lines of 320 pixels (palette indices). Phase 0: not
// shown yet.
void __not_in_flash_func(emu_DrawLinePal16)(unsigned char *VBuf, int width,
                                            int height, int line) {
  (void)VBuf;
  (void)width;
  (void)height;
  (void)line;
}

// Called by ANTIC at the end of every frame: measure, then wait until the
// frame's 20,056 us are up. A core that falls more than a frame behind
// starts afresh instead of racing to catch up.
void __not_in_flash_func(emu_DrawVsync)(void) {
  uint32_t now = time_us_32();
  uint32_t busy = now - frameStartUs;
  busyUs += busy;
  uint32_t frames = frameCount + 1;
  frameCount = frames;
  // The first window includes the boot of the OS; skip it.
  if (frames > A8HOST_WINDOW_FRAMES && busy > worstFrameUs) {
    worstFrameUs = busy;
  }
  if ((frames % A8HOST_WINDOW_FRAMES) == 0) {
    lastWindowUs = now - windowStartUs;
    windowStartUs = now;
    busyWindowUs = busyUs;
    busyUs = 0;
  }

  nextFrameUs += A8HOST_FRAME_US;
  if ((int32_t)(nextFrameUs - now) < -(int32_t)A8HOST_FRAME_US) {
    nextFrameUs = now;
  }
  while ((int32_t)(nextFrameUs - time_us_32()) > 0) {
    tight_loop_contents();
  }
  frameStartUs = time_us_32();
}

// ---------------------------------------------------------------------------
// Host
// ---------------------------------------------------------------------------

static void core1Main(void) {
  a8machine_init(&roms);
  windowStartUs = time_us_32();
  frameStartUs = windowStartUs;
  nextFrameUs = windowStartUs;
  hostRunning = true;
  while (true) {
    a8machine_frame();
  }
}

bool a8host_start(void) {
  // Core 1 is not running yet: the Atari's RAM is free to read the ROMs
  // through.
  if (!a8roms_load(a8machine_ram, sizeof(a8machine_ram), &roms)) return false;
  multicore_launch_core1(core1Main);
  return true;
}

void a8host_stop(void) {
  multicore_reset_core1();
  hostRunning = false;
}

void a8host_getStats(A8HostStats *stats) {
  stats->running = hostRunning;
  stats->machine = roms.machine;
#if defined(A8_ROMS_IN_RAM) && (A8_ROMS_IN_RAM != 0)
  stats->romsInRam = true;
#else
  stats->romsInRam = false;
#endif
  stats->frames = frameCount;
  stats->lastWindowUs = lastWindowUs;
  stats->busyWindowUs = busyWindowUs;
  stats->worstFrameUs = worstFrameUs;
  uint16_t pc = CPU_regPC;
  stats->pc = pc;
  stats->a = CPU_regA;
  stats->x = CPU_regX;
  stats->y = CPU_regY;
  stats->sp = CPU_regS;
  stats->p = CPU_regP;
  for (int i = 0; i < 3; i++) {
    stats->code[i] = a8machine_peek((uint16_t)(pc + i));
  }
  stats->portb = a8machine_portb();
  stats->nmien = ANTIC_NMIEN;
  stats->irqen = POKEY_IRQEN;
}

// Atari internal screen codes to ASCII: 0x00-0x3F are ' '..'_', 0x60-0x7F
// lower case, 0x40-0x5F graphics ('#'); inverse video (bit 7) as '_'.
static char screenCodeToAscii(uint8_t code) {
  if (code & 0x80) return '_';
  if (code < 0x40) return (char)(code + 0x20);
  if (code >= 0x60) return (char)code;
  return '#';
}

void a8host_getScreenRow(int row, char *out) {
  uint16_t savmsc =
      (uint16_t)(a8machine_peek(0x58) | (a8machine_peek(0x59) << 8));
  for (int col = 0; col < 40; col++) {
    out[col] = screenCodeToAscii(
        a8machine_peek((uint16_t)(savmsc + row * 40 + col)));
  }
  out[40] = '\0';
}
