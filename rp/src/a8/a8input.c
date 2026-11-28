/**
 * File: a8input.c
 * Description: Maps the ST's key and joystick state onto the Atari (see
 * a8input.h for the command and the key layout).
 * License: GPL v3
 *
 * Keys map by the character printed on a German ST keyboard, not by
 * position: POKEY's key code carries SHIFT and CTRL itself, so an ST
 * SHIFT+7 can type the Atari's '/' (no SHIFT) and SHIFT+8 its '(' (which
 * on the Atari is SHIFT+9). With CTRL held the key's unshifted code is
 * sent with CTRL (and SHIFT if held), as on the Atari: CTRL+letter types
 * graphics characters, CTRL+'-' etc. the cursor movements.
 *
 * The Atari reads one key at a time: the key pressed last counts, until it
 * is released. SKSTAT's SHIFT bit follows the ST's SHIFT keys.
 *
 * Every key press is also queued as an event (a8input_nextKey) for the
 * file menu. While the menu is open (a8input_setMenuMode) the Atari sees no
 * keys and no joystick.
 */

#include "a8input.h"

#include <stdbool.h>
#include <stdint.h>

#include "a8machine.h"
#include "a8window.h"
#include "akey.h"
#include "chandler.h"
#include "pico/rand.h"
#include "tprotocol.h"

#define ST_LSHIFT 0x2A
#define ST_RSHIFT 0x36
#define ST_CTRL 0x1D
#define ST_UNDO 0x61
#define ST_F1 0x3B
#define ST_F2 0x3C
#define ST_F3 0x3D
#define ST_F5 0x3F
#define ST_F6 0x40

// A mapped key: its Atari code without and with SHIFT (AKEY_* values,
// SHIFT and CTRL bits included). MAPPED tells a key from an empty entry,
// since 0 is a real code (L).
#define MAPPED 0x100u
#define KEY(plain, shifted) \
  { (uint16_t)((plain) | MAPPED), (uint16_t)((shifted) | MAPPED) }
// A key whose SHIFT version is the same key with SHIFT.
#define KEYS(plain) KEY(plain, (plain) | AKEY_SHFT)

typedef struct {
  uint16_t plain;
  uint16_t shifted;
} KeyMap;

