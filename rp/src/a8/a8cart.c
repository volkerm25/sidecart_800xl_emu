/**
 * File: a8cart.c
 * Description: The cartridge slot's banking (see a8cart.h), after Atari800's
 * cartridge.c.
 * License: GPL v3
 *
 * The ROM is a row of 8 KB banks, each wherever the slot table puts it. A
 * bank register change sets a8cart_8000 and a8cart_a000 and has a8machine
 * map them (a8machine_cartChanged).
 */

#include "a8cart.h"

#include <stddef.h>
#include <string.h>

#include "a8machine.h"

#define KB 1024u
#define BANK A8CART_BANK_SIZE

typedef enum {
  KIND_NONE,
  KIND_STD8,       // 8 KB at $A000
  KIND_STD16,      // 16 KB at $8000
  KIND_XEGS,       // write: 8 KB bank at $8000, last bank at $A000
  KIND_SWXEGS,     // the same, bit 7 switches the cartridge off
  KIND_MEGA,       // write: 16 KB bank at $8000, bit 7 off
  KIND_ATMAX128,   // access $D500-$D50F: bank at $A000, $D510-$D51F off
  KIND_ATMAX1M,    // access $D500-$D57F: bank, $D580-$D5FF off
  KIND_WILLIAMS,   // access $D500-$D507: bank, $D508-$D50F off
  KIND_EXPRESS,    // access $D5x0-$D5x7 (x per type): bank 7-n, x8-xF off
  KIND_PHOENIX,    // 8 KB at $A000, any access switches it off
  KIND_BLIZZARD,   // 16 KB at $8000, any access switches it off
  KIND_TURBOSOFT,  // access $D500-$D50F: bank, $D510-$D51F off
  KIND_SIC,        // write $D500-$D51F: 16 KB bank, $8000 on, $A000 off
} Kind;

typedef struct {
  uint8_t type;
  uint8_t kind;
  uint16_t sizeKb;
  uint8_t page;  // KIND_EXPRESS: the bank register's $D5x0
} TypeInfo;

static const TypeInfo types[] = {
    {1, KIND_STD8, 8, 0},          {2, KIND_STD16, 16, 0},
    {8, KIND_WILLIAMS, 64, 0},     {9, KIND_EXPRESS, 64, 0x70},
    {10, KIND_EXPRESS, 64, 0xD0},  {11, KIND_EXPRESS, 64, 0xE0},
    {12, KIND_XEGS, 32, 0},        {13, KIND_XEGS, 64, 0},
    {14, KIND_XEGS, 128, 0},       {22, KIND_WILLIAMS, 32, 0},
    {23, KIND_XEGS, 256, 0},       {24, KIND_XEGS, 512, 0},
    {25, KIND_XEGS, 1024, 0},      {26, KIND_MEGA, 16, 0},
    {27, KIND_MEGA, 32, 0},        {28, KIND_MEGA, 64, 0},
    {29, KIND_MEGA, 128, 0},       {30, KIND_MEGA, 256, 0},
    {31, KIND_MEGA, 512, 0},       {32, KIND_MEGA, 1024, 0},
    {33, KIND_SWXEGS, 32, 0},      {34, KIND_SWXEGS, 64, 0},
    {35, KIND_SWXEGS, 128, 0},     {36, KIND_SWXEGS, 256, 0},
    {37, KIND_SWXEGS, 512, 0},     {38, KIND_SWXEGS, 1024, 0},
    {39, KIND_PHOENIX, 8, 0},      {40, KIND_BLIZZARD, 16, 0},
    {41, KIND_ATMAX128, 128, 0},   {42, KIND_ATMAX1M, 1024, 0},
    {50, KIND_TURBOSOFT, 64, 0},   {51, KIND_TURBOSOFT, 128, 0},
    {54, KIND_SIC, 128, 0},        {55, KIND_SIC, 256, 0},
    {56, KIND_SIC, 512, 0},
};

const uint8_t *a8cart_8000;
const uint8_t *a8cart_a000;

static const TypeInfo *info;  // NULL: no cartridge
static const uint8_t *base;
static const uint16_t *slotOf;  // NULL: banks in a row
static uint32_t bankMask;       // 8 KB banks - 1
static uint8_t sicRegister;

static const TypeInfo *findType(int type) {
  for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
    if (types[i].type == type) return &types[i];
  }
  return NULL;
}

const char *a8cart_check(const uint8_t *header, uint32_t romSize, int *type) {
  if (header == NULL) {
    if (romSize == 8 * KB) {
      *type = 1;
    } else if (romSize == 16 * KB) {
      *type = 2;
    } else {
      return "ROM file not 8 or 16 KB";
    }
    return NULL;
  }
  if (memcmp(header, "CART", 4) != 0) return "Not a CAR file";
  uint32_t t = ((uint32_t)header[4] << 24) | ((uint32_t)header[5] << 16) |
               ((uint32_t)header[6] << 8) | header[7];
  const TypeInfo *found = (t < 256) ? findType((int)t) : NULL;
  if (found == NULL) return "Cartridge type not supported";
  if (romSize != found->sizeKb * KB) return "CAR file has the wrong size";
  *type = (int)t;
  return NULL;
}

