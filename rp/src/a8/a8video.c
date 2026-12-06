/**
 * File: a8video.c
 * Description: Turns the Atari picture into an ST low-resolution screen in
 * the cartridge window (see a8video.h for the colours and the protocol).
 *
 * Converting a line takes core 0 some 15 us, too much to leave to core 1.
 * So core 1 only copies each line into one of A8VIDEO_SLOTS slots and posts
 * its number through the inter-core FIFO; the FIFO's interrupt on core 0
 * converts it, whatever core 0's main loop is doing. The end of a frame
 * goes through the same FIFO, so it is handled after that frame's lines.
 * (The same scheme as the C64 emulator's c64video.c.)
 * License: GPL v3
 */

#include "a8video.h"

#include <assert.h>
#include <string.h>

#include "a8window.h"
#include "colours.h"  // MCUME's Atari palette, colourtable[256] as RGB
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/platform.h"

static_assert(A8WINDOW_END_OFFSET <= CHANDLER_FRAMEBUFFER_OFFSET,
              "Atari window buffers overlap the terminal framebuffer");

#define LINE_PIXELS 320
#define NO_COLOUR 0xFFFFu  // a free slot
#define ST_COLOURS 16

// Per Atari colour, the nearest ST colour as RGB333 (r << 6 | g << 3 | b).
static uint16_t atariRgb[256];
// Per Atari colour, the ST index it is drawn with in the current frame.
static uint8_t slotOf[256];
// Per ST index, its RGB333, or NO_COLOUR.
static uint16_t slotRgb[ST_COLOURS];
// Per ST index, the index spread over the low bit of each byte: bit 8*p is
// bitplane p. Shifting eight of these into one word leaves, in byte p,
// plane p of those eight pixels.
static uint32_t planeBits[ST_COLOURS];
// Pixels of each Atari colour in the frame being converted.
static uint16_t histogram[256];
// Pixels of each ST colour, while picking the palette.
static uint16_t rgbCount[512];

// Number of the frame being converted; the last finished one is this - 1.
// Core 0 only, like the tables above.
static uint16_t renderingFrame;

// Line slots between the cores. Core 1 fills a free slot and posts
// (line << 8) | slot; core 0 converts it and frees the slot.
#define A8VIDEO_SLOTS 8
#define POST_FRAME_END 0x80000000u
static uint8_t slotPixels[A8VIDEO_SLOTS][LINE_PIXELS];
static volatile bool slotBusy[A8VIDEO_SLOTS];
static unsigned nextSlot;  // core 1 only

// Text drawn over the picture covers lines textFirst..textEnd-1; the
// converter leaves them alone. The font is the OS ROM's.
static volatile int textFirst;
static volatile int textEnd;
static const uint8_t *font;

// 8-bit channel to 3 bits, rounded.
static unsigned to3(unsigned channel) { return (channel * 7u + 127u) / 255u; }

static unsigned distance(uint16_t a, uint16_t b) {
  int dr = (int)(a >> 6) - (int)(b >> 6);
  int dg = (int)((a >> 3) & 7u) - (int)((b >> 3) & 7u);
  int db = (int)(a & 7u) - (int)(b & 7u);
  // Weighted like the eye's sensitivity: green most, blue least.
  return (unsigned)(3 * dr * dr + 4 * dg * dg + 2 * db * db);
}

// Each Atari colour to its own ST colour if it has a slot, else to the
// nearest slot.
static void mapColours(void) {
  for (unsigned c = 0; c < 256; c++) {
    uint16_t rgb = atariRgb[c];
    unsigned best = 0;
    unsigned bestDistance = ~0u;
    for (unsigned s = 0; s < ST_COLOURS; s++) {
      if (slotRgb[s] == NO_COLOUR) continue;
      unsigned d = distance(rgb, slotRgb[s]);
      if (d < bestDistance) {
        bestDistance = d;
        best = s;
        if (d == 0) break;
      }
    }
    slotOf[c] = (uint8_t)best;
  }
}

