# Changelog

## v1.1.0 (2026-12-26) - release

- **130XE.** M in the file menu (F10) changes between an 800XL with 64 KB
  and a 130XE with 128 KB, and restarts the Atari; the choice is kept. The
  130XE's four banks of 16 KB show at $4000-$7FFF for the CPU and, set
  apart, for ANTIC, as PORTB selects. Games that need a 130XE run now
  (Prince of Persia, the 128 KB cartridge of The Eidolon). The 800XL stays
  the default: some games take another way when they find the extra
  memory. Saved states keep their model; older states load as 800XL
  states.
- **Turbo.** T in the file menu runs the Atari at up to twice its speed,
  music included, for loading and text adventures; the ST shows every
  second frame. A game ran at 83 instead of 50 frames a second.
- **Status overlay.** The keypad key ( also shows core 1's load and the
  frames per second.
- **Setup menu.** The network lines are gone: the emulator never turns
  Wi-Fi on. The SELECT and SD card lines stay.
- **Memory.** Smaller protocol buffers and command ring, the Wi-Fi
  driver's state left out, two of the core's tables in the unused part of
  the cartridge window, and an 18 KB heap free 64 KB for the 130XE. The
  file menu shows the heap (now and peak).
- **Settings.** Saving the settings no longer fails silently when the
  heap is short. FOLDER, still the template's /test on devices set up with
  v0.1.0, is set to /atari8 once; /test is no longer created.

## v1.0.2 (2026-12-23) - release

- **The bottom border no longer closes for a frame.** About every 20 s
  the lowest lines vanished for one frame. TOS's 200 Hz clock held up the
  interrupt that opens the border, and so could a key or joystick
  movement; both now let it through. Tested on an STE.

## v1.0.1 (2026-12-23) - release

- **No flicker on an STE.** On an STE the picture flickered. To open the
  bottom border the viewer switches to 60 Hz for a moment, and on an STE
  that could last into the next line, which leaves the ST's four bitplanes
  one word apart. The switch is now shorter, and a frame in which the
  viewer comes too late keeps its bottom border closed. Tested on an ST and
  an STE.

## v1.0.0 (2026-12-16) - release

- **Version 1.0.0.** The emulator is the same as in v0.1.3, which was
  tested at length on the ST. The README describes the installation from
  the store without the Testing channel.

## v0.1.3 (2026-12-06) - release

- **The whole picture.** At 50 Hz the ST now shows all 240 lines ANTIC
  draws instead of 200: the viewer opens the ST's bottom border with MFP
  Timer B and a short switch to 60 Hz at the end of the Shifter's last
  line. Pictures with a long display list are complete again, without
  the window that followed them, and the picture shows the Atari's border
  above and below as a TV does. At 60 Hz the ST shows lines 20-219. The
  file menu and the status messages start at line 20, so they are whole
  at both rates. The viewer needs 82 KB of the ST's memory (35 KB before)
  for two screens of 248 lines; TOS's screen has no room below it.

## v0.1.2 (2026-12-04) - release

- **Saving and loading a game.** F7 saves the running game's state (the
  whole Atari: memory, CPU, ANTIC, GTIA, POKEY, PIA, the cartridge's banks)
  to `/atari8/states/<game>.a8s` on the SD card, one per game; F8 loads it,
  with the disk that was in drive 1. The state comes from the core's own
  state saving, with POKEY's random number generator added, so a game runs
  on from a loaded state exactly as it did. The host test checks that
  (`A8TEST_STATE=1`).
- **Picture window.** The ST shows 200 of the 240 lines ANTIC draws. They
  were always lines 20-219, which cut pictures with a longer display list
  (Tale of Beta Lyrae's title screen lost most of its bottom row). The
  window now follows the lines the display list fills with something other
  than the background, and stays at 20-219 for a normal picture.

## v0.1.1 (2026-12-01) - release

- **SD card folders.** The app now creates `/atari8` and `/atari8/roms`
  on the SD card after mounting it. Its default folder was still the
  template's `/test`, which it created empty instead; devices that saved
  `/test` with v0.1.0 get the new folders too.
- **Store.** The app is in the SidecarTridge store's Testing channel; its
  description links to the README's "What you need" section, and the
  README explains the installation from the store, with the manual
  installation as an alternative.
- **README.** Some cartridge conversions of disk games need a 130XE and
  stay black after the title picture.
- **CI** builds the release configuration without HTTPS only: the debug
  build does not fit in RAM next to the emulator.

## v0.1.0 (2026-11-28) - release

The first release of the Atari 800XL emulator. The RP2040 runs an Atari
800XL (PAL, 64 KB), built on the Atari 8-bit core of MCUME (pico800); the
Atari ST shows its picture, plays its sound on the YM2149 and supplies
keyboard and joystick. Disks, programs and cartridges come from the
`/atari8` folder on the SD card, the Atari's ROMs from `/atari8/roms`.

### The 800XL on the ST

- **Picture.** The Atari's 192 display lines and four above and below go
  to the ST's low resolution. Each frame keeps the background colour and
  the 15 most used colours; the others show as the nearest of them.
- **Sound.** POKEY's registers are turned into YM2149 registers once a
  frame: exact pitch for every clock and for joined channels, the three
  loudest voices, the 4-bit polynomial as a tone, the others as noise.
- **Keyboard.** Keys map by the labels of a German ST keyboard. Undo is
  BREAK, Help is HELP, F1-F3 are START, SELECT and OPTION, F4 is the
  Atari key, F5 is RESET, F6 powers the Atari off and on.
- **Joystick.** The ST's joystick port is the Atari's joystick 1.
- **The XL's memory control** (PORTB): OS, BASIC and self-test ROMs on
  and off. Without the XL OS the app runs an Atari 800 with OS-B.

### Disks, programs and cartridges

- **Drive 1** reads ATR images (single, enhanced and double density)
  through the operating system's disk calls; writes fail as on a
  write-protected disk.
- **XEX programs** load from a virtual disk, with their INIT and RUN
  addresses.
- **CAR and ROM cartridges**, standard, XEGS, MegaCart, AtariMax,
  Williams, Express, Diamond, SpartaDOS X, Phoenix, Blizzard, Turbosoft
  and SIC! types, up to 1 MB as long as their contents fit in about
  850 KB: empty and repeated banks take no room. The cartridge is written
  to flash when it is inserted; the same file is not written again.
- **F10 menu** over the Atari picture: the files sorted by name. RETURN
  boots without BASIC, SPACE with BASIC, D puts a disk into drive 1
  without a restart (for games on several disks), E empties the drive
  and takes the cartridge out at the next restart, R restarts, Q returns
  to the desktop.

### Setup menu

- `[F]irmware` before the ST has said hello since the cartridge
  restarted resets the ST and starts the Atari after its boot.

### Diagnosis

- Keypad `(` shows an overlay with the CPU, ANTIC, POKEY and drive
  state; keypad `)` writes the state and the RAM to `/atari8/a8dump.bin`.
- `[A]tari status` in the setup menu: speed, CPU state and the text
  screen.
- `tools/host/build.sh` builds the emulator for a Linux PC, to run a
  disk, program or cartridge without the hardware.

## v1.3.0 (2026-09-29) - release

A reliability release. The command path between the ST and the RP now
answers at once and survives bad input, the ST says who it is at every
boot, a release build is a release build, the memory has limits that
hold, downloads can use HTTPS, and the checks this release was verified
with ship in `tools/dev/`. Measured on an ST (TOS 1.04) and a Mega STE
(TOS 2.06).

### Before you update an app built from v1.2.x

- **Release builds print nothing.** Up to v1.2.1 `DEBUG_MODE=0` still
  compiled `_DEBUG=1`, so every release UF2 was a debug build. Build
  with `debug` to get the serial console.
- **The debug console runs at 921,600 baud** (it was 115,200). Set your
  serial terminal to match.
- **Both build types are CMake `Release` (-O3)** (they were
  `MinSizeRel`); `debug` only adds `DEBUG_MODE=1`. `RP_CMAKE_BUILD_TYPE`
  builds another CMake type, with a warning. The build type must be
  `release` or `debug`, in any case; anything else stops the build.
- **`CMD_SET_SHARED_VAR` is `$FF00`** (it was 1, the terminal's
  keystroke command). The RP answers it, and the new `CMD_ST_HELLO`
  (`$FF01`), itself, before any callback.
- **SELECT's blocking helpers are gone**: `select_coreWaitPush()`,
  `select_coreWaitPushDisable()`, `select_waitPush()` and
  `select_checkPushReset()`; the first ran a watcher on core 1. Call
  `select_poll()` wherever you call `chandler_loop()`, and register the
  actions with `select_setResetCallback()` /
  `select_setLongResetCallback()`.
- **Core 0's stack is 4 KB**, all of `SCRATCH_Y` (it was 2 KB), with a
  guard at its bottom: an overflow is a HardFault instead of silent
  damage. Keep large buffers off the stack.
- **`malloc` returns NULL** instead of panicking, and the heap stops at
  the end of RAM instead of running into the cartridge window. Check
  every allocation.
- **User firmware on a Mega STE** turns the cache off around each send
  (`megaste_cache_off` / `megaste_cache_back`): with the cache on,
  commands never reach the RP. Never step the machine down to 8 MHz.
- **Every m68k module ends with a NOP tail** after
  `include "inc/sidecart_functions.s"`: `even`, eight `nop`s and a
  `<module>_end:` label.
- **Settings**: never remove an entry from an app's defaults table; add
  new ones at the end. The loader reads as many stored entries as there
  are defaults.
- **Downloads**: an `https://` URL in the default build fails with
  `DOWNLOAD_HTTPSNOTBUILT_ERROR` instead of being fetched over plain
  HTTP. Build with `APP_DOWNLOAD_HTTPS=1` to fetch it.

### Command path (ST to RP)

- **Answers at once.** The main loop drains the ROM3 ring on every pass
  and never waits; it used to wait up to 100 ms for Wi-Fi work first.
  Measured on an ST: 25.6 ms to 2.1 ms per command with a 4-byte
  payload, 324 ms to 2.5-3 ms with 1 KB. The parser's silence window is
  50 ms and restarts on every sample, so a frame that spans two drains
  is no longer thrown away.
- **An oversize frame is dropped.** A payload size past the 2 KB buffer
  used to overwrite whatever followed it (on hardware, the Wi-Fi
  driver's state, and the RP hard-faulted). The ST gets no answer, and
  the next command is answered.
- **The ST says hello at every boot.** `main.s` sends `CMD_ST_HELLO`
  until it is answered, then publishes the machine (`_MCH` cookie,
  shared variable 0) and the TOS version (variable 1).
  `chandler_stPresent()` and `chandler_consumeStBoot()` tell the app;
  `[F]irmware` waits for the hello, and an ST reset clears what was
  typed before it.
- **The senders return `d0 = 0` with Z set** on success (since the seed
  check they returned with Z clear). What each send keeps is measured
  and documented: `send_sync` keeps d1-d6, `send_write_sync` d1-d5 and
  a4.
- **The ROM3 ring is 16 KB** (8,192 samples), sized from the largest
  send with its retries. A reader that falls a whole ring behind is
  counted (`commemul_getOverruns()`) and resynchronises; the capture is
  re-armed before its transfer count runs out, so it no longer stops
  after 2^32 samples.
- **Counters.** chandler counts commands answered, dropped, repeated and
  with a bad checksum, and times them. `tools/dev/swd.py counters` reads
  them from a running RP, on a release build too.
- The exit command is held until the ST's menu loop has seen it, and
  commands are answered meanwhile.
- The cartridge image is copied into the window exactly: the last word of
  an odd-length image was dropped, and the rest of the window held an
  earlier app's code. The window is cleared first.
- Every interrupt is masked and cleared before jumping to Booster, so an
  interrupt at the jump can no longer lock the core up.

### m68k framework

- `inc/sidecart_layout.s` holds the window's layout and the command
  channel's constants, shared by `main.s` and `userfw.s`. User firmware
  includes it with the macros and the senders, so it can name the window
  and send commands. Its code must be PC-relative.
- Mega STE: `main.s` turns only the cache off from the start of the
  cartridge until it hands over, and gives back the user's setting. On a
  Mega STE with TOS 2.06 the setup menu and the user firmware at 8 MHz,
  and the command tests at 16 MHz with and without the cache, all pass.
- From md-drives-emulator: a 68030's instruction cache is cleared after
  the senders copy their wait loop (when `COMMAND_SYNC_USE_DSKBUF` is not
  0), and `inc/tos.s` gains `Mfpint` and `Flopver`.
- `programming.md` covers user firmware, what the ST and the RP may
  assume about each other, and the rules for resident trap hooks.

### Setup menu and SELECT

- The menu fits in 40 by 24 and no longer scrolls on every refresh. It
  shows the machine and TOS the ST reported, redrawn when the ST
  publishes them.
- SELECT is watched on core 0 by `select_poll()`, which never blocks; a
  GPIO edge interrupt catches a press made while nothing polls. A short
  press restarts the RP. A press held 10 s is a factory reset: the global
  settings are erased, and Booster clears every app's settings.
- After `[F]irmware` the sentinel keeps the start command, so every ST
  boot runs the user firmware again, as an app's emulation mode would. A
  short SELECT press brings the setup menu back.

### Memory

- The heap stops at the end of RAM, before the cartridge window. With
  `PICO_MALLOC_PANIC=0` a failed allocation returns NULL.
- `PICO_HEAP_SIZE` (32 KB) is the heap the link guarantees: a build
  whose static data leaves less fails to link. Measured peak: 13.1 KB.
- The large buffers are off the stack. The deepest measured use of core
  0's stack went from 7,360 bytes (past its 2 KB and through core 1's
  stack) to 1,696.

### Downloads

- `APP_DOWNLOAD_HTTPS=1` builds HTTP and HTTPS, chosen per URL, with
  mbedTLS and larger lwIP buffers (about 31 KB of static RAM, and an 8 KB
  stack for core 0). The default builds HTTP only, as before. The
  server's certificate is not verified: there is no CA bundle and no
  wall clock.
- `download_poll()` never waits: the body is written 4 KB per call, so
  the ST's commands keep flowing during a download (10 ms each, 17 ms
  over HTTPS, none lost).
- Only a 2xx response reaches the file. Any failure deletes the
  temporary file and says why (`download_getError()`,
  `download_getHttpStatus()`). Redirects are followed, up to 5, and a
  failed hop is retried twice. New error codes are appended, so the
  existing values keep their numbers.
- A URL longer than `DOWNLOAD_URL_SIZE` is refused, never cut. Explicit
  ports work, and a query string no longer ends up in the saved name.

### SD card, settings and network

- SD: the card and SPI lookups are bounded by their own tables, and
  `fatfs-sdk` is pinned to v3.6.2, which releases its locks when a read
  fails. A pulled card now fails at once instead of hanging.
- `FF_FS_TINY` is 1 for both build types.
- The Wi-Fi password is masked in every log.
- Settings: the flash size, offset and number of defaults are checked at
  run time; the `assert()`s they replace were compiled out of every
  build.
- A static IP is validated before use; a bad one leaves DHCP running and
  says why. Wi-Fi power saving stays off after every reconnect. The
  unused scan path is gone. The global defaults match Booster v2.4.1.

### Build and CI

- The build scripts stop at the first failure and leave nothing in
  `dist/`. `RELEASE_DATE` makes two builds of one commit byte-identical.
- Every build carries a build ID (`<sha7>`, `-dirty.<diff7>`, `+https`,
  `+debug`) in flash, and `rp.elf` keeps its symbols.
- mbedTLS is compiled `-Os` whatever the build type: at -O3 every TLS
  handshake failed (`library/gcm.c`).
- CI builds release and debug, HTTP and HTTPS, on every pull request,
  with ARM GNU Toolchain 14.2 and atarist-toolkit-docker v1.2.1. It used
  to be green while every m68k build failed.

### Developer tools (`tools/dev/`)

With a Raspberry Pi Debug Probe attached:

- `console.py` captures the debug console. `flash.sh` builds
  incrementally, flashes and verifies. `swd.py` reads a running RP: the
  ST's screen, the terminal, the shared variables, the heap, the
  counters, the commands in the capture ring, the last crash. On debug
  builds it also types keys and drives the firmware through a mailbox.
- Harnesses with PASS/FAIL and a JSON report: `tools_harness.py` (the
  tools), `st_harness.py` (the command path from the ST's side, with
  `--mste` for a Mega STE's speed and cache), `select_harness.py`,
  `download_harness.py` and `power_cycles.py`.
- `measure_builds.sh` and `stackdepth.py` report flash, RAM, heap and
  worst-case stack depth.

---

## v1.2.1 (2026-05-20) - release

### Sync ack: no false positives on missing hardware

The m68k `send_sync` / `send_sync_write` waiters previously ack'd a
command as soon as `RANDOM_TOKEN == d2` (the token the m68k sent).
That condition also holds when the cartridge is unplugged or the
microfirmware is not running, because the bus returns the same
open-bus / uninitialised value at both `RANDOM_TOKEN_ADDR` and
`RANDOM_TOKEN_SEED_ADDR` — apps would proceed as if the device had
replied.

The waiter now additionally requires `RANDOM_TOKEN_SEED_ADDR` to have
moved away from the value the m68k loaded at request time. The RP
side already writes a strictly-incrementing `incrementalCmdCount` to
the seed slot on every response, so a real reply always advances the
seed; absent hardware leaves it equal to `d2` and the loop runs to
timeout instead.

RP-side `chandler.c` gains a comment documenting the
SEED-must-advance invariant that the m68k waiter depends on.

Thanks to @neilrackett (PR #5) for the fix.

---

## v1.2.0 (2026-04-28) - release

### Shared 64 KB region rearranged

Single source-of-truth layout for the region mirrored at m68k
`$FA0000` / RP `0x20030000`. Cartridge code lives in the first 8 KB,
metadata block sits just above it, and the framebuffer moves to the
top so app data fills one contiguous 48 KB arena.

| m68k addr | Region                                       |
| --------- | -------------------------------------------- |
| `$FA0000` | CARTRIDGE (max 8 KB, build.sh-enforced)      |
| `$FA2000` | sentinel + random token + 60 shared vars     |
| `$FA2100` | TRANSTABLE (512 B high-res mask table)       |
| `$FA2300` | APP_FREE (~48 KB)                            |
| `$FAE0C0` | FRAMEBUFFER (8000 B)                         |

Reference offsets via the constants in `rp/src/include/chandler.h`
and `target/atarist/src/main.s`. Apps that hard-coded the old
addresses (`$FA8000` framebuffer, `$FAF000` random token) must
migrate.

### User firmware module

New per-module split via `target/atarist/src/userfw.ld`:
2 KB for `main.s` + 6 KB for the new `userfw.s` (entry at
`USERFW = $FA0800`). Pattern mirrors md-drives-emulator's
`gemdrive.ld`.

Launch path: RP terminal menu `[F]irmware` → `CMD_START = 4` on the
cartridge sentinel → `rom_function: jmp USERFW`. Default `userfw.s`
is a Cconws demo that clears the screen and prints
`Example firmware load...`.

---

## v1.1.0 (2026-04-27) - release

Architectural port of the framework improvements introduced in
md-drives-emulator. Apps derived from previous versions of this template
will need to migrate (see "Breaking changes" below).

### Memory layout
- RAM grown from 128 KB to 192 KB.
- ROM_IN_RAM reduced from 128 KB @ `0x20020000` to 64 KB @ `0x20030000`.
- Result: 64 KB of additional general-purpose RAM available to apps.

### ROM4 read engine (cartridge data path)
- Single-bank 64 KB ROM (ROM_BANKS 2 → 1). ROM3 is no longer a data
  bank; it is now used exclusively as the command channel.
- PIO program rewritten: waits directly on `ROM4_GPIO`, captures 16
  bits of address, two-channel chained DMA serves reads with no CPU
  or IRQ involvement.
- `ROMEMUL_BUS_BITS` 17 → 16; `FLASH_ROM3_LOAD_OFFSET` removed.

### ROM3 command channel — new (`commemul`)
- Dedicated PIO state machine on `ROM3_GPIO` captures every ROM3
  access into a 32 KB ring buffer via DMA in ring mode (no IRQ).
- `commemul_poll(callback)` drains the ring lock-free using
  `dma_hw->ch[ch].transfer_count` to derive the producer index.

### Command dispatcher — new (`chandler`)
- Polled command parser/dispatcher. `chandler_loop()` calls
  `commemul_poll`, parses via `tprotocol_parse`, and dispatches each
  command to a registered callback list.
- Apps register handlers with `chandler_addCB(callback)`.
- Replaces the previous `DMA_IRQ_1`-driven snoop in `term.c`.

### Terminal
- Removed `term_dma_irq_handler_lookup`. Terminal commands are now
  delivered through `term_command_cb`, which is registered with
  `chandler_addCB` during emulation startup.

### Orchestration (emul.c)
- Boot now calls
  `init_romemul(false); commemul_init(); chandler_init();
  chandler_addCB(term_command_cb);`.
- Main loop drains commands via `chandler_loop()` before `term_loop()`.
- WiFi polling callback drains both, so commands sent during the
  multi-second WiFi connect window are not dropped.

### m68k framework fixes
- `inc/tos.s`: fix `endmv` → `endm` typo in the `pchar2` macro.
- `inc/sidecart_functions.s`: rename transient `d0` → `d4` in the
  `_write_to_sidecart_*` loops. `d0` is the sync command reply
  register; reusing it mid-write clobbered the reply slot for any
  app that issued payload writes.
- New `COMMAND_WRITE_TIMEOUT` (defaults to `COMMAND_TIMEOUT`) used by
  `_start_sync_write_code_in_stack`, so apps can extend the write
  timeout for large payloads without affecting read-command timing.

### Breaking changes for downstream apps
- `init_romemul(IRQInterceptionCallback, IRQInterceptionCallback,
  bool)` → `init_romemul(bool)`.
- Removed: `dma_setResponseCB`, `romemul_getLookupDataRomDmaChannel`,
  `dma_irqHandlerLookup`, `dma_irqHandlerAddress`, the
  `IRQInterceptionCallback` typedef.
- `tprotocol`: `TransmissionProtocol.payload` is now `uint16_t[/2]`
  (was `unsigned char[]`). Static parser state is now extern; the
  template provides `tprotocol.c` defining the externs.
- `term.h`: `ADDRESS_HIGH_BIT` and the `ROM3_GPIO` define removed.

### Build
- Added `chandler.c`, `commemul.c` to `rp/src/CMakeLists.txt` sources.
- Added `pico_generate_pio_header` for `commemul.pio`.

---

## v0.0.3 (2025-07-01) - release
- First version

---
