/**
 * File: a8sound.c
 * Description: POKEY as YM2149 registers (see a8sound.h).
 * License: GPL v3
 *
 * Per channel, once per 20 ms frame:
 *   - Divider: a POKEY channel's output changes every d clocks of the PAL
 *     machine clock (1,773,447 Hz): d = (AUDF + 1) * 28 at 64 kHz,
 *     (AUDF + 1) * 114 at 15 kHz, AUDF + 4 at 1.79 MHz; two joined channels
 *     count AUDF(low) + 256 * AUDF(high), plus 7 at 1.79 MHz.
 *   - Pitch: a pure tone is clock / 2d Hz; the YM (2 MHz) takes the period
 *     125000 / Hz = d * 250000 / 1773447.
 *   - Distortion (AUDC bits 5-7): pure tone (bit 5) plays as a YM tone; the
 *     4-bit poly repeats every 15 changes, so it plays as a tone 7.5 times
 *     lower; the 17/9-bit poly sampled every d clocks is noise with a YM
 *     noise period of half the tone period, and with the 5-bit poly in
 *     front of it (bit 7 clear) about half as fast.
 *   - Volume: AUDC bits 0-3, linear on POKEY, on the YM's logarithmic scale
 *     (about 3 dB per step). Volume-only output (bit 4) is silent here: it
 *     plays samples, which change far faster than once a frame.
 */

#include "a8sound.h"

#include <stdbool.h>
#include <stdint.h>

#include "a8window.h"
#include "pokey.h"

#define YM_BYTES 12
#define YM_TONE_MAX 0x0FFF
#define YM_NOISE_MAX 31
// 250000 / 1773447 as a 16.16 fixed-point factor.
#define YM_PERIOD_FACTOR 9239u

// POKEY volume 0..15 (linear) -> YM volume: 15 + 2 * log2(v / 15).
static const uint8_t ymVolume[16] = {0,  7,  9,  10, 11, 12, 12, 13,
                                     13, 14, 14, 14, 14, 15, 15, 15};

typedef struct {
  uint8_t volume;   // YM volume, 0 = silent
  bool noise;       // plays on the noise generator
  uint16_t period;  // YM tone period, or noise period
} Voice;

// The YM channel each POKEY channel played on in the last frame (-1: none),
// so a channel that keeps playing keeps its YM channel.
static int8_t ymChannelOf[4] = {-1, -1, -1, -1};

// The POKEY clocks between two changes of channel ch's output.
static uint32_t dividerClocks(int ch, uint8_t audctl) {
  uint32_t base = (audctl & POKEY_CLOCK_15) ? 114u : 28u;
  bool fast1 = (audctl & POKEY_CH1_179) != 0;
  bool fast3 = (audctl & POKEY_CH3_179) != 0;
  if ((ch == 1 && (audctl & POKEY_CH1_CH2)) ||
      (ch == 3 && (audctl & POKEY_CH3_CH4))) {
    uint32_t n = POKEY_AUDF[ch - 1] | ((uint32_t)POKEY_AUDF[ch] << 8);
    bool fast = (ch == 1) ? fast1 : fast3;
    return fast ? n + 7u : (n + 1u) * base;
  }
  uint32_t n = POKEY_AUDF[ch];
  bool fast = (ch == 0 && fast1) || (ch == 2 && fast3);
  return fast ? n + 4u : (n + 1u) * base;
}

static uint16_t clamp(uint32_t value, uint32_t max) {
  if (value < 1u) return 1u;
  return (uint16_t)(value > max ? max : value);
}

