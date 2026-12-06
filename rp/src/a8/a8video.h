/**
 * File: a8video.h
 * Description: Turns the Atari picture into an ST low-resolution screen in
 * the cartridge window (layout in a8window.h), from which the ST copies the
 * lines that changed.
 * License: GPL v3
 *
 * Lines: ANTIC renders 240 lines of 320 pixels, and all of them go to the
 * ST, which opens its bottom border for the 40 below its own 200 (at 60 Hz
 * it shows lines 20-219). Each pixel is an Atari colour (hue in bits 4-7,
 * luminance in bits 0-3).
 *
 * Colours: the ST shows 16 of its 512 colours at a time, the Atari up to
 * 128 (256 in GTIA modes), and display list interrupts change them line by
 * line. Every Atari colour has a nearest ST colour (3 bits per channel).
 * Per frame the converter counts the pixels of each, and at the end of the
 * frame picks the ST palette for the next one: ST colour 0 (also the ST's
 * border) is the Atari background COLBK, the other 15 the most used colours.
 * A colour that stays in the set keeps its index, so a stable picture keeps
 * its lines; a colour left out shows as the nearest one in the set.
 *
 * Protocol: the ST keeps, per screen buffer of its own, the FRAME value it
 * last copied, and copies a line again when (int16_t)(stamp - copied) > 0.
 * A line changed while the ST copies it carries a stamp newer than the
 * FRAME the ST read before copying, so the ST takes it again on its next
 * pass. The palette published with a frame is the one its lines were
 * converted with.
 */

#ifndef A8VIDEO_H
#define A8VIDEO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The first line of text: the first line an ST at 60 Hz shows, which has
// room for 25 rows below it.
#define A8VIDEO_TEXT_TOP 20

// Core 0: clear the screen area and mark every line as changed. Call before
// core 1 starts.
void a8video_init(void);

// Core 0: convert the lines core 1 posts, from the inter-core FIFO's
// interrupt. Call after core 1 has been launched (the launch uses the FIFO).
void a8video_startConverter(void);

// Core 1: one line of the picture (0..239), 320 Atari colours. Copies the
// line and returns; waits only while all slots are still being converted.
void a8video_line(int line, const uint8_t *pixels);

// Core 0: the 1 KB font (the OS ROM's character set at $E000) for
// a8video_setText.
void a8video_setFont(const uint8_t *osFont);

// Core 0: draw count rows of text (up to 25, 40 characters each) over the
// picture from line A8VIDEO_TEXT_TOP on, white on dark blue, row invertRow
// in reverse video (-1: none), or with NULL remove them. The lines above and
// below turn dark blue. The converter leaves all lines alone until the text
// is removed. Meant for a paused core 1: a frame ending
// meanwhile puts its own palette back.
void a8video_setText(const char *const rows[], int count, int invertRow);

// Core 0: the same over a running Atari, in the picture's ST colours 0 and 1
// (the palette stays the picture's), or with NULL remove it. Only the text's
// own lines are covered.
void a8video_setOverlay(const char *const rows[], int count);

// Core 1: the frame is complete; background is COLBK. Core 0 publishes the
// frame with its palette and picks the palette for the next one, after
// converting the frame's lines.
void a8video_frameEnd(uint8_t background);

#ifdef __cplusplus
}
#endif

#endif  // A8VIDEO_H