static void publishPalette(void) {
  volatile uint16_t *palette = A8WINDOW_WORDS(A8WINDOW_PALETTE_OFFSET);
  for (unsigned s = 0; s < ST_COLOURS; s++) {
    uint16_t rgb = slotRgb[s] == NO_COLOUR ? 0 : slotRgb[s];
    palette[s] =
        (uint16_t)(((rgb >> 6) << 8) | (((rgb >> 3) & 7u) << 4) | (rgb & 7u));
  }
}

// Pick the palette for the next frame from the histogram of the last one.
static void pickPalette(uint8_t background) {
  static uint16_t used[256];  // the distinct ST colours of the frame
  unsigned usedCount = 0;
  for (unsigned c = 0; c < 256; c++) {
    if (histogram[c] == 0) continue;
    uint16_t rgb = atariRgb[c];
    if (rgbCount[rgb] == 0) used[usedCount++] = rgb;
    rgbCount[rgb] = (uint16_t)(rgbCount[rgb] + histogram[c]);
    histogram[c] = 0;
  }
  uint16_t backgroundRgb = atariRgb[background];

  // The 15 most used colours besides the background.
  uint16_t chosen[ST_COLOURS - 1];
  unsigned chosenCount = 0;
  rgbCount[backgroundRgb] = 0;
  while (chosenCount < ST_COLOURS - 1) {
    unsigned best = 0;
    uint16_t bestCount = 0;
    for (unsigned i = 0; i < usedCount; i++) {
      if (rgbCount[used[i]] > bestCount) {
        bestCount = rgbCount[used[i]];
        best = i;
      }
    }
    if (bestCount == 0) break;
    chosen[chosenCount++] = used[best];
    rgbCount[used[best]] = 0;
  }
  for (unsigned i = 0; i < usedCount; i++) rgbCount[used[i]] = 0;

  // Colours already in a slot keep it; the others take the slots left.
  uint16_t next[ST_COLOURS];
  bool taken[ST_COLOURS] = {false};
  bool placed[ST_COLOURS - 1] = {false};
  next[0] = backgroundRgb;
  taken[0] = true;
  for (unsigned s = 1; s < ST_COLOURS; s++) {
    next[s] = NO_COLOUR;
    for (unsigned i = 0; i < chosenCount; i++) {
      if (!placed[i] && chosen[i] == slotRgb[s]) {
        next[s] = chosen[i];
        taken[s] = true;
        placed[i] = true;
        break;
      }
    }
  }
  unsigned s = 1;
  for (unsigned i = 0; i < chosenCount; i++) {
    if (placed[i]) continue;
    while (taken[s]) s++;
    next[s] = chosen[i];
    taken[s] = true;
  }
  // Slots nobody needs keep their colour, unless it is there already: more
  // colours to approximate with, and nothing to change.
  for (s = 1; s < ST_COLOURS; s++) {
    if (taken[s] || slotRgb[s] == NO_COLOUR) continue;
    bool duplicate = false;
    for (unsigned t = 0; t < ST_COLOURS; t++) {
      if (taken[t] && next[t] == slotRgb[s]) duplicate = true;
    }
    if (!duplicate) next[s] = slotRgb[s];
  }

  if (memcmp(next, slotRgb, sizeof(next)) != 0) {
    memcpy(slotRgb, next, sizeof(next));
    mapColours();
  }
}

