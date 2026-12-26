# Atari 800XL Emulator for the SidecarTridge Multi-device

Play Atari 8-bit games on your Atari ST. This microfirmware app turns the
[SidecarTridge Multi-device](https://docs.sidecartridge.com/sidecartridge-multidevice/)
into an Atari 800XL: the cartridge's RP2040 runs the 800XL (or, switched
in the file menu, a 130XE with 128 KB), and the Atari
ST shows its picture, plays its sound on the YM2149 and lends it keyboard
and joystick. Disks, programs and cartridges come from the cartridge's SD
card.

The project is young (see [CHANGELOG.md](CHANGELOG.md)). Many games run,
but not all; the [limits](#what-does-not-work-yet) below say why.

## What you need

- A SidecarTridge Multi-device with the Booster firmware and an SD card.
- An Atari ST, STE, Mega ST or Mega STE with a **colour monitor**. The
  Atari picture uses the ST's low resolution (320 pixels, 16 colours). The
  app uses only what a plain ST has, so no STE features are needed.
  At 50 Hz the ST shows all 240 lines of the Atari picture: the app opens
  the ST's bottom border for the 40 lines below its usual 200. The
  picture therefore reaches lower than the desktop does; if it sits too
  low, adjust the monitor's vertical position. At 60 Hz the ST shows the
  middle 200 lines.
- A joystick in the ST's joystick port (port 1, not the mouse port).
- The **Atari ROMs**: the 800XL operating system (16 KB, `atarixl.rom`)
  and, if you want BASIC, Atari BASIC (8 KB, `ataribas.rom`). They are
  Atari's and not part of this app. Take them from your own machine or
  from an installation of an Atari emulator. The XL OS revision 2 and
  BASIC revision C are the ones tested. Without the XL OS, the Atari 800
  OS-B (10 KB, `atariosb.rom`) runs an Atari 800 with 48 KB instead.

## Installation

The app is in the
[SidecarTridge Microfirmware Store](https://md-store.sidecartridge.com/#atari-st/13a10429-2939-457a-a284-c996cfc519c5).
To install it from the Booster:

1. Open the Booster's web page and go to **Apps**. Find **Atari 800XL
   Emulator** and click **Download**.
2. Copy the ROM files to the folder `/atari8/roms` of the SD card.
   These names work too: `xlos.rom`, `os-xl.rom` (OS), `basic.rom`,
   `basicc.rom` (BASIC), `osb.rom`, `os-b.rom` (OS-B). The app creates
   `/atari8` and `/atari8/roms` at its first start if they are missing,
   so you can also launch it once and then copy the ROMs.
3. Launch **Atari 800XL Emulator** from the Booster.

### Installing by hand

1. Download the release from
   [GitHub](https://github.com/volkerm25/sidecart_800xl_emu/releases):
   `13a10429-2939-457a-a284-c996cfc519c5-<version>.uf2`
   and `13a10429-2939-457a-a284-c996cfc519c5.json`.
2. Copy both to the `/apps` folder of the SD card. Name the `.uf2` file
   without the version: `13a10429-2939-457a-a284-c996cfc519c5.uf2`.
3. Create the folder `/atari8/roms` and copy the ROM files into it,
   as in step 2 above.
4. Put the SD card back, open the Booster (its web page or its menu on the
   ST) and launch **Atari 800XL Emulator**.

At its first start the app copies the ROMs to the cartridge's flash. After
that the Atari runs even without them on the card.

## The SD card

```
/apps/                      the app (see Installation)
/atari8/                    disks, programs and cartridges
/atari8/Some Game.atr
/atari8/Another Game.xex
/atari8/A Tape.cas
/atari8/A Cartridge.car
/atari8/roms/atarixl.rom    the Atari ROMs
/atari8/roms/ataribas.rom
/atari8/states/             saved games (F7), made by the app
```

- **Disks:** ATR images in single, enhanced and double density. They are
  read only: a program that writes to its disk gets the answer of a
  write-protected disk.
- **Programs:** XEX files (also `.com` and `.exe`), loaded as from a
  DOS disk.
- **Cassettes:** CAS images. **Return** boots the tape (START held at
  power-on, the key at the beep pressed for you); **Space** starts BASIC,
  where `CLOAD` or `RUN "C:"` loads a BASIC program from it. The records
  come at once instead of at 600 baud. Tapes with their own loader, which
  reads the cassette without the operating system (records of other
  lengths, turbo formats), do not load.
- **Cartridges:** CAR files of these types (the numbers of the CAR
  header): 1 and 2 (standard 8 and 16 KB), 8 and 22 (Williams), 9
  (Express), 10 (Diamond), 11 (SpartaDOS X 64 KB), 12-14 and 23-25
  (XEGS), 26-32 (MegaCart), 33-38 (switchable XEGS), 39 (Phoenix), 40
  (Blizzard), 41 and 42 (AtariMax 128 KB and 1 MB), 50 and 51
  (Turbosoft), 54-56 (SIC!). ROM files without a header must be 8 or
  16 KB. Cartridges up to 1 MB load if their contents fit in about
  850 KB: empty and repeated banks take no room, and most 1 MB
  cartridges are largely empty. The menu says how much is free when one
  is too large.

## Using it

### The setup menu

When the ST boots with the cartridge, it shows the app's setup menu:

| Key | |
|---|---|
| **F** | Start the Atari on the ST |
| **A** | Atari status (speed, CPU, drive) |
| **S** | Settings |
| **E** | Leave to the GEM desktop |
| **X** | Back to the Booster |

The line `Atari ROMs` says which ROMs were found ("XL/XE, BASIC") or what
is missing. A short press on the cartridge's SELECT button restarts the
app, for instance after you have copied files to the card.

### Playing

Press **F**: the 800XL starts on the ST with BASIC's `READY`. Press
**F10** for the file menu, which lists the disks, programs and cartridges
in `/atari8` by name:

| Key | |
|---|---|
| Cursor up / down | Choose |
| Cursor left / right | Page |
| **Return** | Boot the disk or program without BASIC (what games want) |
| **Space** | Boot it with BASIC |
| **Return** or **Space** on a cartridge | Insert the cartridge and restart |
| **D** | Put a disk into drive 1 without a restart (the next disk of a game) |
| **E** | Empty drive 1, and take the cartridge out at the next restart |
| **R** | Restart the Atari (with BASIC) |
| **M** | Change between 800XL (64 KB) and 130XE (128 KB) and restart the Atari; the choice is kept |
| **T** | Turbo on or off: the Atari runs up to twice as fast, music too (for loading and text adventures); the ST shows every second frame |
| **Q** | Leave the Atari and return to the desktop |
| **F10** or **Esc** | Close the menu |

The Atari pauses while the menu is open. Booting a disk or program takes
the cartridge out; a cartridge keeps the disk in drive 1. Inserting a
cartridge takes a few seconds the first time (it is written to flash); the
same file is quick after that.

### Keyboard

Keys map to the Atari by the labels of a German ST keyboard: the ST's
`Shift`+`8` types `(`, as printed on the key. The Atari keys the ST lacks:

| ST | Atari |
|---|---|
| Ü, Ö, Ä | `@` (Shift: `\`), `[`, `]` |
| Undo | BREAK |
| Help | HELP |
| CapsLock | CAPS |
| Insert, Delete, Clr/Home | INSERT, DELETE, CLEAR |
| F1, F2, F3 | START, SELECT, OPTION |
| F4 | the Atari key (inverse video) |
| F5 | RESET |
| F6 | power off and on; hold F3 with it to start the XL without BASIC |
| F7 | save the game's state |
| F8 | load the saved state |
| F10 | the file menu |

### Saving and loading a game

**F7** saves the state of the running game: the whole Atari, memory and
chips, as it is at that moment. **F8** puts it back, and the game goes on
from there, for instance before a difficult part. Each game has one saved
state, a file in `/atari8/states` named after the game's file; the next F7
replaces it. It survives switching off.

A game counts as running once it was started from the file menu (F10).
F8 puts back the disk that was in drive 1 when the state was saved (the
second disk of a game, say); a state saved with a cartridge loads only
while that cartridge is inserted. A message at the top of the picture says
what happened.

### Joystick

The ST's joystick is the Atari's joystick 1. A mouse click also counts as
fire.

## What does not work yet

- **Custom disk loaders.** Drive 1 answers the operating system's disk
  calls. Programs that talk to the drive through POKEY's serial port
  themselves do not load.
- **Saving.** Disks are read only, so games cannot store high scores or
  save games on disk.
- **The picture** has 16 colours at a time (the ST's limit) instead of up
  to 128: each frame keeps the background and the 15 most used colours,
  and the others show as the nearest of them. Colour changes in the
  middle of the screen (display list interrupts) can make that visible.
- **The sound** is POKEY played on the YM2149: three of the four voices
  (the loudest), with tones and noise, but no high-pass filters, no
  sampled sound (speech, digitised drums) and no key click.
- Player graphics that a program keeps in ROM show as the RAM under it.
- PAL only.

## When something goes wrong

- **"Atari ROMs: no OS …" or "bad …"** in the setup menu: check the folder
  `/atari8/roms` and the file sizes (16 KB, 8 KB), then press SELECT.
- **A game hangs:** press the keypad key **`)`**. The app writes the
  Atari's state to `/atari8/a8dump.bin`; attach that file and the game's
  name to a bug report. The keypad key **`(`** shows a status overlay; its second row
  has the slowest frame (W, in µs), the load (L) and the frames per second.

## For developers

The app is built on the
[SidecarTridge microfirmware template](https://docs.sidecartridge.com/sidecartridge-multidevice/programming/).
`make release` builds the release (`dist/`), `make deploy` a release build
with the development UUID for a Booster in development mode.
`tools/host/build.sh` builds the same emulator core for a Linux PC
(`tools/host/a8test-xl`), to run a disk, program or cartridge without
the hardware. [AGENTS.md](AGENTS.md) describes the build host,
[programming.md](programming.md) the memory shared between the ST and the
cartridge, and [docs/ARCHITEKTUR.md](docs/ARCHITEKTUR.md) (German) the
emulator's design and what was measured on the hardware.

## Credits and licence

The Atari emulation is the pico800 core of
[MCUME](https://github.com/Jean-MarcHarvengt/MCUME) by Jean-Marc Harvengt,
derived from [Atari800](https://atari800.github.io/); it is included
unchanged as a submodule, with one fix applied at build time. The
cartridge banking follows Atari800. The firmware framework is
SidecarTridge's microfirmware template.

The source code is licensed under the GNU General Public License v3.0;
see [LICENSE](LICENSE). Atari's ROMs are not included.
