/**
 * File: a8machine.c
 * Description: The Atari 8-bit machine around the MCUME pico800 core (see
 * a8machine.h).
 * License: GPL v3
 *
 * Memory map. Every CPU and ANTIC access goes through Atari_GetByte and
 * Atari_PutByte (the core is built with PAGED_MEM). They look the page up
 * in readMap / writeMap: a pointer to 256 bytes of RAM or ROM, or NULL for
 * the I/O pages $D000-$D7FF, which go to the chips. Writes to ROM land in
 * a sink page. The maps change only when PORTB does.
 *
 *   800 (OS-B):  $0000-$BFFF RAM, $C000-$CFFF unmapped ($FF),
 *                $D800-$FFFF OS-B
 *   800XL:       $0000-$FFFF RAM, overlaid by PORTB (PIA port B output;
 *                pins set as inputs read 1 through the pull-ups):
 *                bit 0 = 1  OS ROM at $C000-$CFFF and $D800-$FFFF
 *                bit 1 = 0  BASIC at $A000-$BFFF
 *                bit 7 = 0  self-test at $5000-$57FF (only with bit 0 = 1)
 *                130XE: 64 KB more in four banks of 16 KB, bits 2-3
 *                select one; bit 4 = 0 shows it to the CPU at
 *                $4000-$7FFF, bit 5 = 0 to ANTIC (a8machine_anticGetByte)
 *
 * The PIA is emulated here, not by the core's pia.c: that masks the
 * register number with 0xff03 when writing, so PACTL and PBCTL were never
 * written, and it has no XL memory control.
 */

#include "a8machine.h"

#include <string.h>

#include "a8cart.h"
#include "a8core.h"
#include "akey.h"
#include "antic.h"
#include "cpu.h"
#include "gtia.h"
#include "pokey.h"

#if defined(A8_HOST_TEST)
#define __not_in_flash_func(f) f  // tools/host: no RP2040
#else
#include "pico.h"
#endif

// ---------------------------------------------------------------------------
// Globals the core expects from MCUME's atari800.c
// ---------------------------------------------------------------------------

int tv_mode = TV_PAL;
UBYTE INPUT_key_consol = 0x07;  // bits 0-2 START, SELECT, OPTION, 1 = up
// memory.h declares it. With PAGED_MEM the core reads memory through
// Atari_GetByte, except ANTIC's player/missile DMA (pmg_dma), which reads
// memory + PMBASE directly: a8machine_init points it at the RAM. (Player
// graphics in a cartridge's or the OS's ROM show the RAM under them.)
unsigned char *memory;

// POKEY sound synthesis (pokeysnd.c) is not built: the sound goes to the
// ST's YM2149 as translated registers. pokey.c still refers to these.
int POKEYSND_stereo_enabled = 0;
static void noVolOnly(void) {}
void (*POKEYSND_UpdateVolOnly)(void) = noVolOnly;
void POKEYSND_UpdateSerio(int out, int data) {
  (void)out;
  (void)data;
}
// Every write to an audio register (AUDF, AUDC, AUDCTL, STIMER, SKCTL).
// The YM2149 translation will hook in here.
void POKEYSND_Update(UWORD addr, UBYTE val, UBYTE chip, UBYTE gain) {
  (void)addr;
  (void)val;
  (void)chip;
  (void)gain;
}

// Serial port bytes (SIO). Disk access goes through the SIOV trap instead;
// nothing is connected to POKEY's serial port.
void SIO_PutByte(int byte) { (void)byte; }
int SIO_GetByte(void) { return 0; }

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

uint8_t a8machine_ram[0x10000];
A8MachineInput a8machine_input;

uint8_t a8machine_xeRam[A8MACHINE_XE_SIZE];
// With the XL OS: a 130XE (true) or an 800XL, which ignores PORTB bits 2-5.
static volatile bool xe = false;

static const uint8_t *readMap[256];
static uint8_t *writeMap[256];
static uint8_t romSink[256];
static uint8_t unmapped[256];  // $FF, for pages nothing answers

