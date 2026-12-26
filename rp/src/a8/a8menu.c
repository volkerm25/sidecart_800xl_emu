/**
 * File: a8menu.c
 * Description: The file menu over the Atari picture (see a8menu.h).
 * License: GPL v3
 *
 * The list shows the files in A8_FOLDER that end in .atr, .xex, .com,
 * .exe, .cas, .car or .rom, sorted by name (case ignored), a page at a time.
 * The names are read when the menu opens, into one heap block that is freed
 * when it closes.
 *
 * F7 saves the running game's state to STATE_FOLDER, one file per game
 * (named after the file the game was started from), and F8 loads it, with
 * the disk that was in drive 1. A state saved with a cartridge loads only
 * with that cartridge in the slot.
 */

#include "a8menu.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "a8cartstore.h"
#include "a8host.h"
#include "a8machine.h"
#include "a8input.h"
#include "a8media.h"
#include "a8roms.h"
#include "a8sio.h"
#include "a8video.h"
#include "aconfig.h"
#include "ff.h"
#include "pico/time.h"

#define ROWS 25
#define COLS 40
#define LIST_FIRST_ROW 3
#define LIST_ROWS 18

#define SC_ESC 0x01
#define SC_D 0x20
#define SC_E 0x12
#define SC_R 0x13
#define SC_Q 0x10
#define SC_T 0x14
#define SC_M 0x32
#define SC_RETURN 0x1C
#define SC_SPACE 0x39
#define SC_F7 0x41   // save the game's state
#define SC_F8 0x42   // load it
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
#define STATUS_MESSAGE_MS 2000
#define STATE_FOLDER A8_FOLDER "/states"
#define STATE_EXTENSION ".a8s"

static bool menuOpen;
static int fileCount;  // matching files in the folder
static int pageStart;  // index of the first file on the page
static int selected;   // index of the chosen file
// The sorted names: fileCount pointers into one heap block (NULL while the
// menu is closed).
static char **names;
static char message[COLS + 1];
static bool overlayOn;
static bool overlayShown;
static absolute_time_t overlayNext;
static char statusMessage[COLS + 1];  // shown over the picture a while
static absolute_time_t statusMessageUntil;
// The file the running game was started from, "" for none (BASIC).
static char gameName[A8HOST_NAME_SIZE];

static bool hasExtension(const char *name, const char *ext) {
  size_t n = strlen(name);
  return n >= 4 && strcasecmp(name + n - 4, ext) == 0;
}

static bool isCartridge(const char *name) {
  return hasExtension(name, ".car") || hasExtension(name, ".rom");
}

static bool isMedia(const char *name) {
  return hasExtension(name, ".atr") || hasExtension(name, ".xex") ||
         hasExtension(name, ".com") || hasExtension(name, ".exe") ||
         hasExtension(name, ".cas") ||
         isCartridge(name);
}

static void freeNames(void) {
  free(names);  // the pointers and the names are one block
  names = NULL;
  fileCount = 0;
}

static int compareNames(const void *a, const void *b) {
  return strcasecmp(*(char *const *)a, *(char *const *)b);
}

// One pass over the folder: count the matching files and the bytes of their
// names, or (into != NULL) copy up to count of them there.
static void scanFolder(int *count, size_t *bytes, char **into) {
  DIR dir;
  FILINFO info;
  int found = 0;
  size_t used = 0;
  char *text = into ? (char *)(into + *count) : NULL;
  if (f_opendir(&dir, A8_FOLDER) == FR_OK) {
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0] != '\0') {
      if ((info.fattrib & (AM_DIR | AM_HID | AM_SYS)) ||
          !isMedia(info.fname)) {
        continue;
      }
      size_t len = strlen(info.fname) + 1;
      if (into != NULL) {
        if (found >= *count || used + len > *bytes) break;  // card changed
        into[found] = text + used;
        memcpy(text + used, info.fname, len);
      }
      found++;
      used += len;
    }
    f_closedir(&dir);
  }
  *count = found;
  *bytes = used;
}

// Read and sort the names. False when they do not fit in the heap.
static bool loadNames(void) {
  freeNames();
  int count = 0;
  size_t bytes = 0;
  scanFolder(&count, &bytes, NULL);
  if (count == 0) return true;
  char **block = malloc((size_t)count * sizeof(char *) + bytes);
  if (block == NULL) return false;
  scanFolder(&count, &bytes, block);
  qsort(block, (size_t)count, sizeof(char *), compareNames);
  names = block;
  fileCount = count;
  return true;
}

