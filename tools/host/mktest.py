#!/usr/bin/env python3
"""Writes small Atari test files, to check the XEX loader, the SIO trap and
the sound without anybody's software: test.xex, test.atr and sound.xex in
the directory given (default: the current one).

test.xex  an INIT segment at $0600 turns the border red (COLOR4), the main
          program at $2000 writes "XEX OK" to the top of the screen and
          turns the background green (COLOR2); RUNAD points at it.
test.atr  a single-density disk (720 sectors) that boots three sectors at
          $0700: the boot code points DOSVEC at the main program in sector
          2, which writes "ATR OK" and turns the background blue.
sound.xex an INIT segment plays an A major chord on POKEY channels 1-3
          (440, 554 and 659 Hz, pure tones, volumes 8, 6, 4); the main
          program writes "SOUND OK" on purple.
"""

import os
import sys

SAVMSC = 0x58
COLOR2 = 0x02C6
COLOR4 = 0x02C8


def internal(text):
    """ASCII (upper case) to Atari internal screen codes."""
    return bytes(ord(c) - 0x20 if 0x20 <= ord(c) < 0x60 else ord(c)
                 for c in text)


def writer(org, message, colour):
    """6502 code at org: copy message to the screen, set COLOR2, loop."""
    msg = internal(message)
    code = bytearray()
    code += bytes([0xA5, SAVMSC, 0x85, 0xCB, 0xA5, SAVMSC + 1, 0x85, 0xCC])
    code += bytes([0xA0, 0x00])                       # LDY #0
    loop = org + len(code)
    msg_addr = org + 0x20
    code += bytes([0xB9, msg_addr & 0xFF, msg_addr >> 8])  # LDA msg,Y
    code += bytes([0x91, 0xCB, 0xC8, 0xC0, len(msg)])      # STA (),Y INY CPY
    code += bytes([0xD0, (loop - (org + len(code) + 2)) & 0xFF])  # BNE loop
    code += bytes([0xA9, colour, 0x8D, COLOR2 & 0xFF, COLOR2 >> 8])
    halt = org + len(code)
    code += bytes([0x4C, halt & 0xFF, halt >> 8])     # JMP *
    assert len(code) <= 0x20
    code += bytes(0x20 - len(code)) + msg
    return bytes(code)


def segment(start, data):
    end = start + len(data) - 1
    return bytes([start & 0xFF, start >> 8, end & 0xFF, end >> 8]) + data


def make_xex():
    init = bytes([0xA9, 0x34, 0x8D, COLOR4 & 0xFF, COLOR4 >> 8, 0x60])
    out = b"\xff\xff" + segment(0x0600, init)
    out += segment(0x02E2, bytes([0x00, 0x06]))       # INITAD = $0600
    out += b"\xff\xff" + segment(0x2000, writer(0x2000, "XEX OK", 0xC4))
    out += segment(0x02E0, bytes([0x00, 0x20]))       # RUNAD = $2000
    return out


def make_sound_xex():
    init = bytearray([0xA9, 0x00, 0x8D, 0x08, 0xD2,  # AUDCTL = 0 (64 kHz)
                      0xA9, 0x03, 0x8D, 0x0F, 0xD2])  # SKCTL = 3
    # AUDF = 63337 / (2 * f) - 1 at 64 kHz.
    for reg, value in ((0x00, 0x47), (0x01, 0xA8),   # 440 Hz, volume 8
                       (0x02, 0x38), (0x03, 0xA6),   # 554 Hz, volume 6
                       (0x04, 0x2F), (0x05, 0xA4),   # 659 Hz, volume 4
                       (0x07, 0x00)):                # channel 4 off
        init += bytes([0xA9, value, 0x8D, reg, 0xD2])
    init += b"\x60"
    out = b"\xff\xff" + segment(0x0600, bytes(init))
    out += segment(0x02E2, bytes([0x00, 0x06]))       # INITAD = $0600
    out += segment(0x2000, writer(0x2000, "SOUND OK", 0x54))
    out += segment(0x02E0, bytes([0x00, 0x20]))       # RUNAD = $2000
    return out


def make_atr():
    main = 0x0780
    boot = bytes([0x00, 0x03, 0x00, 0x07, 0x0F, 0x07,
                  0xA9, main & 0xFF, 0x85, 0x0A, 0xA9, main >> 8, 0x85, 0x0B,
                  0x18, 0x60])
    sectors = bytearray(720 * 128)
    sectors[0:len(boot)] = boot
    code = writer(main, "ATR OK", 0x84)
    sectors[128:128 + len(code)] = code
    paragraphs = len(sectors) // 16
    header = bytes([0x96, 0x02, paragraphs & 0xFF, (paragraphs >> 8) & 0xFF,
                    0x80, 0x00, paragraphs >> 16]) + bytes(9)
    return header + bytes(sectors)


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "test.xex"), "wb") as f:
        f.write(make_xex())
    with open(os.path.join(folder, "test.atr"), "wb") as f:
        f.write(make_atr())
    with open(os.path.join(folder, "sound.xex"), "wb") as f:
        f.write(make_sound_xex())
    print("Wrote test.xex, test.atr and sound.xex to", folder)


if __name__ == "__main__":
    main()