static Voice channelVoice(int ch, uint8_t audctl) {
  Voice voice = {0, false, 0};
  uint8_t audc = POKEY_AUDC[ch];
  // The low half of a joined pair only clocks the high half.
  bool lowOfPair = (ch == 0 && (audctl & POKEY_CH1_CH2)) ||
                   (ch == 2 && (audctl & POKEY_CH3_CH4));
  if ((audc & 0x0F) == 0 || (audc & 0x10) || lowOfPair) return voice;
  uint32_t tone =
      (uint32_t)(((uint64_t)dividerClocks(ch, audctl) * YM_PERIOD_FACTOR +
                  0x8000u) >> 16);
  switch (audc & 0xE0) {
    case 0x20:  // pure tone (5-bit poly in front: played pure)
    case 0x60:
    case 0xA0:
    case 0xE0:
      voice.period = clamp(tone, YM_TONE_MAX);
      break;
    case 0xC0:  // 4-bit poly: a buzz at its 15-step period
      voice.period = clamp(tone * 15u / 2u, YM_TONE_MAX);
      break;
    case 0x80:  // 17- or 9-bit poly: noise
      voice.noise = true;
      voice.period = clamp(tone / 2u, YM_NOISE_MAX);
      break;
    default:  // 0x00, 0x40: 5-bit poly in front of another: slower noise
      voice.noise = true;
      voice.period = clamp(tone, YM_NOISE_MAX);
      break;
  }
  voice.volume = ymVolume[audc & 0x0F];
  return voice;
}

static void publish(const uint8_t *ym) {
  volatile uint16_t *dst = A8WINDOW_WORDS(A8WINDOW_YM_OFFSET);
  for (int i = 0; i < YM_BYTES / 2; i++) {
    dst[i] = (uint16_t)((ym[2 * i] << 8) | ym[2 * i + 1]);
  }
}

void a8sound_frame(void) {
  uint8_t audctl = POKEY_AUDCTL[0];
  Voice voices[4];
  int order[4];
  for (int ch = 0; ch < 4; ch++) {
    voices[ch] = channelVoice(ch, audctl);
    // Insertion sort by volume, loudest first; equal volumes keep their
    // channel order.
    int i = ch;
    while (i > 0 && voices[order[i - 1]].volume < voices[ch].volume) {
      order[i] = order[i - 1];
      i--;
    }
    order[i] = ch;
  }

  // The three loudest audible channels play, on the YM channel they had.
  int8_t ymChannel[4] = {-1, -1, -1, -1};
  bool taken[3] = {false, false, false};
  for (int k = 0; k < 3; k++) {
    int ch = order[k];
    if (voices[ch].volume == 0 || ymChannelOf[ch] < 0) continue;
    ymChannel[ch] = ymChannelOf[ch];
    taken[ymChannelOf[ch]] = true;
  }
  for (int k = 0; k < 3; k++) {
    int ch = order[k];
    if (voices[ch].volume == 0 || ymChannel[ch] >= 0) continue;
    int y = 0;
    while (taken[y]) y++;
    ymChannel[ch] = (int8_t)y;
    taken[y] = true;
  }

  uint8_t ym[YM_BYTES] = {0};
  uint8_t mixer = 0x3F;  // tone and noise off (1 = off)
  uint8_t noiseVolume = 0;
  for (int ch = 0; ch < 4; ch++) {
    ymChannelOf[ch] = ymChannel[ch];
    int y = ymChannel[ch];
    if (y < 0) continue;
    const Voice *voice = &voices[ch];
    if (voice->noise) {
      mixer &= (uint8_t)~(0x08u << y);
      if (voice->volume > noiseVolume) {  // the loudest sets the period
        noiseVolume = voice->volume;
        ym[6] = (uint8_t)voice->period;
      }
    } else {
      mixer &= (uint8_t)~(0x01u << y);
      ym[2 * y] = (uint8_t)voice->period;
      ym[2 * y + 1] = (uint8_t)(voice->period >> 8);
    }
    ym[8 + y] = voice->volume;
  }
  ym[7] = mixer;
  publish(ym);
}

void a8sound_silence(void) {
  uint8_t ym[YM_BYTES] = {0};
  ym[7] = 0x3F;
  publish(ym);
}
