/**
 * File: a8cartstore.c
 * Description: A cartridge from the SD card into flash (see a8cartstore.h).
 * License: GPL v3
 *
 * Flash layout: 8 KB slots from the first flash sector after the code
 * (__a8cart_data_start, so the room depends on the size of the build) up
 * to the descriptor sector (memmap_rp.ld). Slot 0 stays erased ($FF); every
 * blank bank points there, and a bank equal to one already written points
 * to that one's slot, so a 1 MB cartridge that is mostly empty fits. The
 * descriptor, with each bank's slot, is written last, after the banks have
 * been written and compared, so a write that did not finish is never
 * mistaken for a cartridge; it records where the slots start, so a build of
 * another size writes the cartridge again.
 */

#include "a8cartstore.h"

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "a8cart.h"
#include "a8roms.h"
#include "ff.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

extern uint8_t __a8cart_data_start[];
extern uint8_t __a8cart_data_end[];
extern uint8_t __a8cart_descriptor[];

#define DATA_START __a8cart_data_start
#define DATA_SIZE ((uint32_t)(__a8cart_data_end - __a8cart_data_start))
#define SLOT_SIZE A8CART_BANK_SIZE
#define BLANK_SLOT 0
#define DESCRIPTOR_SIZE FLASH_SECTOR_SIZE
#define DESCRIPTOR_WRITE_SIZE (2u * FLASH_PAGE_SIZE)
#define DESCRIPTOR_MAGIC 0x32433841u  // "A8C2"
#define NAME_SIZE 64

// As stored in the descriptor sector. Zeroed before it is filled, so it
// compares with memcmp.
typedef struct {
  uint32_t magic;
  uint32_t fileSize;  // the file's size and date: unchanged file, same ROM
  uint16_t fileDate;
  uint16_t fileTime;
  uint32_t type;
  uint32_t romSize;
  uint32_t dataStart;  // where the slots began when the ROM was written
  char name[NAME_SIZE];
  uint16_t slotOf[A8CART_MAX_BANKS];  // each bank's slot; not compared
} Descriptor;

static_assert(sizeof(Descriptor) <= DESCRIPTOR_WRITE_SIZE,
              "descriptor too large");

#define DESCRIPTOR ((const Descriptor *)__a8cart_descriptor)

static char insertedName[NAME_SIZE];
static char errorText[41];

static uint32_t flashOffset(const uint8_t *address) {
  return (uint32_t)(uintptr_t)address - XIP_BASE;
}

// Core 1 is stopped; nothing on core 0 may run from flash meanwhile.
static void flashErase(const uint8_t *address, uint32_t size) {
  uint32_t irq = save_and_disable_interrupts();
  flash_range_erase(flashOffset(address), size);
  restore_interrupts(irq);
}

static void flashProgram(const uint8_t *address, const uint8_t *data,
                         uint32_t size) {
  uint32_t irq = save_and_disable_interrupts();
  flash_range_program(flashOffset(address), data, size);
  restore_interrupts(irq);
}

static const uint8_t *slotData(unsigned slot) {
  return DATA_START + slot * SLOT_SIZE;
}

static bool isBlank(const uint8_t *data) {
  for (unsigned i = 0; i < SLOT_SIZE; i++) {
    if (data[i] != 0xFF) return false;
  }
  return true;
}

static uint32_t checksum(const uint8_t *data) {
  uint32_t sum = 0;
  for (unsigned i = 0; i < SLOT_SIZE; i++) sum = sum * 31u + data[i];
  return sum;
}

// Write the banks (from the file's current position) to their slots, each
// read into bank, filling slotOf; sums holds a checksum of each slot.
static const char *writeBanks(FIL *file, unsigned banks, uint8_t *bank,
                              uint32_t *sums, uint16_t *slotOf) {
  unsigned slotCount = DATA_SIZE / SLOT_SIZE;
  unsigned slots = BLANK_SLOT + 1;
  flashErase(slotData(BLANK_SLOT), SLOT_SIZE);
  for (unsigned b = 0; b < banks; b++) {
    UINT got = 0;
    if (f_read(file, bank, SLOT_SIZE, &got) != FR_OK || got != SLOT_SIZE) {
      return "Cannot read the cartridge file";
    }
    if (isBlank(bank)) {
      slotOf[b] = BLANK_SLOT;
      continue;
    }
    uint32_t sum = checksum(bank);
    unsigned same = 0;
    for (unsigned s = BLANK_SLOT + 1; s < slots && same == 0; s++) {
      if (sums[s] == sum && memcmp(slotData(s), bank, SLOT_SIZE) == 0) {
        same = s;
      }
    }
    if (same != 0) {
      slotOf[b] = (uint16_t)same;
      continue;
    }
    if (slots >= slotCount) {
      snprintf(errorText, sizeof(errorText),
               "Cartridge too large (%u KB free)",
               (unsigned)((slotCount - 1u) * SLOT_SIZE / 1024u));
      return errorText;
    }
    flashErase(slotData(slots), SLOT_SIZE);
    flashProgram(slotData(slots), bank, SLOT_SIZE);
    if (memcmp(slotData(slots), bank, SLOT_SIZE) != 0) {
      return "Flash write failed";
    }
    sums[slots] = sum;
    slotOf[b] = (uint16_t)slots;
    slots++;
  }
  return NULL;
}

