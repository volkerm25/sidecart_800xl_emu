/**
 * File: a8input.h
 * Description: The ST's key and joystick state, sent through the command
 * channel by the viewer (userfw.s), mapped onto the Atari.
 * License: GPL v3
 *
 * The ST sends A8INPUT_CMD whenever its state changes, with 16 bytes of
 * payload (d3..d6): one bit per ST scancode, scancode s in byte s / 8, bit
 * s % 8 (byte 0 is the most significant byte of d3). Scancodes $73-$7F do
 * not exist on the ST keyboard; the joysticks use them:
 *
 *   byte 15  joystick 1 (the joystick port) as the IKBD reports it:
 *            bit 0 up, 1 down, 2 left, 3 right, 7 fire
 *   byte 0   bit 0 (scancode 0, no key): a mouse button is down. In TOS's
 *            mouse mode, which the ST keeps, the joystick port's fire
 *            button arrives as a mouse button, so this is fire too.
 *   byte 14  bits 3-6 joystick 0 (the mouse port), bit 7 its fire button
 *            (bits 0-2 are the keypad's 0 . Enter); not used
 *
 * Keys (German ST keyboard; see a8input.c for how they map):
 *   letters, digits, symbols   as printed on the key; CTRL as on the Atari
 *   U/O/A umlaut               @ (SHIFT: \), [, ]
 *   Esc, Tab, Backspace, Return, Help, CapsLock   the Atari's keys
 *   cursor keys                cursor (CTRL + - = + *)
 *   Insert, Delete, Clr/Home   insert, delete, clear (SHIFT: line)
 *   Undo                       BREAK
 *   F1, F2, F3                 START, SELECT, OPTION
 *   F4                         the Atari (inverse video) key
 *   F5                         RESET (warm start)
 *   F6                         power off and on (cold start); with F3 held
 *                              the XL starts without BASIC
 *   F10                        the file menu (a8menu.h)
 *   joystick                   Atari joystick 1
 */

#ifndef A8INPUT_H
#define A8INPUT_H

// ST -> RP: key and joystick state, 16 bytes. Mirrored in userfw.s.
#define A8INPUT_CMD 0x6401

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A key press for the menu: the ST scancode, and whether SHIFT was down.
typedef struct {
  uint8_t scancode;
  bool shift;
} A8InputKey;

// Core 0: the next queued key press. False when there is none.
bool a8input_nextKey(A8InputKey *key);

// Core 0: while on, the Atari sees no keys and no joystick.
void a8input_setMenuMode(bool on);

// Core 0: make the viewer on the ST return to the desktop (it watches the
// quit counter in the window).
void a8input_requestQuit(void);

// Core 0: register the command handler and publish the quit counter. Call
// after chandler_init().
void a8input_init(void);

// Core 0, at boot, once the cartridge image is in the window: put a new
// boot number into the window (A8WINDOW_BOOT_ID_OFFSET).
void a8input_publishBootId(void);

#ifdef __cplusplus
}
#endif

#endif  // A8INPUT_H