void a8video_init(void) {
  volatile uint16_t *screen = A8WINDOW_WORDS(A8WINDOW_SCREEN_OFFSET);
  for (unsigned i = 0; i < A8WINDOW_SCREEN_SIZE / 2; i++) {
    screen[i] = 0;
  }
  for (unsigned c = 0; c < 256; c++) {
    unsigned rgb = colourtable[c];
    atariRgb[c] = (uint16_t)((to3((rgb >> 16) & 0xFFu) << 6) |
                             (to3((rgb >> 8) & 0xFFu) << 3) |
                             to3(rgb & 0xFFu));
  }
  for (unsigned s = 0; s < ST_COLOURS; s++) {
    slotRgb[s] = NO_COLOUR;
    planeBits[s] = (s & 1u) | ((s & 2u) << 7) | ((s & 4u) << 14) |
                   ((s & 8u) << 21);
  }
  slotRgb[0] = 0;  // black until the first frame has been counted
  mapColours();
  memset(histogram, 0, sizeof(histogram));
  memset(rgbCount, 0, sizeof(rgbCount));
  // Every line counts as changed in frame 1, newer than anything an ST
  // buffer can have copied (it starts by copying everything anyway).
  renderingFrame = 1;
  A8WINDOW_WORDS(A8WINDOW_FRAME_OFFSET)[0] = 0;
  volatile uint16_t *stamps = A8WINDOW_WORDS(A8WINDOW_STAMPS_OFFSET);
  for (unsigned line = 0; line < A8WINDOW_LINES; line++) {
    stamps[line] = renderingFrame;
  }
  publishPalette();
  // The YM2149 registers the viewer writes every VBL: silent (register 7,
  // the low byte of the fourth word, turns tone and noise off) until the
  // POKEY translation fills them.
  volatile uint16_t *ym = A8WINDOW_WORDS(A8WINDOW_YM_OFFSET);
  for (unsigned i = 0; i < 6; i++) ym[i] = (i == 3) ? 0x003F : 0;
}

static void __not_in_flash_func(convertLine)(int line, const uint8_t *pixels) {
  if (line >= textFirst && line < textEnd) return;
  volatile uint16_t *dst =
      A8WINDOW_WORDS(A8WINDOW_SCREEN_OFFSET + line * A8WINDOW_LINE_BYTES);
  uint16_t changed = 0;
  for (int group = 0; group < 20; group++) {
    uint32_t left = 0;
    uint32_t right = 0;
    for (int i = 0; i < 8; i++) {
      uint8_t c = pixels[i];
      histogram[c]++;
      left = (left << 1) | planeBits[slotOf[c]];
    }
    for (int i = 8; i < 16; i++) {
      uint8_t c = pixels[i];
      histogram[c]++;
      right = (right << 1) | planeBits[slotOf[c]];
    }
    pixels += 16;
    uint16_t words[4] = {
        (uint16_t)(((left & 0xFFu) << 8) | (right & 0xFFu)),
        (uint16_t)((left & 0xFF00u) | ((right >> 8) & 0xFFu)),
        (uint16_t)(((left >> 8) & 0xFF00u) | ((right >> 16) & 0xFFu)),
        (uint16_t)(((left >> 16) & 0xFF00u) | (right >> 24))};
    for (int plane = 0; plane < 4; plane++) {
      changed |= (uint16_t)(dst[plane] ^ words[plane]);
      dst[plane] = words[plane];
    }
    dst += 4;
  }
  if (changed) {
    A8WINDOW_WORDS(A8WINDOW_STAMPS_OFFSET)[line] = renderingFrame;
  }
}

void a8video_setFont(const uint8_t *osFont) { font = osFont; }

// ASCII to an Atari internal character code; anything else is a space.
static uint8_t internalCode(char c) {
  uint8_t u = (uint8_t)c;
  if (u >= 0x20 && u < 0x60) return (uint8_t)(u - 0x20);
  if (u >= 0x60 && u < 0x80) return u;
  return 0;
}

// The menu's colours: ST colour 1 (text) on colour 0.
#define TEXT_BACKGROUND 0x0136  // dark blue
#define TEXT_FOREGROUND 0x0777  // white

