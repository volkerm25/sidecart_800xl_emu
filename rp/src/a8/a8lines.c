/**
 * File: a8lines.c
 * Description: The ST's 200 of ANTIC's 240 lines (see a8lines.h).
 * License: GPL v3
 *
 * Each frame's end reads the display list the next frame runs and notes the
 * first and last line it fetches playfield for. Lines in that part are
 * tested for content, and the lines found add up for as long as the display
 * list keeps that shape; only lines outside what has been found need the
 * test, so most lines cost a compare. A display list of another shape (a new
 * screen) starts afresh.
 */

#include "a8lines.h"

#include <stdbool.h>

#include "a8window.h"
#include "antic.h"
#include "atari.h"
#include "gtia.h"

#if defined(A8_HOST_TEST)
#define __not_in_flash_func(f) f  // tools/host: no RP2040
#define __noinline __attribute__((noinline))
#else
#include "pico.h"
#endif

#define BLOCK_FRAMES 50  // one second

static int firstLine = A8LINES_FIRST_DEFAULT;
// The display list's playfield lines in the frame being drawn.
static int playfieldTop = 0;
static int playfieldBottom = A8LINES_ANTIC - 1;
// Lines with content since the display list took that shape.
static int contentTop = A8LINES_ANTIC;
static int contentBottom = -1;
static unsigned blockFrames;

// Whether a line has a pixel that is not the background. ANTIC's line
// buffer is MCUME's UWORD array, so it is read in halfwords.
static inline bool hasContent(const uint8_t *pixels) {
  const uint16_t *p = (const uint16_t *)pixels;
  uint16_t background = (uint16_t)(GTIA_COLBK | (GTIA_COLBK << 8));
  for (int i = 0; i < 160; i++) {
    if (p[i] != background) return true;
  }
  return false;
}

int __not_in_flash_func(a8lines_line)(int line, const uint8_t *pixels) {
  if (line >= playfieldTop && line <= playfieldBottom &&
      (line < contentTop || line > contentBottom) && hasContent(pixels)) {
    if (line < contentTop) contentTop = line;
    if (line > contentBottom) contentBottom = line;
  }
  int stLine = line - firstLine;
  return (stLine >= 0 && stLine < A8WINDOW_LINES) ? stLine : -1;
}

// A display list byte, or false where reading it would touch the I/O area
// (a read of $D500-$D5FF switches cartridge banks).
static bool dlByte(UWORD *addr, UBYTE *byte) {
  if (*addr >= 0xD000 && *addr < 0xD800) return false;
  *byte = ANTIC_GetDLByte(addr);
  return true;
}

// The first and last line the display list at ANTIC_dlist fetches playfield
// for. Without display list DMA or playfield there is none; a display list
// that cannot be read counts as all lines. Vertical scrolling is ignored.
static void __noinline scanDisplayList(void) {
  static const uint8_t heights[16] = {0, 0, 8, 10, 8, 16, 8, 16,
                                      8, 4, 4, 2,  1, 2, 1,  1};
  int top = A8LINES_ANTIC;
  int bottom = -1;
  if ((ANTIC_DMACTL & 0x20) != 0 && (ANTIC_DMACTL & 0x03) != 0) {
    UWORD addr = ANTIC_dlist;
    int line = 0;
    for (int n = 0; n < A8LINES_ANTIC && line < A8LINES_ANTIC; n++) {
      UBYTE op;
      UBYTE lo;
      UBYTE hi;
      if (!dlByte(&addr, &op)) goto unreadable;
      int mode = op & 0x0F;
      int height;
      if (mode == 0) {
        height = ((op >> 4) & 7) + 1;
      } else if (mode == 1) {
        if (!dlByte(&addr, &lo) || !dlByte(&addr, &hi)) goto unreadable;
        if (op & 0x40) break;  // JVB: blank until the vertical blank
        addr = (UWORD)(lo | (hi << 8));
        height = 1;
      } else {
        if ((op & 0x40) && (!dlByte(&addr, &lo) || !dlByte(&addr, &hi))) {
          goto unreadable;
        }
        height = heights[mode];
        if (line < top) top = line;
        bottom = line + height - 1;
      }
      line += height;
    }
  }
  if (bottom >= A8LINES_ANTIC) bottom = A8LINES_ANTIC - 1;
  goto done;
unreadable:
  top = 0;
  bottom = A8LINES_ANTIC - 1;
done:
  if (top != playfieldTop || bottom != playfieldBottom) {
    playfieldTop = top;
    playfieldBottom = bottom;
    contentTop = A8LINES_ANTIC;
    contentBottom = -1;
  }
}

static int windowFor(int top, int bottom) {
  if (bottom < top) return firstLine;  // nothing but background
  if (bottom - top + 1 > A8WINDOW_LINES) {
    // More than fits: a window full of content stays (scrolling text that
    // fills the frame would make it jump), another one centres.
    if (firstLine >= top && firstLine + A8WINDOW_LINES - 1 <= bottom) {
      return firstLine;
    }
    return (top + bottom + 1 - A8WINDOW_LINES) / 2;
  }
  if (top >= A8LINES_FIRST_DEFAULT &&
      bottom < A8LINES_FIRST_DEFAULT + A8WINDOW_LINES) {
    return A8LINES_FIRST_DEFAULT;
  }
  if (top >= firstLine && bottom < firstLine + A8WINDOW_LINES) {
    return firstLine;
  }
  return (top < firstLine) ? top : bottom + 1 - A8WINDOW_LINES;
}

void a8lines_frameEnd(void) {
  scanDisplayList();
  if (++blockFrames < BLOCK_FRAMES) return;
  blockFrames = 0;
  firstLine = windowFor(contentTop, contentBottom);
}

int a8lines_first(void) { return firstLine; }