static A8MachineRoms roms;

// PIA registers. CRA/CRB bit 2 selects the data register (1) or the data
// direction register (0) at PORTA/PORTB.
static uint8_t pactl, pbctl;
static uint8_t ddra, ora, ddrb, orb;

static void mapRam(int firstPage, int pages) {
  for (int p = firstPage; p < firstPage + pages; p++) {
    readMap[p] = &a8machine_ram[p << 8];
    writeMap[p] = &a8machine_ram[p << 8];
  }
}

static void mapRom(int firstPage, int pages, const uint8_t *rom) {
  for (int p = 0; p < pages; p++) {
    readMap[firstPage + p] = rom + (p << 8);
    writeMap[firstPage + p] = romSink;
  }
}

static void mapUnmapped(int firstPage, int pages) {
  for (int p = firstPage; p < firstPage + pages; p++) {
    readMap[p] = unmapped;
    writeMap[p] = romSink;
  }
}

// What the PIA drives on port B: the output register where the pin is an
// output, 1 (pull-up) where it is an input.
static uint8_t portbPins(void) { return (uint8_t)((orb & ddrb) | ~ddrb); }

uint8_t a8machine_portb(void) { return portbPins(); }

// $4000-$7FFF as the CPU (bit 4) or ANTIC (bit 5) sees it: the bank bits
// 2-3 select when the bit is 0, else the main RAM.
static uint8_t *xeView(uint8_t portb, uint8_t bit) {
  if (portb & bit) return &a8machine_ram[0x4000];
  return &a8machine_xeRam[((portb >> 2) & 0x03) * 0x4000];
}

// The XL's PORTB memory control, with the 130XE's banks.
static void updateXlMap(void) {
  uint8_t portb = portbPins();
  bool os = (portb & 0x01) != 0;
  if (!xe) portb |= 0x30;  // an 800XL: main RAM for both
  uint8_t *cpuView = xeView(portb, 0x10);
  uint8_t *anticView = xeView(portb, 0x20);
  for (int p = 0; p < 0x40; p++) {
    readMap[0x40 + p] = cpuView + (p << 8);
    writeMap[0x40 + p] = cpuView + (p << 8);
  }
  // ANTIC reads through the core's pointer where it sees other memory than
  // the CPU, or where both see a bank (the core reads players from the main
  // RAM directly otherwise).
  ANTIC_xe_ptr = (cpuView == anticView && cpuView == &a8machine_ram[0x4000])
                     ? NULL
                     : anticView;
  if (os) {
    mapRom(0xC0, 0x10, roms.os16k);                // $C000-$CFFF
    mapRom(0xD8, 0x28, roms.os16k + 0x1800);       // $D800-$FFFF
  } else {
    mapRam(0xC0, 0x10);
    mapRam(0xD8, 0x28);
  }
  if (os && (portb & 0x80) == 0) {
    mapRom(0x50, 0x08, roms.os16k + 0x1000);       // self-test $5000-$57FF
  }
}

// $8000-$BFFF: the cartridge where it shows, else the XL's BASIC (PORTB bit
// 1 clear) at $A000, else RAM. On the XL, TRIG3 tells the OS whether the
// cartridge shows at $A000.
static void mapCartArea(void) {
  if (a8cart_8000 != NULL) {
    mapRom(0x80, 0x20, a8cart_8000);
  } else {
    mapRam(0x80, 0x20);
  }
  bool xl = roms.machine == A8MACHINE_XL;
  if (a8cart_a000 != NULL) {
    mapRom(0xA0, 0x20, a8cart_a000);
  } else if (xl && (portbPins() & 0x02) == 0 && roms.basic != NULL) {
    mapRom(0xA0, 0x20, roms.basic);
  } else {
    mapRam(0xA0, 0x20);
  }
  if (xl) GTIA_TRIG[3] = (a8cart_a000 != NULL) ? 1 : 0;
}

