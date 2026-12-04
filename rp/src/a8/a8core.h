/**
 * File: a8core.h
 * Description: Prototypes the MCUME pico800 core calls without declaring
 * them (it relies on implicit declarations, an error in current GCC).
 * Force-included into the core's sources by CMakeLists.txt.
 * License: GPL v3
 */

#ifndef A8CORE_H
#define A8CORE_H

#include "atari.h"

void emu_DrawLinePal16(unsigned char *VBuf, int width, int height, int line);
void emu_DrawVsync(void);
void emu_printf(const char *text);

uint8 Atari_GetByte(uint16 addr);
void Atari_PutByte(uint16 addr, uint8 byte);
int Atari_PORT(int num);
void INPUT_Scanline(void);

// Atari800's state saving: the core's *_StateSave/*_StateRead functions
// call these; a8state.c and a8machine.c provide them for saved states.
void StateSav_SaveUBYTE(const UBYTE *data, int num);
void StateSav_SaveUWORD(const UWORD *data, int num);
void StateSav_SaveINT(const int *data, int num);
void StateSav_ReadUBYTE(UBYTE *data, int num);
void StateSav_ReadUWORD(UWORD *data, int num);
void StateSav_ReadINT(int *data, int num);
void MEMORY_StateSave(UBYTE SaveVerbose);
void MEMORY_StateRead(UBYTE SaveVerbose, UBYTE StateVersion);

#endif  // A8CORE_H
