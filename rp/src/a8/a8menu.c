/**
 * File: a8menu.c
 * Description: The file menu over the Atari picture (see a8menu.h).
 * License: GPL v3
 *
 * The list shows the files in A8_FOLDER that end in .atr, .xex, .com or
 * .exe, in the order the card's directory holds them, a page at a time.
 */

#include "a8menu.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "a8host.h"
#include "a8input.h"
#include "a8media.h"
#include "a8roms.h"
#include "a8sio.h"
#include "a8video.h"
#include "ff.h"
#include "pico/time.h"

#define ROWS 25
#define COLS 40
#define LIST_FIRST_ROW 3
#define LIST_ROWS 18
#define NAME_SIZE 64

#define SC_ESC 0x01
#define SC_D 0x20
#define SC_E 0x12
#define SC_R 0x13
#define SC_Q 0x10
#define SC_RETURN 0x1C
#define SC_SPACE 0x39
#define SC_F10 0x44
#define SC_UP 0x48
#define SC_LEFT 0x4B
#define SC_RIGHT 0x4D
#define SC_DOWN 0x50
#define SC_ENTER 0x72
#define SC_KEYPAD_OPEN 0x63   // keypad '(': diagnostic overlay on/off
#define SC_KEYPAD_CLOSE 0x64  // keypad ')': dump the Atari to the SD card

// The diagnostic overlay, redrawn five times a second. Drawn from core 0,
// it shows even when core 1 has stopped; then the frame count stands still.
#define OVERLAY_REFRESH_MS 200
#define DUMP_PATH A8_FOLDER "/a8dump.bin"
#define DUMP_MESSAGE_MS 2000

static bool menuOpen;
static int fileCount;  // matching files in the folder
static int pageStart;  // index of the first file on the page
static int selected;   // index of the chosen file
static char names[LIST_ROWS][NAME_SIZE];
static char message[COLS + 1];
static bool overlayOn;
static bool overlayShown;
static absolute_time_t overlayNext;
static char dumpMessage[COLS + 1];
static absolute_time_t dumpMessageUntil;

static bool isMedia(const char *name) {
  size_t n = strlen(name);
  if (n < 4) return false;
  const char *ext = name + n - 4;
  return strcasecmp(ext, ".atr") == 0 || strcasecmp(ext, ".xex") == 0 ||
         strcasecmp(ext, ".com") == 0 || strcasecmp(ext, ".exe") == 0;
}

