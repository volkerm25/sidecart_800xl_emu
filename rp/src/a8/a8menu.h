/**
 * File: a8menu.h
 * Description: The file menu over the Atari picture on the ST: F10 opens
 * it, the Atari pauses, and an ATR disk image or XEX program from the SD
 * card folder A8_FOLDER goes into drive 1 and boots, or a CAR or ROM
 * cartridge into the slot.
 * License: GPL v3
 *
 * Keys: cursor up/down choose, left/right turn pages, RETURN boots the
 * file without BASIC (what games and XEX files need), SPACE boots it with
 * BASIC. Booting a disk or XEX takes the cartridge out; a cartridge boots
 * the same with either key, and drive 1 keeps its disk. D puts an ATR disk
 * into drive 1 without a restart (the next disk of a game), E empties the
 * drive and takes the cartridge out at the next restart, R restarts the
 * Atari (with BASIC), Q returns the ST to the desktop, F10 or Esc closes
 * the menu.
 *
 * Outside the menu, for diagnosis: keypad ( shows or hides a few lines of
 * the Atari's state over the picture (CPU, ANTIC, POKEY, drive), keypad )
 * writes the state and the RAM to A8_FOLDER/a8dump.bin (a8host_writeDump).
 */

#ifndef A8MENU_H
#define A8MENU_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Core 0: handle the queued key presses (F10 opens the menu) and redraw
// the diagnostic overlay. Call from the main loop.
void a8menu_poll(void);

// Whether the menu is open.
bool a8menu_isOpen(void);

#ifdef __cplusplus
}
#endif

#endif  // A8MENU_H
