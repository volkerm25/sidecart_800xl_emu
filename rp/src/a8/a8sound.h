/**
 * File: a8sound.h
 * Description: POKEY as YM2149 registers: once per Atari frame the four
 * POKEY channels become YM tone, noise, mixer and volume settings in the
 * cartridge window (A8WINDOW_YM_OFFSET), which the ST writes into its
 * YM2149 at every VBL.
 * License: GPL v3
 *
 * The YM has three channels and one noise generator, POKEY four channels
 * with a noise source each. Per frame the three loudest audible channels
 * play; the loudest noise channel sets the noise period. Left out: the
 * high-pass filters, volume-only output (sampled sound), and the exact
 * sound of the polynomial distortions (4-bit poly plays as a square wave
 * at its fundamental, the 5-, 9- and 17-bit ones as YM noise).
 */

#ifndef A8SOUND_H
#define A8SOUND_H

#ifdef __cplusplus
extern "C" {
#endif

// Core 1, at the end of every Atari frame: publish POKEY as YM registers.
void a8sound_frame(void);

// Core 0, while core 1 is paused: publish silence (a8sound_frame publishes
// the real registers again when core 1 runs).
void a8sound_silence(void);

#ifdef __cplusplus
}
#endif

#endif  // A8SOUND_H
