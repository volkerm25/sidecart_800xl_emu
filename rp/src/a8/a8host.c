/**
 * File: a8host.c
 * Description: Runs the Atari core on core 1 and implements the MCUME
 * platform calls the core makes (see a8host.h). The picture goes to the ST
 * through a8video; input comes from it through a8input (a8machine_input).
 * The host paces the core to the PAL frame rate and measures how long
 * frames take.
 * License: GPL v3
 */

#include "a8host.h"

#include <string.h>

#include "a8cart.h"
#include "a8cartstore.h"
#include "a8core.h"
#include "a8machine.h"
#include "a8media.h"
#include "a8roms.h"
#include "a8sio.h"
#include "a8sound.h"
#include "a8state.h"
#include "a8video.h"
#include "a8window.h"
#include "antic.h"
#include "cpu.h"
#include "ff.h"
#include "gtia.h"
#include "hardware/irq.h"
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
static volatile uint32_t videoWindowUs = 0;
static uint32_t videoUs = 0;  // hand-over time in the current window
static uint32_t windowStartUs = 0;
static uint32_t busyUs = 0;  // emulating time in the current window
static uint32_t frameStartUs = 0;
static uint32_t nextFrameUs = 0;  // when the next frame may start
static volatile bool turbo = false;
// In turbo every second frame is not shown: the ST has 50 a second, and
// core 0 converts no more than usual. Set for the frame that comes next.
static bool skipVideo = false;

// ---------------------------------------------------------------------------
// MCUME platform calls
// ---------------------------------------------------------------------------

void emu_printf(const char *text) { (void)text; }

// ANTIC hands over 240 lines of 320 pixels (Atari colours), all of them
// for the ST.
void __not_in_flash_func(emu_DrawLinePal16)(unsigned char *VBuf, int width,
                                            int height, int line) {
  (void)width;
  (void)height;
  if (!skipVideo && line >= 0 && line < A8WINDOW_LINES) {
    uint32_t start = time_us_32();
    a8video_line(line, VBuf);
    videoUs += time_us_32() - start;
  }
}

// Called by ANTIC at the end of every frame: measure, then wait until the
// frame's 20,056 us are up (in turbo half of them). A core that falls more
// than a frame behind starts afresh instead of racing to catch up.
void __not_in_flash_func(emu_DrawVsync)(void) {
  if (!skipVideo) a8video_frameEnd(GTIA_COLBK);
  a8sound_frame();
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
    videoWindowUs = videoUs;
    videoUs = 0;
  }

  skipVideo = turbo && !skipVideo;
  nextFrameUs += turbo ? A8HOST_FRAME_US / 2 : A8HOST_FRAME_US;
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

// Requests from core 0, taken by core 1 between two frames.
static volatile bool pauseRequested = false;
static volatile bool pausedNow = false;
#define BOOT_NONE 0
#define BOOT_WITH_BASIC 1
#define BOOT_WITHOUT_BASIC 2
#define BOOT_CASSETTE 3
static volatile int bootRequested = BOOT_NONE;
static volatile bool ejectCartRequested = false;

// OPTION held this long after a cold start without BASIC: the XL OS reads
// it early in its power-on code.
#define OPTION_HOLD_FRAMES 100

// Core 1 waits here, in RAM, while the Atari is paused: core 0 may then
// write the flash (the F10 menu saves the model).
static void __no_inline_not_in_flash_func(waitWhilePaused)(void) {
  pausedNow = true;
  while (pauseRequested) {
    tight_loop_contents();
  }
  pausedNow = false;
}