void a8machine_cartChanged(void) { mapCartArea(); }

static void buildMap(void) {
  memset(unmapped, 0xFF, sizeof(unmapped));
  for (int p = 0xD0; p < 0xD8; p++) {
    readMap[p] = NULL;  // I/O
    writeMap[p] = NULL;
  }
  mapRam(0x00, 0xC0);
  if (roms.machine == A8MACHINE_XL) {
    updateXlMap();
  } else {
    ANTIC_xe_ptr = NULL;
    mapUnmapped(0xC0, 0x10);
    mapRom(0xD8, 0x28, roms.os16k + 0x1800);
  }
  mapCartArea();
}

// ---------------------------------------------------------------------------
// PIA
// ---------------------------------------------------------------------------

int Atari_PORT(int num) {
  if (num != 0) return 0xFF;  // 800: joysticks 3 and 4, not connected
  uint8_t value = 0xFF;
  for (int j = 0; j < 2; j++) {
    uint8_t dirs = a8machine_input.joy[j] & 0x0F;
    value &= (uint8_t)~(dirs << (j * 4));
  }
  return value;
}

static uint8_t piaRead(uint16_t addr) {
  switch (addr & 0x03) {
    case 0:  // PORTA: joysticks 1 and 2
      if ((pactl & 0x04) == 0) return ddra;
      return (uint8_t)((ora & ddra) | ((uint8_t)Atari_PORT(0) & ~ddra));
    case 1:  // PORTB
      if ((pbctl & 0x04) == 0) return ddrb;
      if (roms.machine == A8MACHINE_XL) return portbPins();
      return (uint8_t)((orb & ddrb) | ((uint8_t)Atari_PORT(1) & ~ddrb));
    case 2:
      return pactl;
    default:
      return pbctl;
  }
}

static void piaWrite(uint16_t addr, uint8_t value) {
  switch (addr & 0x03) {
    case 0:
      if (pactl & 0x04) {
        ora = value;
      } else {
        ddra = value;
      }
      break;
    case 1:
      if (pbctl & 0x04) {
        orb = value;
      } else {
        ddrb = value;
      }
      if (roms.machine == A8MACHINE_XL) {
        updateXlMap();
        mapCartArea();
      }
      break;
    case 2:
      pactl = value;
      break;
    default:
      pbctl = value;
      break;
  }
}

static void piaReset(void) {
  pactl = pbctl = 0;
  ddra = ora = ddrb = orb = 0;
}

// ---------------------------------------------------------------------------
// CPU and ANTIC bus
// ---------------------------------------------------------------------------

uint8 __not_in_flash_func(Atari_GetByte)(uint16 addr) {
  const uint8_t *page = readMap[addr >> 8];
  if (page != NULL) return page[addr & 0xFF];
  switch (addr & 0xFF00) {
    case 0xD000:
      return GTIA_GetByte(addr, FALSE);
    case 0xD200:
      return POKEY_GetByte(addr, FALSE);
    case 0xD300:
      return piaRead(addr);
    case 0xD400:
      return ANTIC_GetByte(addr, FALSE);
    case 0xD500:
      return a8cart_read(addr);
    default:
      return 0xFF;  // $D100 PBI, $D600-$D7FF
  }
}

void __not_in_flash_func(Atari_PutByte)(uint16 addr, uint8 byte) {
  uint8_t *page = writeMap[addr >> 8];
  if (page != NULL) {
    page[addr & 0xFF] = byte;
    return;
  }
  switch (addr & 0xFF00) {
    case 0xD000:
      GTIA_PutByte(addr, byte);
      break;
    case 0xD200:
      POKEY_PutByte(addr, byte);
      break;
    case 0xD300:
      piaWrite(addr, byte);
      break;
    case 0xD400:
      ANTIC_PutByte(addr, byte);
      break;
    case 0xD500:
      a8cart_write(addr, byte);
      break;
    default:
      break;
  }
}