static void drawText(const char *const rows[], int count, int invertRow,
                     bool menuColours) {
  if (rows == NULL || count <= 0 || font == NULL) {
    // The converter redraws the lines, and stamps them since they differ;
    // the next frame's palette replaces the text colours.
    textFirst = 0;
    textEnd = 0;
    return;
  }
  const int maxRows = (A8WINDOW_LINES - 2 * A8VIDEO_TEXT_TOP) / 8;
  if (count > maxRows) count = maxRows;
  volatile uint16_t *stamps = A8WINDOW_WORDS(A8WINDOW_STAMPS_OFFSET);
  volatile uint16_t *palette = A8WINDOW_WORDS(A8WINDOW_PALETTE_OFFSET);
  uint32_t irq = save_and_disable_interrupts();
  if (menuColours) {
    // The whole picture: the lines around the text in colour 0.
    textFirst = 0;
    textEnd = A8WINDOW_LINES;
    palette[0] = TEXT_BACKGROUND;
    palette[1] = TEXT_FOREGROUND;
    for (int line = 0; line < A8WINDOW_LINES; line++) {
      if (line >= A8VIDEO_TEXT_TOP && line < A8VIDEO_TEXT_TOP + count * 8) {
        continue;
      }
      volatile uint16_t *dst =
          A8WINDOW_WORDS(A8WINDOW_SCREEN_OFFSET + line * A8WINDOW_LINE_BYTES);
      for (int i = 0; i < A8WINDOW_LINE_BYTES / 2; i++) dst[i] = 0;
      stamps[line] = renderingFrame;
    }
  } else {
    textFirst = A8VIDEO_TEXT_TOP;
    textEnd = A8VIDEO_TEXT_TOP + count * 8;
  }
  for (int row = 0; row < count; row++) {
    const char *text = rows[row] ? rows[row] : "";
    size_t len = strlen(text);
    uint8_t invert = (row == invertRow) ? 0xFF : 0x00;
    for (int y = 0; y < 8; y++) {
      int line = A8VIDEO_TEXT_TOP + row * 8 + y;
      volatile uint16_t *dst =
          A8WINDOW_WORDS(A8WINDOW_SCREEN_OFFSET + line * A8WINDOW_LINE_BYTES);
      for (int group = 0; group < 20; group++) {
        // Two characters per 16-pixel group, in ST colour 1 on colour 0.
        size_t left = (size_t)(2 * group);
        uint8_t leftBits =
            font[internalCode(left < len ? text[left] : ' ') * 8 + y] ^ invert;
        uint8_t rightBits =
            font[internalCode(left + 1 < len ? text[left + 1] : ' ') * 8 + y] ^
            invert;
        dst[0] = (uint16_t)((leftBits << 8) | rightBits);
        dst[1] = 0;
        dst[2] = 0;
        dst[3] = 0;
        dst += 4;
      }
      stamps[line] = renderingFrame;
    }
  }
  restore_interrupts(irq);
}

void a8video_setText(const char *const rows[], int count, int invertRow) {
  drawText(rows, count, invertRow, true);
}

void a8video_setOverlay(const char *const rows[], int count) {
  drawText(rows, count, -1, false);
}

static void __not_in_flash_func(frameEnd)(uint8_t background) {
  // The frame's lines were converted with the current slots: publish them
  // together, then pick the slots for the next frame.
  publishPalette();
  A8WINDOW_WORDS(A8WINDOW_FRAME_OFFSET)[0] = renderingFrame;
  renderingFrame++;
  pickPalette(background);
}

// Core 0: the FIFO from core 1 holds data.
static void __not_in_flash_func(fifoIrq)(void) {
  while (multicore_fifo_rvalid()) {
    uint32_t post = sio_hw->fifo_rd;
    if (post & POST_FRAME_END) {
      frameEnd((uint8_t)post);
    } else {
      unsigned slot = post & 0xFFu;
      convertLine((int)(post >> 8), slotPixels[slot]);
      __dmb();
      slotBusy[slot] = false;
    }
  }
  multicore_fifo_clear_irq();
}

void a8video_startConverter(void) {
  // No drain: the launch leaves the FIFO empty, and core 1 may already have
  // posted its first line, which a drain would lose with its slot.
  multicore_fifo_clear_irq();
  irq_set_exclusive_handler(SIO_IRQ_PROC0, fifoIrq);
  irq_set_enabled(SIO_IRQ_PROC0, true);
}

void __not_in_flash_func(a8video_line)(int line, const uint8_t *pixels) {
  unsigned slot = nextSlot;
  nextSlot = (slot + 1u) % A8VIDEO_SLOTS;
  while (slotBusy[slot]) {
    tight_loop_contents();
  }
  memcpy(slotPixels[slot], pixels, sizeof(slotPixels[slot]));
  slotBusy[slot] = true;
  __dmb();
  multicore_fifo_push_blocking(((uint32_t)line << 8) | slot);
}

void __not_in_flash_func(a8video_frameEnd)(uint8_t background) {
  multicore_fifo_push_blocking(POST_FRAME_END | background);
}
