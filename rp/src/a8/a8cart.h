/**
 * File: a8cart.h
 * Description: The cartridge slot: a cartridge's banking, as in Atari800,
 * over 8 KB banks the caller keeps (a8cartstore.c keeps them in flash).
 * License: GPL v3
 *
 * Types (the CAR header's numbers, as Atari800 counts them):
 *   1 standard 8 KB, 2 standard 16 KB,
 *   8/22 Williams 64/32 KB, 9 Express 64 KB, 10 Diamond 64 KB, 11 SpartaDOS
 *   X 64 KB, 12/13/14/23/24/25 XEGS 32 KB-1 MB, 26-32 MegaCart 16 KB-1 MB,
 *   33-38 switchable XEGS 32 KB-1 MB, 39 Phoenix 8 KB, 40 Blizzard 16 KB,
 *   41 AtariMax 128 KB, 42 AtariMax 1 MB (old), 50/51 Turbosoft 64/128 KB,
 *   54/55/56 SIC! 128-512 KB.
 * A ROM file without a header (.rom) is standard 8 or 16 KB by its size.
 *
 * The cartridge shows in $8000-$9FFF and $A000-$BFFF where its pointers are
 * not NULL, over RAM and over the XL's BASIC; its bank registers are in
 * $D500-$D5FF (a8machine routes them here). On the XL, TRIG3 reads 1 while
 * $A000-$BFFF shows the cartridge, as the OS expects.
 */

#ifndef A8CART_H
#define A8CART_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define A8CART_HEADER_SIZE 16
#define A8CART_BANK_SIZE 0x2000u
#define A8CART_MAX_BANKS 128  // 1 MB

// What the cartridge shows at $8000 and $A000 (8 KB each), or NULL.
extern const uint8_t *a8cart_8000;
extern const uint8_t *a8cart_a000;

// The type of a cartridge file: header (A8CART_HEADER_SIZE bytes) is the
// CAR header, or NULL for a ROM without one; romSize the bytes after it.
// Returns NULL and sets *type, or says why it is not supported.
const char *a8cart_check(const uint8_t *header, uint32_t romSize, int *type);

// Core 1 stopped (or the cold start's core): plug in a cartridge of a type
// a8cart_check accepted, of romSize bytes. Bank n (8 KB) is at base +
// slotOf[n] * A8CART_BANK_SIZE, or with slotOf NULL at base + n *
// A8CART_BANK_SIZE; both must stay readable. Type 0 removes it. Takes effect
// at the next cold start (a8cart_reset).
void a8cart_set(int type, const uint8_t *base, const uint16_t *slotOf,
                uint32_t romSize);

// The type plugged in, 0 for none.
int a8cart_type(void);

// Core 1, at the cold start: banks as at power-on.
void a8cart_reset(void);

// Core 1 stopped, for a saved state: the banks that show at $8000 and $A000
// (-1 for none) and the SIC! register; and putting them back.
void a8cart_getBanks(int *at8000, int *atA000, uint8_t *sic);
void a8cart_setBanks(int at8000, int atA000, uint8_t sic);

// Core 1: a read or write in $D500-$D5FF. Reads return what the cartridge
// answers ($FF when nothing does).
uint8_t a8cart_read(uint16_t addr);
void a8cart_write(uint16_t addr, uint8_t value);

#ifdef __cplusplus
}
#endif

#endif  // A8CART_H