// ANTIC's reads (antic.c is patched to use this): its own 16 KB at
// $4000-$7FFF where they differ from the CPU's, else the CPU's view.
// ANTIC reads several bytes per line through this: the page map first, the
// chips only for the I/O pages.
uint8 __not_in_flash_func(a8machine_anticGetByte)(uint16 addr) {
  if (ANTIC_xe_ptr != NULL && (addr & 0xC000) == 0x4000) {
    return ANTIC_xe_ptr[addr & 0x3FFF];
  }
  const uint8_t *page = readMap[addr >> 8];
  if (page != NULL) return page[addr & 0xFF];
  return Atari_GetByte(addr);
}

uint8_t a8machine_peek(uint16_t addr) {
  const uint8_t *page = readMap[addr >> 8];
  return page != NULL ? page[addr & 0xFF] : 0xFF;
}

// ---------------------------------------------------------------------------
// Input, once per frame (after MCUME's INPUT_Frame)
// ---------------------------------------------------------------------------

// Called by POKEY on every line; nothing to do (no mice).
void INPUT_Scanline(void) {}

// The RESET key. On the XL it pulls the CPU's reset line: the PIA (and
// with it PORTB's memory control) and ANTIC reset, RAM stays. On the 800
// it only raises ANTIC's RESET NMI. (As Atari800's Atari800_Warmstart.)
static void warmStart(void) {
  if (roms.machine == A8MACHINE_XL) {
    piaReset();
    buildMap();
    ANTIC_Reset();
    CPU_Reset();
  } else {
    ANTIC_NMIST |= 0x20;
    CPU_NMI();
  }
}

// Frames OPTION is held for the user (a8machine_holdOption).
static int optionHoldFrames;

void a8machine_holdOption(int frames) { optionHoldFrames = frames; }

// A cassette boot: START held while the OS starts, then the space bar held
// (the OS beeps and waits for a key) until the first record is read.
static int startHoldFrames;
static bool cassetteKey;

void a8machine_bootCassette(bool on) {
  startHoldFrames = on ? A8MACHINE_START_HOLD_FRAMES : 0;
  cassetteKey = on;
}

void a8machine_cassetteRead(void) {
  startHoldFrames = 0;
  cassetteKey = false;
}

static void inputFrame(void) {
  static int lastKey = AKEY_NONE;
  static bool lastBreak = false;
  static uint8_t lastReset = A8MACHINE_RESET_NONE;

  // A reset request acts once per press (the ST holds the key down).
  uint8_t reset = a8machine_input.reset;
  if (reset != lastReset) {
    lastReset = reset;
    if (reset == A8MACHINE_RESET_WARM) {
      warmStart();
    } else if (reset == A8MACHINE_RESET_COLD) {
      a8machine_coldStart();
    }
  }

  for (int j = 0; j < 2; j++) {
    GTIA_TRIG[j] = a8machine_input.trig[j] ? 0 : 1;
  }
  uint8_t consol = a8machine_input.consol;
  if (optionHoldFrames > 0) {
    optionHoldFrames--;
    consol |= 0x04;
  }
  if (startHoldFrames > 0) {
    startHoldFrames--;
    consol |= 0x01;
  }
  INPUT_key_consol = (UBYTE)(~consol & 0x07);

  bool breakKey = a8machine_input.breakKey;
  if (breakKey && !lastBreak && (POKEY_IRQEN & 0x80)) {
    POKEY_IRQST &= (UBYTE)~0x80;
    CPU_GenerateIRQ();
  }
  lastBreak = breakKey;

  POKEY_SKSTAT |= 0x0C;
  if (a8machine_input.shift) POKEY_SKSTAT &= (UBYTE)~0x08;

  int key = a8machine_input.key;
  if (key < 0 && cassetteKey && startHoldFrames == 0) key = AKEY_SPACE;
  if (key < 0) {
    lastKey = AKEY_NONE;
    return;
  }
  POKEY_SKSTAT &= (UBYTE)~0x04;
  // Only SHIFT or CTRL changed: no new key.
  if (((key ^ lastKey) & ~AKEY_SHFTCTRL) == 0) return;
  lastKey = key;
  POKEY_KBCODE = (UBYTE)key;
  if (POKEY_IRQEN & 0x40) {
    if (POKEY_IRQST & 0x40) {
      POKEY_IRQST &= (UBYTE)~0x40;
      CPU_GenerateIRQ();
    } else {
      POKEY_SKSTAT &= (UBYTE)~0x40;  // keyboard overrun
    }
  }
}