void a8cart_set(int type, const uint8_t *baseIn, const uint16_t *slotOfIn,
                uint32_t romSize) {
  info = (type != 0) ? findType(type) : NULL;
  base = baseIn;
  slotOf = slotOfIn;
  bankMask = (romSize / BANK) - 1u;
  a8cart_8000 = NULL;
  a8cart_a000 = NULL;
}

int a8cart_type(void) { return info ? info->type : 0; }

static const uint8_t *bank8k(uint32_t bank) {
  bank &= bankMask;
  return base + (slotOf ? slotOf[bank] : bank) * BANK;
}

static void show(const uint8_t *at8000, const uint8_t *atA000) {
  a8cart_8000 = at8000;
  a8cart_a000 = atA000;
  a8machine_cartChanged();
}

static void setSic(uint8_t value) {
  sicRegister = value;
  uint32_t first = (uint32_t)(value & 0x1F) * 2u;  // of the 16 KB bank
  show((value & 0x20) ? bank8k(first) : NULL,
       (value & 0x40) ? NULL : bank8k(first + 1u));
}

void a8cart_reset(void) {
  sicRegister = 0;
  a8cart_8000 = NULL;
  a8cart_a000 = NULL;
  if (info == NULL) return;
  switch (info->kind) {
    case KIND_STD8:
    case KIND_PHOENIX:
    case KIND_ATMAX128:
    case KIND_ATMAX1M:
    case KIND_WILLIAMS:
    case KIND_EXPRESS:
    case KIND_TURBOSOFT:
      a8cart_a000 = bank8k(0);
      break;
    case KIND_STD16:
    case KIND_MEGA:
    case KIND_BLIZZARD:
      a8cart_8000 = bank8k(0);
      a8cart_a000 = bank8k(1);
      break;
    case KIND_XEGS:
    case KIND_SWXEGS:
      a8cart_8000 = bank8k(0);
      a8cart_a000 = bank8k(bankMask);
      break;
    case KIND_SIC:
      a8cart_a000 = bank8k(1);
      break;
    default:
      break;
  }
}

// The bank that shows as p, or -1. Banks that share a slot (repeated
// banks) show the same bytes, so the first of them will do.
static int bankOf(const uint8_t *p) {
  if (info == NULL || p == NULL) return -1;
  for (uint32_t b = 0; b <= bankMask; b++) {
    if (bank8k(b) == p) return (int)b;
  }
  return -1;
}

void a8cart_getBanks(int *at8000, int *atA000, uint8_t *sic) {
  *at8000 = bankOf(a8cart_8000);
  *atA000 = bankOf(a8cart_a000);
  *sic = sicRegister;
}

void a8cart_setBanks(int at8000, int atA000, uint8_t sic) {
  sicRegister = sic;
  if (info == NULL) {
    show(NULL, NULL);
    return;
  }
  show((at8000 >= 0) ? bank8k((uint32_t)at8000) : NULL,
       (atA000 >= 0) ? bank8k((uint32_t)atA000) : NULL);
}

// What an access (read or write) to $D5xx switches.
static void access(uint8_t low) {
  switch (info->kind) {
    case KIND_ATMAX128:
      if (low < 0x10) {
        show(NULL, bank8k(low));
      } else if (low < 0x20) {
        show(NULL, NULL);
      }
      break;
    case KIND_ATMAX1M:
      show(NULL, (low < 0x80) ? bank8k(low) : NULL);
      break;
    case KIND_WILLIAMS:
      if (low < 0x10) show(NULL, (low & 0x08) ? NULL : bank8k(low & 0x07));
      break;
    case KIND_EXPRESS:
      if ((low & 0xF0) == info->page) {
        show(NULL, (low & 0x08) ? NULL : bank8k(~low & 0x07));
      }
      break;
    case KIND_PHOENIX:
    case KIND_BLIZZARD:
      show(NULL, NULL);
      break;
    case KIND_TURBOSOFT:
      show(NULL, (low & 0x10) ? NULL : bank8k(low & 0x0F));
      break;
    default:
      break;
  }
}

uint8_t a8cart_read(uint16_t addr) {
  if (info == NULL) return 0xFF;
  uint8_t low = (uint8_t)addr;
  if (info->kind == KIND_SIC) return (low < 0x20) ? sicRegister : 0xFF;
  access(low);
  return 0xFF;
}

void a8cart_write(uint16_t addr, uint8_t value) {
  if (info == NULL) return;
  uint8_t low = (uint8_t)addr;
  switch (info->kind) {
    case KIND_XEGS:
      show(bank8k(value), a8cart_a000);
      break;
    case KIND_SWXEGS:
      if (value & 0x80) {
        show(NULL, NULL);
      } else {
        show(bank8k(value), bank8k(bankMask));
      }
      break;
    case KIND_MEGA:
      if (value & 0x80) {
        show(NULL, NULL);
      } else {
        uint32_t first = (uint32_t)value * 2u;
        show(bank8k(first), bank8k(first + 1u));
      }
      break;
    case KIND_SIC:
      if (low < 0x20) setSic(value);
      break;
    default:
      access(low);
      break;
  }
}