// Count the files, and keep the names of those from index start on.
static void loadPage(int start) {
  memset(names, 0, sizeof(names));
  fileCount = 0;
  pageStart = start;
  DIR dir;
  FILINFO info;
  if (f_opendir(&dir, A8_FOLDER) != FR_OK) return;
  while (f_readdir(&dir, &info) == FR_OK && info.fname[0] != '\0') {
    if ((info.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !isMedia(info.fname)) {
      continue;
    }
    int slot = fileCount - start;
    if (slot >= 0 && slot < LIST_ROWS) {
      snprintf(names[slot], NAME_SIZE, "%s", info.fname);
    }
    fileCount++;
  }
  f_closedir(&dir);
}

static void render(void) {
  static char text[ROWS][COLS + 1];
  const char *rows[ROWS];
  memset(text, 0, sizeof(text));
  const char *drive = a8media_name();
  snprintf(text[0], COLS + 1, "Atari 8-bit - files in " A8_FOLDER);
  snprintf(text[1], COLS + 1, "D1: %.35s", drive ? drive : "empty");
  if (fileCount == 0) {
    snprintf(text[LIST_FIRST_ROW], COLS + 1,
             " No .atr or .xex files in " A8_FOLDER);
  }
  for (int i = 0; i < LIST_ROWS && pageStart + i < fileCount; i++) {
    snprintf(text[LIST_FIRST_ROW + i], COLS + 1, " %.38s", names[i]);
  }
  if (fileCount > LIST_ROWS) {
    snprintf(text[21], COLS + 1, " Page %d/%d  (cursor left/right)",
             pageStart / LIST_ROWS + 1,
             (fileCount + LIST_ROWS - 1) / LIST_ROWS);
  }
  snprintf(text[22], COLS + 1, "%s", message);
  snprintf(text[23], COLS + 1, "RETURN boot  SPACE +BASIC  F10/Esc back");
  snprintf(text[24], COLS + 1, "D insert  E eject  R reset  Q quit");
  for (int i = 0; i < ROWS; i++) rows[i] = text[i];
  int invertRow =
      (fileCount > 0) ? LIST_FIRST_ROW + (selected - pageStart) : -1;
  a8video_setText(rows, ROWS, invertRow);
}

static void openMenu(void) {
  a8host_setPaused(true);
  a8input_setMenuMode(true);
  menuOpen = true;
  message[0] = '\0';
  int keep = selected;
  loadPage(0);
  if (keep >= fileCount) keep = 0;
  selected = keep;
  if (selected >= LIST_ROWS) loadPage(selected - selected % LIST_ROWS);
  render();
}

static void closeMenu(void) {
  menuOpen = false;
  a8video_setText(NULL, 0, -1);
  a8input_setMenuMode(false);
  a8host_setPaused(false);
}

static void choose(int index) {
  if (fileCount == 0) return;
  if (index < 0) index = 0;
  if (index >= fileCount) index = fileCount - 1;
  selected = index;
  int page = selected - selected % LIST_ROWS;
  if (page != pageStart) loadPage(page);
}

static void bootSelected(bool withBasic) {
  if (fileCount == 0) return;
  const char *name = names[selected - pageStart];
  const char *error = a8media_mount(name);
  if (error != NULL) {
    snprintf(message, sizeof(message), "%.38s", error);
    return;
  }
  a8host_boot(withBasic);
  closeMenu();
}

// Put an ATR disk into drive 1 without restarting the Atari, for programs
// that ask for the next disk.
static void insertSelected(void) {
  if (fileCount == 0) return;
  const char *name = names[selected - pageStart];
  size_t n = strlen(name);
  if (n < 4 || strcasecmp(name + n - 4, ".atr") != 0) {
    snprintf(message, sizeof(message), "Only ATR disks can be inserted.");
    return;
  }
  const char *error = a8media_mount(name);
  if (error != NULL) {
    snprintf(message, sizeof(message), "%.38s", error);
    return;
  }
  closeMenu();
}

static void writeDump(void) {
  bool ok = a8host_writeDump(DUMP_PATH);
  snprintf(dumpMessage, sizeof(dumpMessage), "%s " DUMP_PATH,
           ok ? "Dump saved:" : "Dump FAILED:");
  dumpMessageUntil = make_timeout_time_ms(DUMP_MESSAGE_MS);
  overlayShown = false;  // redraw now
}

// Rows: frame count and 6502 registers; the bytes at the PC, the slowest
// frame, PORTB; ANTIC's display list, DMACTL, NMIEN, POKEY's IRQEN, the scan
// line, drive 1's sector reads and XEX segments; POKEY's sound registers.
static void updateOverlay(void) {
  bool message =
      dumpMessage[0] != '\0' &&
      absolute_time_diff_us(get_absolute_time(), dumpMessageUntil) > 0;
  if (!message) dumpMessage[0] = '\0';
  if ((!overlayOn && !message) || menuOpen) {
    if (overlayShown && !menuOpen) a8video_setOverlay(NULL, 0);
    overlayShown = false;
    return;
  }
  if (overlayShown &&
      absolute_time_diff_us(get_absolute_time(), overlayNext) > 0) {
    return;
  }
  overlayNext = make_timeout_time_ms(OVERLAY_REFRESH_MS);
  A8HostStats st;
  a8host_getStats(&st);
  static char text[4][COLS + 1];
  snprintf(text[0], COLS + 1, "F%08lu PC%04X A%02X X%02X Y%02X S%02X P%02X",
           (unsigned long)st.frames, st.pc, st.a, st.x, st.y, st.sp, st.p);
  snprintf(text[1], COLS + 1, "OP %02X %02X %02X WORST%6luUS PB%02X",
           st.code[0], st.code[1], st.code[2],
           (unsigned long)st.worstFrameUs, st.portb);
  snprintf(text[2], COLS + 1, "DL%04X DM%02X NE%02X IE%02X Y%03u R%lu X%lu",
           st.dlist, st.dmactl, st.nmien, st.irqen, st.ypos,
           (unsigned long)a8sio_sectorReads(),
           (unsigned long)a8sio_xexSegments());
  snprintf(text[3], COLS + 1,
           "AUDF %02X %02X %02X %02X AUDC %02X %02X %02X %02X %02X",
           st.audf[0], st.audf[1], st.audf[2], st.audf[3], st.audc[0],
           st.audc[1], st.audc[2], st.audc[3], st.audctl);
  const char *rows[5] = {text[0], text[1], text[2], text[3], dumpMessage};
  if (!overlayOn) {
    a8video_setOverlay(&rows[4], 1);  // just the dump message
  } else {
    a8video_setOverlay(rows, message ? 5 : 4);
  }
  overlayShown = true;
}

static void handleKey(const A8InputKey *key) {
  if (!menuOpen) {
    if (key->scancode == SC_F10) {
      openMenu();
    } else if (key->scancode == SC_KEYPAD_OPEN) {
      overlayOn = !overlayOn;
    } else if (key->scancode == SC_KEYPAD_CLOSE) {
      writeDump();
    }
    return;
  }
  message[0] = '\0';
  switch (key->scancode) {
    case SC_UP:
      choose(selected - 1);
      break;
    case SC_DOWN:
      choose(selected + 1);
      break;
    case SC_LEFT:
      choose(selected - LIST_ROWS);
      break;
    case SC_RIGHT:
      choose(selected + LIST_ROWS);
      break;
    case SC_RETURN:
    case SC_ENTER:
      bootSelected(false);
      if (!menuOpen) return;
      break;
    case SC_SPACE:
      bootSelected(true);
      if (!menuOpen) return;
      break;
    case SC_D:
      insertSelected();
      if (!menuOpen) return;
      break;
    case SC_E:
      a8media_eject();
      snprintf(message, sizeof(message), "Drive 1 empty.");
      break;
    case SC_R:
      a8host_boot(true);
      closeMenu();
      return;
    case SC_Q:
      a8input_requestQuit();
      closeMenu();
      return;
    case SC_F10:
    case SC_ESC:
      closeMenu();
      return;
    default:
      return;
  }
  render();
}

void a8menu_poll(void) {
  A8InputKey key;
  while (a8input_nextKey(&key)) handleKey(&key);
  updateOverlay();
}

bool a8menu_isOpen(void) { return menuOpen; }