// scratch: a bank, the checksums, then the descriptor being built.
#define SCRATCH_SUMS SLOT_SIZE
#define SCRATCH_DESCRIPTOR (SCRATCH_SUMS + A8CART_MAX_BANKS * 4u)
#define SCRATCH_SIZE (SCRATCH_DESCRIPTOR + sizeof(Descriptor))

static const char *load(FIL *file, const FILINFO *info, const char *name,
                        uint8_t *scratch) {
  size_t n = strlen(name);
  bool car = n > 4 && strcasecmp(name + n - 4, ".car") == 0;
  uint32_t skip = car ? A8CART_HEADER_SIZE : 0;
  if (info->fsize < skip) return "Not a CAR file";
  uint32_t romSize = (uint32_t)info->fsize - skip;
  uint8_t header[A8CART_HEADER_SIZE];
  if (car) {
    UINT got = 0;
    if (f_read(file, header, sizeof(header), &got) != FR_OK ||
        got != sizeof(header)) {
      return "Cannot read the cartridge file";
    }
  }
  int type = 0;
  const char *error = a8cart_check(car ? header : NULL, romSize, &type);
  if (error != NULL) return error;
  unsigned banks = romSize / SLOT_SIZE;
  if (banks > A8CART_MAX_BANKS) return "Cartridge larger than 1 MB";

  Descriptor *d = (Descriptor *)(scratch + SCRATCH_DESCRIPTOR);
  memset(d, 0, sizeof(*d));
  d->magic = DESCRIPTOR_MAGIC;
  d->fileSize = (uint32_t)info->fsize;
  d->fileDate = info->fdate;
  d->fileTime = info->ftime;
  d->type = (uint32_t)type;
  d->romSize = romSize;
  d->dataStart = (uint32_t)(uintptr_t)DATA_START;
  snprintf(d->name, sizeof(d->name), "%s", name);
  // Everything before the slot table identifies the cartridge.
  if (memcmp(DESCRIPTOR, d, offsetof(Descriptor, slotOf)) != 0) {
    flashErase(__a8cart_descriptor, DESCRIPTOR_SIZE);
    error = writeBanks(file, banks, scratch,
                       (uint32_t *)(scratch + SCRATCH_SUMS), d->slotOf);
    if (error != NULL) return error;
    // The bank's room is free now: the descriptor's page image goes there.
    memset(scratch, 0xFF, DESCRIPTOR_WRITE_SIZE);
    memcpy(scratch, d, sizeof(*d));
    flashProgram(__a8cart_descriptor, scratch, DESCRIPTOR_WRITE_SIZE);
    if (memcmp(DESCRIPTOR, d, sizeof(*d)) != 0) return "Flash write failed";
  }
  a8cart_set(type, DATA_START, DESCRIPTOR->slotOf, romSize);
  return NULL;
}

const char *a8cartstore_insert(const char *name, uint8_t *scratch,
                               size_t scratchSize) {
  a8cart_set(0, NULL, NULL, 0);
  insertedName[0] = '\0';
  if (scratchSize < SCRATCH_SIZE) return "No buffer for the cartridge";
  char path[NAME_SIZE + 16];
  snprintf(path, sizeof(path), "%s/%s", A8_FOLDER, name);
  FILINFO info;
  FIL file;
  if (f_stat(path, &info) != FR_OK || f_open(&file, path, FA_READ) != FR_OK) {
    return "Cannot open the cartridge file";
  }
  const char *error = load(&file, &info, name, scratch);
  f_close(&file);
  if (error != NULL) {
    a8cart_set(0, NULL, NULL, 0);
    return error;
  }
  snprintf(insertedName, sizeof(insertedName), "%s", name);
  return NULL;
}

const char *a8cartstore_name(void) {
  return insertedName[0] ? insertedName : NULL;
}

void a8cartstore_forget(void) { insertedName[0] = '\0'; }
