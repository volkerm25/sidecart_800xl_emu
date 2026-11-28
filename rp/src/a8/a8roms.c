/**
 * File: a8roms.c
 * Description: The Atari's ROMs from the SD card, kept in flash (see
 * a8roms.h).
 * License: GPL v3
 *
 * Flash layout (A8ROMS_FLASH, 28 KB): the OS as the 16 KB from $C000 to
 * $FFFF at 0 (OS-B's 10 KB at its end, $FF before), BASIC at 16 KB, then a
 * descriptor sector. The descriptor is written last, so ROMs whose write
 * did not finish are never used.
 *
 * The OS gets the SIO trap (a8sio_patchOs): the start of the SIO routine
 * SIOV jumps to becomes ESCRTS $00, with the XL OS's checksums corrected.
 */

#include "a8roms.h"

#include <stdio.h>
#include <string.h>

#include "a8sio.h"
#include "ff.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

extern uint8_t __a8roms_flash_start[];

#define OS_SIZE 0x4000u
#define BASIC_OFFSET 0x4000u
#define BASIC_SIZE 0x2000u
#define ROMS_SIZE (OS_SIZE + BASIC_SIZE)
#define AREA_SIZE (ROMS_SIZE + FLASH_SECTOR_SIZE)
#define DESCRIPTOR_MAGIC 0x32523841u  // "A8R2": SIO trap at SIOV's target

typedef struct {
  uint32_t magic;
  uint32_t machine;   // A8MACHINE_*
  uint32_t hasBasic;  // 1 if BASIC is at BASIC_OFFSET
} Descriptor;

#define DESCRIPTOR ((const Descriptor *)(__a8roms_flash_start + ROMS_SIZE))

static const char *const xlNames[] = {"atarixl.rom", "xlos.rom",
                                      "altirraos-xl.rom", "os-xl.rom"};
static const char *const osbNames[] = {"atariosb.rom", "osb.rom",
                                       "altirraos-800.rom", "os-b.rom"};
static const char *const basicNames[] = {"ataribas.rom", "basic.rom",
                                         "altirra-basic.rom", "basicc.rom"};
#define NAMES(list) (sizeof(list) / sizeof(list[0]))

// Not initialised, to keep it out of .data; a8roms_load sets it.
static char statusText[29];

#if defined(A8_ROMS_IN_RAM) && (A8_ROMS_IN_RAM != 0)
static uint8_t romsInRam[ROMS_SIZE];
#endif

static bool descriptorValid(void) {
  return DESCRIPTOR->magic == DESCRIPTOR_MAGIC;
}

// Open the first of names that exists in A8ROMS_FOLDER. Its size in *size.
static bool openFirst(const char *const *names, size_t count, FIL *file,
                      const char **found, uint32_t *size) {
  for (size_t i = 0; i < count; i++) {
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", A8ROMS_FOLDER, names[i]);
    if (f_open(file, path, FA_READ) == FR_OK) {
      *found = names[i];
      *size = (uint32_t)f_size(file);
      return true;
    }
  }
  return false;
}

// Read size bytes from the file's offset skip into dest.
static bool readPart(FIL *file, uint32_t skip, uint8_t *dest, uint32_t size) {
  UINT got = 0;
  return f_lseek(file, skip) == FR_OK &&
         f_read(file, dest, size, &got) == FR_OK && got == size;
}

static void setStatus(int machine, bool basic) {
  snprintf(statusText, sizeof(statusText), "%s%s",
           machine == A8MACHINE_XL ? "800XL" : "800 (OS-B)",
           basic ? ", BASIC" : "");
}

static void writeFlash(const uint8_t *roms, const Descriptor *descriptor) {
  uint32_t offset = (uint32_t)(uintptr_t)__a8roms_flash_start - XIP_BASE;
  uint8_t page[FLASH_PAGE_SIZE];
  memset(page, 0xFF, sizeof(page));
  memcpy(page, descriptor, sizeof(*descriptor));
  uint32_t irq = save_and_disable_interrupts();
  flash_range_erase(offset, AREA_SIZE);
  flash_range_program(offset, roms, ROMS_SIZE);
  flash_range_program(offset + ROMS_SIZE, page, sizeof(page));
  restore_interrupts(irq);
}

static void provide(A8MachineRoms *roms, const Descriptor *descriptor) {
  const uint8_t *base = __a8roms_flash_start;
#if defined(A8_ROMS_IN_RAM) && (A8_ROMS_IN_RAM != 0)
  memcpy(romsInRam, __a8roms_flash_start, ROMS_SIZE);
  base = romsInRam;
#endif
  roms->machine = (int)descriptor->machine;
  roms->os16k = base;
  roms->basic = descriptor->hasBasic ? base + BASIC_OFFSET : NULL;
  setStatus(roms->machine, roms->basic != NULL);
}

bool a8roms_load(uint8_t *scratch, size_t scratchSize, A8MachineRoms *roms) {
  if (scratchSize < ROMS_SIZE) {
    snprintf(statusText, sizeof(statusText), "no buffer");
    return false;
  }
  memset(scratch, 0xFF, ROMS_SIZE);
  Descriptor descriptor = {DESCRIPTOR_MAGIC, A8MACHINE_XL, 0};
  FIL file;
  const char *name = NULL;
  uint32_t size = 0;
  bool ok;
  if (openFirst(xlNames, NAMES(xlNames), &file, &name, &size)) {
    ok = size == OS_SIZE && readPart(&file, 0, scratch, OS_SIZE);
    descriptor.machine = A8MACHINE_XL;
  } else if (openFirst(osbNames, NAMES(osbNames), &file, &name, &size)) {
    // 10 KB for $D800-$FFFF, or 12 KB from $D000 with 2 KB unused.
    ok = (size == 0x2800u || size == 0x3000u) &&
         readPart(&file, size - 0x2800u, scratch + 0x1800, 0x2800u);
    descriptor.machine = A8MACHINE_800;
  } else {
    // None on the card: the copy in flash, if there is one.
    if (!descriptorValid()) {
      snprintf(statusText, sizeof(statusText), "no OS in " A8ROMS_FOLDER);
      return false;
    }
    provide(roms, DESCRIPTOR);
    return true;
  }
  f_close(&file);
  if (!ok) {
    snprintf(statusText, sizeof(statusText), "bad %.24s", name);
    return false;
  }
  if (!a8sio_patchOs(scratch)) {
    snprintf(statusText, sizeof(statusText), "OS not supported (SIOV)");
    return false;
  }
  if (openFirst(basicNames, NAMES(basicNames), &file, &name, &size)) {
    ok = size == BASIC_SIZE &&
         readPart(&file, 0, scratch + BASIC_OFFSET, BASIC_SIZE);
    f_close(&file);
    if (!ok) {
      snprintf(statusText, sizeof(statusText), "bad %.24s", name);
      return false;
    }
    descriptor.hasBasic = 1;
  }
  if (!descriptorValid() ||
      memcmp(DESCRIPTOR, &descriptor, sizeof(descriptor)) != 0 ||
      memcmp(__a8roms_flash_start, scratch, ROMS_SIZE) != 0) {
    writeFlash(scratch, &descriptor);
    if (!descriptorValid() ||
        memcmp(__a8roms_flash_start, scratch, ROMS_SIZE) != 0) {
      snprintf(statusText, sizeof(statusText), "flash write failed");
      return false;
    }
  }
  provide(roms, DESCRIPTOR);
  return true;
}

const char *a8roms_status(void) { return statusText; }
