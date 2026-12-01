/**
 * File: a8lines.h
 * Description: Which 200 of the 240 lines ANTIC renders go to the ST.
 * License: GPL v3
 *
 * The window starts at A8LINES_FIRST_DEFAULT, where a normal display list's
 * 192 lines sit with four above and below. A picture with lines outside it
 * (a longer display list, a status line at the bottom) moves it: once a
 * second it goes to where the lines with content fit, all that have had
 * content since the display list took its shape. When they are more than
 * 200, a window they fill stays where it is and another one centres on them.
 * So scrolling text, whose display list keeps its shape, does not make it
 * jump; a new screen with another display list starts afresh.
 *
 * A line has content when it lies in the part of the frame where the display
 * list fetches playfield (modes 2-F) and has a pixel that is not the
 * background. Blank lines above and below show only the background and
 * players and missiles; stars drawn with those do not move the window.
 */

#ifndef A8LINES_H
#define A8LINES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define A8LINES_ANTIC 240         // lines ANTIC hands over
#define A8LINES_FIRST_DEFAULT 20  // of them, the first the ST shows

// Core 1, for every line ANTIC hands over (0..239, 320 Atari colours): the
// ST line it goes to (0..199), or -1 when it lies outside the window.
int a8lines_line(int line, const uint8_t *pixels);

// Core 1, at the end of every frame.
void a8lines_frameEnd(void);

// The first ANTIC line the ST shows.
int a8lines_first(void);

#ifdef __cplusplus
}
#endif

#endif  // A8LINES_H