// ---------------------------------------------------------------------------
// Saved states (a8state): the core's CPU_StateSave and CPU_StateRead call
// these for the memory: the RAM, the PIA, the cartridge's banks.
// ---------------------------------------------------------------------------

void MEMORY_StateSave(UBYTE SaveVerbose) {
  (void)SaveVerbose;
  StateSav_SaveUBYTE(a8machine_ram, (int)sizeof(a8machine_ram));
  UBYTE pia[6] = {pactl, pbctl, ddra, ora, ddrb, orb};
  StateSav_SaveUBYTE(pia, (int)sizeof(pia));
  int banks[2];
  UBYTE sic;
  a8cart_getBanks(&banks[0], &banks[1], &sic);
  StateSav_SaveINT(banks, 2);
  StateSav_SaveUBYTE(&sic, 1);
}

void MEMORY_StateRead(UBYTE SaveVerbose, UBYTE StateVersion) {
  (void)SaveVerbose;
  (void)StateVersion;
  StateSav_ReadUBYTE(a8machine_ram, (int)sizeof(a8machine_ram));
  UBYTE pia[6];
  StateSav_ReadUBYTE(pia, (int)sizeof(pia));
  pactl = pia[0];
  pbctl = pia[1];
  ddra = pia[2];
  ora = pia[3];
  ddrb = pia[4];
  orb = pia[5];
  int banks[2];
  UBYTE sic;
  StateSav_ReadINT(banks, 2);
  StateSav_ReadUBYTE(&sic, 1);
  optionHoldFrames = 0;
  buildMap();
  a8cart_setBanks(banks[0], banks[1], sic);  // maps the cartridge area
}

// ---------------------------------------------------------------------------
// Machine
// ---------------------------------------------------------------------------

void a8machine_coldStart(void) {
  // Power-on RAM: zero. (Real RAM holds a pattern; the OS clears it.)
  memset(a8machine_ram, 0, sizeof(a8machine_ram));
  memset(a8machine_xeRam, 0, sizeof(a8machine_xeRam));
  piaReset();
  a8cart_reset();
  buildMap();
  ANTIC_Reset();
  POKEY_Initialise();
  ANTIC_NMIEN = 0x00;
  ANTIC_NMIST = 0x00;
  for (int i = 0; i < 4; i++) GTIA_TRIG[i] = 1;
  mapCartArea();  // the XL's TRIG3
  // a8machine_input stays: a key held through the reset counts (OPTION
  // disables BASIC on the XL).
  INPUT_key_consol = (UBYTE)(~a8machine_input.consol & 0x07);
  CPU_Reset();
}

void a8machine_setXe(bool on) { xe = on; }

bool a8machine_isXe(void) { return xe && roms.machine == A8MACHINE_XL; }

bool a8machine_isXl(void) { return roms.machine == A8MACHINE_XL; }

void a8machine_init(const A8MachineRoms *romsIn) {
  roms = *romsIn;
  memory = a8machine_ram;
  memset((void *)&a8machine_input, 0, sizeof(a8machine_input));
  a8machine_input.key = AKEY_NONE;
  ANTIC_Initialise();
  GTIA_Initialise();
  POKEY_Initialise();
  a8machine_coldStart();
}

void a8machine_frame(void) {
  inputFrame();
  GTIA_Frame();
  ANTIC_Frame(1);  // ends with emu_DrawVsync
  POKEY_Frame();
}