static void render(void) {
  static char text[ROWS][COLS + 1];
  const char *rows[ROWS];
  memset(text, 0, sizeof(text));
  const char *drive = a8media_name();
  snprintf(text[0], COLS + 1, "Atari %s%s - files in " A8_FOLDER,
           a8machine_isXe() ? "130XE" : a8machine_isXl() ? "800XL" : "800",
           a8host_isTurbo() ? " turbo" : "");
  const char *cart = a8cartstore_name();
  snprintf(text[1], COLS + 1, "D1: %.35s", drive ? drive : "empty");
  snprintf(text[2], COLS + 1, "Cartridge: %.29s", cart ? cart : "none");
  if (fileCount == 0) {
    snprintf(text[LIST_FIRST_ROW], COLS + 1,
             " No .atr, .xex, .cas or .car files in " A8_FOLDER);
  }
  for (int i = 0; i < LIST_ROWS && pageStart + i < fileCount; i++) {
    snprintf(text[LIST_FIRST_ROW + i], COLS + 1, " %.38s",
             names[pageStart + i]);
  }
  if (fileCount > LIST_ROWS) {
    snprintf(text[21], COLS + 1, " Page %d/%d (left/right)",
             pageStart / LIST_ROWS + 1,
             (fileCount + LIST_ROWS - 1) / LIST_ROWS);
  }
  // The heap at the right of the row: what is allocated now, and the most
  // sbrk has handed out so far (malloc never gives it back).
  struct mallinfo heap = mallinfo();
  char heapText[COLS + 1];
  int heapLen = snprintf(heapText, sizeof(heapText), "heap %lu/%lu",
                         (unsigned long)heap.uordblks,
                         (unsigned long)heap.arena);
  if (heapLen > 0 && heapLen < COLS) {
    size_t used = strlen(text[21]);
    memset(text[21] + used, ' ', COLS - used);
    memcpy(text[21] + COLS - heapLen, heapText, (size_t)heapLen);
    text[21][COLS] = '\0';
  }
  snprintf(text[22], COLS + 1, "%s", message);
  snprintf(text[23], COLS + 1, "RETURN boot SPACE +BASIC M model Q quit");
  snprintf(text[24], COLS + 1, "D disk E eject R reset T turbo Esc back");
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
  if (!loadNames()) {
    snprintf(message, sizeof(message), "Too many files to list.");
  }
  if (selected >= fileCount) selected = 0;
  pageStart = selected - selected % LIST_ROWS;
  render();
}

static void closeMenu(void) {
  menuOpen = false;
  freeNames();
  a8video_setText(NULL, 0, -1);
  a8input_setMenuMode(false);
  a8host_setPaused(false);
}

static void choose(int index) {
  if (fileCount == 0) return;
  if (index < 0) index = 0;
  if (index >= fileCount) index = fileCount - 1;
  selected = index;
  pageStart = selected - selected % LIST_ROWS;
}

static void bootSelected(bool withBasic) {
  if (fileCount == 0) return;
  const char *name = names[selected];
  if (isCartridge(name)) {
    // Writing a large cartridge to flash takes a few seconds.
    snprintf(message, sizeof(message), "Inserting the cartridge...");
    render();
    const char *error = a8host_insertCartridge(name);
    if (error != NULL) {
      gameName[0] = '\0';
      snprintf(message, sizeof(message), "%.38s", error);
      return;
    }
    snprintf(gameName, sizeof(gameName), "%s", name);
    closeMenu();
    return;
  }
  a8host_ejectCartridge();
  const char *error = a8media_mount(name);
  if (error != NULL) {
    snprintf(message, sizeof(message), "%.38s", error);
    return;
  }
  snprintf(gameName, sizeof(gameName), "%s", name);
  // A cassette boots itself; with BASIC, CLOAD or RUN "C:" loads it.
  if (hasExtension(name, ".cas") && !withBasic) {
    a8host_bootCassette();
  } else {
    a8host_boot(withBasic);
  }
  closeMenu();
}