// ST scancode -> Atari key. German ST keyboard.
static const KeyMap stToAtari[128] = {
    [0x01] = KEYS(AKEY_ESCAPE),                       // Esc
    [0x02] = KEY(AKEY_1, AKEY_EXCLAMATION),
    [0x03] = KEY(AKEY_2, AKEY_DBLQUOTE),
    [0x04] = KEY(AKEY_3, AKEY_HASH),                  // SHIFT: section sign
    [0x05] = KEY(AKEY_4, AKEY_DOLLAR),
    [0x06] = KEY(AKEY_5, AKEY_PERCENT),
    [0x07] = KEY(AKEY_6, AKEY_AMPERSAND),
    [0x08] = KEY(AKEY_7, AKEY_SLASH),
    [0x09] = KEY(AKEY_8, AKEY_PARENLEFT),
    [0x0A] = KEY(AKEY_9, AKEY_PARENRIGHT),
    [0x0B] = KEY(AKEY_0, AKEY_EQUAL),
    [0x0C] = KEY(AKEY_QUESTION, AKEY_QUESTION),       // sharp s, ?
    [0x0D] = KEY(AKEY_QUOTE, AKEY_QUOTE),             // accents
    [0x0E] = KEYS(AKEY_BACKSPACE),                    // SHIFT: delete line
    [0x0F] = KEYS(AKEY_TAB),                          // SHIFT: set tab
    [0x10] = KEYS(AKEY_q), [0x11] = KEYS(AKEY_w), [0x12] = KEYS(AKEY_e),
    [0x13] = KEYS(AKEY_r), [0x14] = KEYS(AKEY_t), [0x15] = KEYS(AKEY_z),
    [0x16] = KEYS(AKEY_u), [0x17] = KEYS(AKEY_i), [0x18] = KEYS(AKEY_o),
    [0x19] = KEYS(AKEY_p),
    [0x1A] = KEY(AKEY_AT, AKEY_BACKSLASH),            // U umlaut
    [0x1B] = KEY(AKEY_PLUS, AKEY_ASTERISK),
    [0x1C] = KEYS(AKEY_RETURN),
    [0x1E] = KEYS(AKEY_a), [0x1F] = KEYS(AKEY_s), [0x20] = KEYS(AKEY_d),
    [0x21] = KEYS(AKEY_f), [0x22] = KEYS(AKEY_g), [0x23] = KEYS(AKEY_h),
    [0x24] = KEYS(AKEY_j), [0x25] = KEYS(AKEY_k), [0x26] = KEYS(AKEY_l),
    [0x27] = KEY(AKEY_BRACKETLEFT, AKEY_BRACKETLEFT),    // O umlaut
    [0x28] = KEY(AKEY_BRACKETRIGHT, AKEY_BRACKETRIGHT),  // A umlaut
    [0x29] = KEY(AKEY_HASH, AKEY_QUOTE),              // # '
    [0x2B] = KEY(AKEY_CIRCUMFLEX, AKEY_BAR),          // ~ |
    [0x2C] = KEYS(AKEY_y), [0x2D] = KEYS(AKEY_x), [0x2E] = KEYS(AKEY_c),
    [0x2F] = KEYS(AKEY_v), [0x30] = KEYS(AKEY_b), [0x31] = KEYS(AKEY_n),
    [0x32] = KEYS(AKEY_m),
    [0x33] = KEY(AKEY_COMMA, AKEY_SEMICOLON),
    [0x34] = KEY(AKEY_FULLSTOP, AKEY_COLON),
    [0x35] = KEY(AKEY_MINUS, AKEY_UNDERSCORE),
    [0x39] = KEYS(AKEY_SPACE),
    [0x3A] = KEY(AKEY_CAPSTOGGLE, AKEY_CAPSLOCK),     // CapsLock
    [0x3E] = KEYS(AKEY_ATARI),                        // F4: inverse video
    [0x47] = KEY(AKEY_CLEAR, AKEY_CLEAR),             // Clr/Home
    [0x48] = KEY(AKEY_UP, AKEY_UP),
    [0x4A] = KEYS(AKEY_MINUS),                        // keypad -
    [0x4B] = KEY(AKEY_LEFT, AKEY_LEFT),
    [0x4D] = KEY(AKEY_RIGHT, AKEY_RIGHT),
    [0x4E] = KEYS(AKEY_PLUS),                         // keypad +
    [0x50] = KEY(AKEY_DOWN, AKEY_DOWN),
    [0x52] = KEY(AKEY_INSERT_CHAR, AKEY_INSERT_LINE),  // Insert
    [0x53] = KEY(AKEY_DELETE_CHAR, AKEY_DELETE_LINE),  // Delete
    [0x60] = KEY(AKEY_LESS, AKEY_GREATER),            // < >
    [0x62] = KEYS(AKEY_HELP),                         // Help
    [0x63] = KEYS(AKEY_PARENLEFT),                    // keypad (
    [0x64] = KEYS(AKEY_PARENRIGHT),                   // keypad )
    [0x65] = KEYS(AKEY_SLASH), [0x66] = KEYS(AKEY_ASTERISK),  // keypad / *
    [0x67] = KEYS(AKEY_7), [0x68] = KEYS(AKEY_8), [0x69] = KEYS(AKEY_9),
    [0x6A] = KEYS(AKEY_4), [0x6B] = KEYS(AKEY_5), [0x6C] = KEYS(AKEY_6),
    [0x6D] = KEYS(AKEY_1), [0x6E] = KEYS(AKEY_2), [0x6F] = KEYS(AKEY_3),
    [0x70] = KEYS(AKEY_0), [0x71] = KEYS(AKEY_FULLSTOP),
    [0x72] = KEYS(AKEY_RETURN),                       // keypad Enter
};

static uint16_t quitCount;
static uint8_t previousKeys[16];
static uint8_t currentKey;  // scancode of the key the Atari sees, 0 none
static bool menuMode;

// Key presses for the menu. Producer (the command callback) and consumer
// (the menu) both run in core 0's main loop.
#define KEY_QUEUE_SIZE 16
static A8InputKey keyQueue[KEY_QUEUE_SIZE];
static unsigned keyQueueHead;
static unsigned keyQueueTail;

static bool keyDown(const uint8_t *keys, unsigned scancode) {
  return (keys[scancode >> 3] & (1u << (scancode & 7u))) != 0;
}

static bool pressed(const uint8_t *keys, unsigned scancode) {
  return keyDown(keys, scancode) && !keyDown(previousKeys, scancode);
}

// The key the Atari sees: the one pressed last that is still down.
static void updateCurrentKey(const uint8_t *keys) {
  if (currentKey != 0 && !keyDown(keys, currentKey)) currentKey = 0;
  for (unsigned scancode = 1; scancode < 0x73; scancode++) {
    if ((stToAtari[scancode].plain & MAPPED) && pressed(keys, scancode)) {
      currentKey = (uint8_t)scancode;
    }
  }
}