static void core1Main(void) {
  a8machine_init(&roms);
  windowStartUs = time_us_32();
  frameStartUs = windowStartUs;
  nextFrameUs = windowStartUs;
  hostRunning = true;
  while (true) {
    a8machine_frame();
    if (pauseRequested) {
      waitWhilePaused();
      // Start pacing afresh instead of racing to catch up.
      nextFrameUs = time_us_32();
      frameStartUs = nextFrameUs;
    }
    int boot = bootRequested;
    if (boot != BOOT_NONE) {
      bootRequested = BOOT_NONE;
      if (ejectCartRequested) {
        ejectCartRequested = false;
        a8cart_set(0, NULL, NULL, 0);
      }
      a8sio_reset();
      a8machine_holdOption(boot == BOOT_WITH_BASIC ? 0 : OPTION_HOLD_FRAMES);
      a8machine_bootCassette(boot == BOOT_CASSETTE);
      a8machine_coldStart();
    }
  }
}

void a8host_setPaused(bool paused) {
  pauseRequested = paused;
  if (!paused || !hostRunning) return;
  // Wait (briefly) until core 1 has stopped between two frames. It may be
  // waiting for a read from the drive meanwhile, which this serves.
  absolute_time_t until = make_timeout_time_ms(100);
  while (!pausedNow && absolute_time_diff_us(get_absolute_time(), until) > 0) {
    a8media_poll();
  }
  a8sound_silence();
}

bool a8host_switchModel(void) {
  if (roms.machine != A8MACHINE_XL || !pausedNow) return false;
  a8machine_setXe(!a8machine_isXe());
  a8host_boot(true);
  return true;
}

void a8host_setTurbo(bool on) { turbo = on; }

bool a8host_isTurbo(void) { return turbo; }

void a8host_boot(bool withBasic) {
  bootRequested = withBasic ? BOOT_WITH_BASIC : BOOT_WITHOUT_BASIC;
}

void a8host_bootCassette(void) { bootRequested = BOOT_CASSETTE; }

void a8host_ejectCartridge(void) {
  a8cartstore_forget();
  ejectCartRequested = true;
}

// Writing the cartridge to flash takes core 1's code away: stop core 1
// between two frames, hold it in reset, and start it afresh, which
// cold-starts the Atari with the cartridge. Its RAM serves as the buffer.
const char *a8host_insertCartridge(const char *name) {
  a8host_setPaused(true);
  while (multicore_fifo_rvalid()) {
    tight_loop_contents();  // the converter takes the lines core 1 posted
  }
  irq_set_enabled(SIO_IRQ_PROC0, false);
  multicore_reset_core1();
  hostRunning = false;
  pauseRequested = false;
  pausedNow = false;
  bootRequested = BOOT_NONE;
  ejectCartRequested = false;
  const char *error =
      a8cartstore_insert(name, a8machine_ram, sizeof(a8machine_ram));
  a8sio_reset();
  multicore_launch_core1(core1Main);
  a8video_startConverter();
  return error;
}

bool a8host_start(void) {
  // Core 1 is not running yet: the Atari's RAM is free to read the ROMs
  // through.
  if (!a8roms_load(a8machine_ram, sizeof(a8machine_ram), &roms)) return false;
  a8video_init();
  a8video_setFont(roms.os16k + 0x2000);  // the character set at $E000
  multicore_launch_core1(core1Main);
  a8video_startConverter();
  return true;
}

void a8host_stop(void) {
  irq_set_enabled(SIO_IRQ_PROC0, false);  // the converter's FIFO interrupt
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
  stats->videoWindowUs = videoWindowUs;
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
  stats->dmactl = ANTIC_DMACTL;
  stats->dlist = ANTIC_dlist;
  stats->ypos = (uint16_t)ANTIC_ypos;
  for (int i = 0; i < 4; i++) {
    stats->audf[i] = POKEY_AUDF[i];
    stats->audc[i] = POKEY_AUDC[i];
  }
  stats->audctl = POKEY_AUDCTL[0];
}

