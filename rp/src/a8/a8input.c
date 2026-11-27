/**
 * File: a8input.c
 * Description: Maps the ST's key and joystick state onto the Atari (see
 * a8input.h for the command).
 * License: GPL v3
 */

#include "a8input.h"

#include <stdbool.h>
#include <stdint.h>

#include "a8machine.h"
#include "a8window.h"
#include "chandler.h"
#include "pico/rand.h"
#include "tprotocol.h"

#define ST_F1 0x3B
#define ST_F2 0x3C
#define ST_F3 0x3D
#define ST_F10 0x44

static uint16_t quitCount;
static bool f10WasDown;

static bool keyDown(const uint8_t *keys, unsigned scancode) {
  return (keys[scancode >> 3] & (1u << (scancode & 7u))) != 0;
}

static void applyState(const uint8_t *keys) {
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

  bool f10Down = keyDown(keys, ST_F10);
  if (f10Down && !f10WasDown) {
    quitCount++;
    A8WINDOW_WORDS(A8WINDOW_QUIT_OFFSET)[0] = quitCount;
  }
  f10WasDown = f10Down;
}

static void __not_in_flash_func(commandCb)(TransmissionProtocol *protocol,
                                           uint16_t *payloadPtr) {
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

void a8input_init(void) {
  A8WINDOW_WORDS(A8WINDOW_QUIT_OFFSET)[0] = quitCount;
  chandler_addCB(commandCb);
}

void a8input_publishBootId(void) {
  uint16_t id = (uint16_t)get_rand_32();
  if (id == 0) id = 1;
  A8WINDOW_WORDS(A8WINDOW_BOOT_ID_OFFSET)[0] = id;
}