// Put an ATR disk into drive 1 without restarting the Atari, for programs
// that ask for the next disk.
static void insertSelected(void) {
  if (fileCount == 0) return;
  const char *name = names[selected];
  if (!hasExtension(name, ".atr")) {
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

static void showStatus(const char *text);

// Change between 800XL and 130XE, restart the Atari, and keep the choice for
// the next start.
static void switchModel(void) {
  if (!a8host_switchModel()) {
    snprintf(message, sizeof(message), "Needs the XL OS (atarixl.rom).");
    return;
  }
  bool isXe = a8machine_isXe();
  gameName[0] = '\0';  // the restart ends the game
  settings_put_integer(aconfig_getContext(), ACONFIG_PARAM_MODEL,
                       isXe ? 130 : 800);
  // Core 1 waits in RAM while the Atari is paused: the flash is free.
  bool saved = settings_save(aconfig_getContext(), true) == 0;
  closeMenu();
  showStatus(isXe ? (saved ? "130XE, 128 KB" : "130XE (not saved)")
                  : (saved ? "800XL, 64 KB" : "800XL (not saved)"));
}

static void showStatus(const char *text) {
  snprintf(statusMessage, sizeof(statusMessage), "%.40s", text);
  statusMessageUntil = make_timeout_time_ms(STATUS_MESSAGE_MS);
  overlayShown = false;  // redraw now
}

static void writeDump(void) {
  bool ok = a8host_writeDump(DUMP_PATH);
  showStatus(ok ? "Dump saved: " DUMP_PATH : "Dump FAILED: " DUMP_PATH);
}

static void statePath(char *path, size_t size) {
  snprintf(path, size, STATE_FOLDER "/%s" STATE_EXTENSION, gameName);
}

static void saveState(void) {
  if (gameName[0] == '\0') {
    showStatus("Start a game with F10 to save it");
    return;
  }
  A8HostStateNames names;
  memset(&names, 0, sizeof(names));
  const char *drive = a8media_name();
  const char *cart = a8cartstore_name();
  snprintf(names.game, sizeof(names.game), "%s", gameName);
  snprintf(names.drive, sizeof(names.drive), "%s", drive ? drive : "");
  snprintf(names.cart, sizeof(names.cart), "%s", cart ? cart : "");
  f_mkdir(STATE_FOLDER);  // there already: FR_EXIST
  char path[sizeof(STATE_FOLDER) + A8HOST_NAME_SIZE + 8];
  statePath(path, sizeof(path));
  const char *error = a8host_saveState(path, &names);
  showStatus(error ? error : "State saved (F8 loads it)");
}

static void loadState(void) {
  if (gameName[0] == '\0') {
    showStatus("Start the game with F10 first");
    return;
  }
  char path[sizeof(STATE_FOLDER) + A8HOST_NAME_SIZE + 8];
  statePath(path, sizeof(path));
  A8HostStateNames names;
  const char *error = a8host_readStateNames(path, &names);
  if (error != NULL) {
    showStatus(error);
    return;
  }
  const char *cart = a8cartstore_name();
  if (strcmp(names.cart, cart ? cart : "") != 0) {
    showStatus("Saved with another cartridge");
    return;
  }
  // The disk the game had in drive 1 then (the second disk, say).
  const char *drive = a8media_name();
  if (names.drive[0] != '\0' &&
      (drive == NULL || strcmp(names.drive, drive) != 0)) {
    a8host_setPaused(true);
    error = a8media_mount(names.drive);
    a8host_setPaused(false);
    if (error != NULL) {
      showStatus(error);
      return;
    }
  }
  error = a8host_loadState(path);
  showStatus(error ? error : "State loaded");
}

// Rows: frame count and 6502 registers; the bytes at the PC, the slowest
// frame in us, core 1's load (its share of the time that passed, right in
// turbo too), frames per second, PORTB; ANTIC's display list, DMACTL, NMIEN, POKEY's IRQEN, the scan
// line, drive 1's sector reads and XEX segments; POKEY's sound registers.
static void updateOverlay(void) {
  bool message =
      statusMessage[0] != '\0' &&
      absolute_time_diff_us(get_absolute_time(), statusMessageUntil) > 0;
  if (!message) statusMessage[0] = '\0';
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
  uint32_t fps10 = st.lastWindowUs
                       ? (uint32_t)(A8HOST_WINDOW_FRAMES * 10000000ULL /
                                    st.lastWindowUs)
                       : 0;
  uint32_t load = st.lastWindowUs ? (uint32_t)((uint64_t)st.busyWindowUs *
                                               100 / st.lastWindowUs)
                                  : 0;
  snprintf(text[1], COLS + 1, "OP %02X%02X%02X W%05lu L%3lu%% %3lu.%luFPS PB%02X",
           st.code[0], st.code[1], st.code[2],
           (unsigned long)st.worstFrameUs, (unsigned long)load,
           (unsigned long)(fps10 / 10), (unsigned long)(fps10 % 10), st.portb);
  snprintf(text[2], COLS + 1, "DL%04X DM%02X NE%02X IE%02X Y%03u R%lu X%lu",
           st.dlist, st.dmactl, st.nmien, st.irqen, st.ypos,
           (unsigned long)a8sio_sectorReads(),
           (unsigned long)a8sio_xexSegments());
  snprintf(text[3], COLS + 1,
           "AUDF %02X %02X %02X %02X AUDC %02X %02X %02X %02X %02X",
           st.audf[0], st.audf[1], st.audf[2], st.audf[3], st.audc[0],
           st.audc[1], st.audc[2], st.audc[3], st.audctl);
  const char *rows[5] = {text[0], text[1], text[2], text[3], statusMessage};
  if (!overlayOn) {
    a8video_setOverlay(&rows[4], 1);  // just the message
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
    } else if (key->scancode == SC_F7) {
      saveState();
    } else if (key->scancode == SC_F8) {
      loadState();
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
      a8host_ejectCartridge();
      gameName[0] = '\0';
      snprintf(message, sizeof(message), "Drive empty, cartridge out at R.");
      break;
    case SC_R:
      a8host_boot(true);
      closeMenu();
      return;
    case SC_M:
      switchModel();
      if (!menuOpen) return;
      break;
    case SC_T:
      a8host_setTurbo(!a8host_isTurbo());
      closeMenu();
      showStatus(a8host_isTurbo() ? "Turbo on: double speed" : "Turbo off");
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