// Dump layout, little endian:
//   0   "A8DUMP01"
//   8   PC (2), A, X, Y, S, P, PORTB
//   16  machine (A8MACHINE_*), core 1 paused (1) or not (0)
//   20  frames (4)
//   24  ANTIC DMACTL, CHACTL, DLIST (2), HSCROL, VSCROL, PMBASE, CHBASE,
//       NMIEN, NMIST, scan line (2)
//   36  GTIA COLPM0-3, COLPF0-3, COLBK, PRIOR, GRACTL
//   48  POKEY AUDF1-4, AUDC1-4, AUDCTL, IRQEN, IRQST, SKCTL, SKSTAT, KBCODE
//   64  drive 1: sector reads (4), XEX segments (4)
//   256 the 64 KB of RAM (also what lies under the ROMs)
#define DUMP_HEADER_SIZE 256

bool a8host_writeDump(const char *path) {
  uint8_t header[DUMP_HEADER_SIZE];
  memset(header, 0, sizeof(header));
  a8host_setPaused(true);
  memcpy(header, "A8DUMP01", 8);
  uint16_t pc = CPU_regPC;
  header[8] = (uint8_t)pc;
  header[9] = (uint8_t)(pc >> 8);
  header[10] = CPU_regA;
  header[11] = CPU_regX;
  header[12] = CPU_regY;
  header[13] = CPU_regS;
  header[14] = CPU_regP;
  header[15] = a8machine_portb();
  header[16] = (uint8_t)roms.machine;
  header[17] = pausedNow ? 1 : 0;
  uint32_t frames = frameCount;
  memcpy(&header[20], &frames, 4);
  const uint8_t antic[] = {ANTIC_DMACTL,
                           ANTIC_CHACTL,
                           (uint8_t)ANTIC_dlist,
                           (uint8_t)(ANTIC_dlist >> 8),
                           ANTIC_HSCROL,
                           ANTIC_VSCROL,
                           ANTIC_PMBASE,
                           ANTIC_CHBASE,
                           ANTIC_NMIEN,
                           ANTIC_NMIST,
                           (uint8_t)ANTIC_ypos,
                           (uint8_t)(ANTIC_ypos >> 8)};
  memcpy(&header[24], antic, sizeof(antic));
  const uint8_t gtia[] = {GTIA_COLPM0, GTIA_COLPM1, GTIA_COLPM2, GTIA_COLPM3,
                          GTIA_COLPF0, GTIA_COLPF1, GTIA_COLPF2, GTIA_COLPF3,
                          GTIA_COLBK,  GTIA_PRIOR,  GTIA_GRACTL};
  memcpy(&header[36], gtia, sizeof(gtia));
  memcpy(&header[48], POKEY_AUDF, 4);
  memcpy(&header[52], POKEY_AUDC, 4);
  header[56] = POKEY_AUDCTL[0];
  header[57] = POKEY_IRQEN;
  header[58] = POKEY_IRQST;
  header[59] = POKEY_SKCTL;
  header[60] = POKEY_SKSTAT;
  header[61] = POKEY_KBCODE;
  uint32_t counts[2] = {a8sio_sectorReads(), a8sio_xexSegments()};
  memcpy(&header[64], counts, sizeof(counts));
  FIL file;
  UINT written = 0;
  bool ok = f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
  if (ok) {
    ok = f_write(&file, header, sizeof(header), &written) == FR_OK &&
         written == sizeof(header);
    ok = ok &&
         f_write(&file, a8machine_ram, sizeof(a8machine_ram), &written) ==
             FR_OK &&
         written == sizeof(a8machine_ram);
    ok = (f_close(&file) == FR_OK) && ok;
  }
  a8host_setPaused(false);
  return ok;
}

// ---------------------------------------------------------------------------
// Saved states: a header, then the state as a8state writes it.
// ---------------------------------------------------------------------------

#define STATE_MAGIC "A8STATE1"
// The header's machine for a 130XE; A8MACHINE_XL is an 800XL.
#define STATE_MACHINE_XE 2