static void queueKeyPresses(const uint8_t *keys, bool shift) {
  for (unsigned scancode = 1; scancode < 0x73; scancode++) {
    if (!pressed(keys, scancode)) continue;
    unsigned next = (keyQueueHead + 1u) % KEY_QUEUE_SIZE;
    if (next == keyQueueTail) break;  // full: drop
    keyQueue[keyQueueHead].scancode = (uint8_t)scancode;
    keyQueue[keyQueueHead].shift = shift;
    keyQueueHead = next;
  }
}

static void releaseAll(void) {
  a8machine_input.joy[0] = 0;
  a8machine_input.trig[0] = 0;
  a8machine_input.consol = 0;
  a8machine_input.shift = false;
  a8machine_input.key = AKEY_NONE;
  a8machine_input.breakKey = false;
  a8machine_input.reset = A8MACHINE_RESET_NONE;
  currentKey = 0;
}

static void applyState(const uint8_t *keys) {
  bool shift = keyDown(keys, ST_LSHIFT) || keyDown(keys, ST_RSHIFT);
  queueKeyPresses(keys, shift);
  if (menuMode) {
    for (unsigned i = 0; i < 16; i++) previousKeys[i] = keys[i];
    return;  // the menu has the keys; the Atari sees none
  }

  // Joystick port -> Atari joystick 1. The IKBD's bits 0-3 (up, down, left,
  // right) are the order a8machine_input uses. Fire also comes as a mouse
  // button (scancode bit 0).
  uint8_t joy = keys[15];
  a8machine_input.joy[0] = joy & 0x0Fu;
  a8machine_input.trig[0] = ((joy & 0x80u) || (keys[0] & 0x01u)) ? 1 : 0;

  uint8_t consol = 0;
  if (keyDown(keys, ST_F1)) consol |= 0x01;  // START
  if (keyDown(keys, ST_F2)) consol |= 0x02;  // SELECT
  if (keyDown(keys, ST_F3)) consol |= 0x04;  // OPTION
  a8machine_input.consol = consol;

  bool ctrl = keyDown(keys, ST_CTRL);
  updateCurrentKey(keys);
  int16_t code = AKEY_NONE;
  if (currentKey != 0) {
    const KeyMap *map = &stToAtari[currentKey];
    if (ctrl) {
      code = (int16_t)((map->plain & 0xFFu) | AKEY_CTRL |
                       (shift ? AKEY_SHFT : 0));
    } else {
      code = (int16_t)((shift ? map->shifted : map->plain) & 0xFFu);
    }
  }
  a8machine_input.shift = shift;
  a8machine_input.key = code;
  a8machine_input.breakKey = keyDown(keys, ST_UNDO);

  uint8_t reset = A8MACHINE_RESET_NONE;
  if (keyDown(keys, ST_F5)) reset = A8MACHINE_RESET_WARM;
  if (keyDown(keys, ST_F6)) reset = A8MACHINE_RESET_COLD;
  a8machine_input.reset = reset;

  for (unsigned i = 0; i < 16; i++) previousKeys[i] = keys[i];
}

// From chandler_loop() in core 0's main loop: runs from flash, to keep
// .data (and the RAM functions in it) small.
static void commandCb(TransmissionProtocol *protocol, uint16_t *payloadPtr) {
  if (protocol->command_id != A8INPUT_CMD) return;
  if (protocol->payload_size < 4 + 16) return;
  uint8_t keys[16];
  for (unsigned i = 0; i < 4; i++) {
    uint32_t value = TPROTO_GET_PAYLOAD_PARAM32(payloadPtr);
    payloadPtr += 2;
    keys[4 * i + 0] = (uint8_t)(value >> 24);
    keys[4 * i + 1] = (uint8_t)(value >> 16);
    keys[4 * i + 2] = (uint8_t)(value >> 8);
    keys[4 * i + 3] = (uint8_t)value;
  }
  applyState(keys);
}

bool a8input_nextKey(A8InputKey *key) {
  if (keyQueueTail == keyQueueHead) return false;
  *key = keyQueue[keyQueueTail];
  keyQueueTail = (keyQueueTail + 1u) % KEY_QUEUE_SIZE;
  return true;
}

void a8input_setMenuMode(bool on) {
  menuMode = on;
  if (on) releaseAll();
}

void a8input_requestQuit(void) {
  quitCount++;
  A8WINDOW_WORDS(A8WINDOW_QUIT_OFFSET)[0] = quitCount;
}

void a8input_init(void) {
  A8WINDOW_WORDS(A8WINDOW_QUIT_OFFSET)[0] = quitCount;
  chandler_addCB(commandCb);
}

void a8input_publishBootId(void) {
  uint16_t id = (uint16_t)get_rand_32();
  if (id == 0) id = 1;
  A8WINDOW_WORDS(A8WINDOW_BOOT_ID_OFFSET)[0] = id;
}
