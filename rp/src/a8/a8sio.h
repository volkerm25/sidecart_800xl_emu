/**
 * File: a8sio.h
 * Description: The emulator's traps (ESC opcodes) on core 1: the OS's SIO
 * calls, answered for drive 1 from the medium in a8media, and the XEX
 * loader.
 * License: GPL v3
 *
 * SIO: the OS's SIOV ($E459) is a JMP to its SIO routine; a8sio_patchOs
 * puts ESCRTS $00 (ESC, then RTS) over the start of that routine, so every
 * SIO call lands here. The JMP stays: programs that copy the OS to RAM and
 * point it at a SIO of their own (cartridges that load from their banks)
 * keep working. Drive 1 answers status and sector reads from
 * an ATR image; writes fail as on a write-protected disk; other devices
 * time out, as when nothing is connected.
 *
 * XEX: a XEX file in the drive appears as a disk whose only sector is a
 * boot sector (loaded at $0100). Its boot code points DOSVEC at a loader in
 * the same sector, so the OS, once initialised, runs the loader instead of
 * DOS (the machine starts without BASIC, which would otherwise be run).
 * The loader calls ESC $40 in a loop: each call loads the next segment
 * into memory and says whether to call INITAD, to go on, or to run the
 * program through RUNAD (the first segment's address if the file sets
 * none).
 */

#ifndef A8SIO_H
#define A8SIO_H

#include <stdbool.h>
#include <stdint.h>

#define A8SIO_ESC_SIOV 0x00
#define A8SIO_ESC_XEX 0x40

#define A8SIO_SIOV 0xE459  // the OS's SIO entry point, a JMP

#ifdef __cplusplus
extern "C" {
#endif

// Put the SIO trap into an OS image of 16 KB for $C000-$FFFF (an OS-B one
// from $D800), and keep the XL OS's checksums right where they were right
// before: it checks them at power-on and runs the self-test on a mismatch.
// False if SIOV holds no JMP into the ROM.
bool a8sio_patchOs(uint8_t *os16k);

// Core 1: forget where a XEX load was (cold start, other medium).
void a8sio_reset(void);

// What the traps have done, for the status screen: SIO calls served for
// drive 1, and XEX segments loaded.
uint32_t a8sio_sectorReads(void);
uint32_t a8sio_xexSegments(void);

#ifdef __cplusplus
}
#endif

#endif  // A8SIO_H