typedef struct {
  char magic[8];
  uint32_t machine;  // A8MACHINE_*, or STATE_MACHINE_XE
  uint32_t size;     // bytes after the header
  A8HostStateNames names;
} StateHeader;

static FIL *stateFile;
static uint32_t stateBytes;

static bool stateCount(void *data, unsigned size) {
  (void)data;
  stateBytes += size;
  return true;
}

static bool stateWrite(void *data, unsigned size) {
  UINT done = 0;
  return f_write(stateFile, data, size, &done) == FR_OK && done == size;
}

static bool stateRead(void *data, unsigned size) {
  UINT done = 0;
  return f_read(stateFile, data, size, &done) == FR_OK && done == size;
}

const char *a8host_saveState(const char *path, const A8HostStateNames *names) {
  StateHeader header;
  memset(&header, 0, sizeof(header));
  memcpy(header.magic, STATE_MAGIC, sizeof(header.magic));
  header.machine =
      a8machine_isXe() ? STATE_MACHINE_XE : (uint32_t)roms.machine;
  header.names = *names;
  FIL file;
  if (f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
    return "Cannot create the state file";
  }
  a8host_setPaused(true);
  stateBytes = 0;
  a8state_save(stateCount);
  header.size = stateBytes;
  stateFile = &file;
  bool ok = stateWrite(&header, sizeof(header)) && a8state_save(stateWrite);
  a8host_setPaused(false);
  ok = (f_close(&file) == FR_OK) && ok;
  if (!ok) {
    f_unlink(path);  // a broken state is worse than none
    return "Cannot write the state file";
  }
  return NULL;
}

// Open path and read its header; on success the file stays open.
static const char *openState(const char *path, FIL *file,
                             StateHeader *header) {
  FRESULT result = f_open(file, path, FA_READ);
  if (result == FR_NO_FILE) return "No saved state for this game";
  if (result != FR_OK) return "Cannot open the state file";
  stateFile = file;
  if (!stateRead(header, sizeof(*header)) ||
      memcmp(header->magic, STATE_MAGIC, sizeof(header->magic)) != 0 ||
      f_size(file) != sizeof(*header) + header->size) {
    f_close(file);
    return "Not a saved state";
  }
  uint32_t machine = header->machine == STATE_MACHINE_XE ? A8MACHINE_XL
                                                         : header->machine;
  if (machine != (uint32_t)roms.machine) {
    f_close(file);
    return "State saved on the other Atari";
  }
  header->names.game[A8HOST_NAME_SIZE - 1] = '\0';
  header->names.drive[A8HOST_NAME_SIZE - 1] = '\0';
  header->names.cart[A8HOST_NAME_SIZE - 1] = '\0';
  return NULL;
}

const char *a8host_readStateNames(const char *path, A8HostStateNames *names) {
  FIL file;
  StateHeader header;
  const char *error = openState(path, &file, &header);
  if (error != NULL) return error;
  f_close(&file);
  *names = header.names;
  return NULL;
}

const char *a8host_loadState(const char *path) {
  FIL file;
  StateHeader header;
  const char *error = openState(path, &file, &header);
  if (error != NULL) return error;
  stateBytes = 0;
  a8state_save(stateCount);  // the size this build reads
  // A state from before the 130XE lacks only its extended memory.
  bool withXe = stateBytes == header.size;
  if (!withXe && stateBytes - A8MACHINE_XE_SIZE != header.size) {
    f_close(&file);
    return "State from another version";
  }
  a8host_setPaused(true);
  // The model the state was saved on, for this session.
  if (roms.machine == A8MACHINE_XL) {
    a8machine_setXe(header.machine == STATE_MACHINE_XE);
  }
  bool ok = a8state_load(stateRead, withXe);
  if (!ok) bootRequested = BOOT_WITH_BASIC;  // half a state will not run
  a8host_setPaused(false);
  f_close(&file);
  return ok ? NULL : "State file broken, Atari restarted";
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
