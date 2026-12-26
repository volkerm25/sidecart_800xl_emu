# Atari 800XL / 130XE auf dem SidecarTridge Multi-device – Architektur

Ursprünglich die Übergabe aus `sidecart_c64_emu` (C64-Emulator, v0.4.0, Stand 2026-11-27).
Abschnitt 0 hält den aktuellen Stand fest; die Abschnitte 1–8 sind die Ausgangslage.

## 0. Stand

### Phase 0 (2026-11-27)

Umgesetzt:
- Repo aus `md-microfirmware-template` (v1.3.0, derselbe Stand wie beim C64), Remote
  `template`; das C64-Repo als Remote `c64`. MCUME als flaches Submodul
  `third_party/MCUME` (Commit `27f6b90`, wie beim C64). Eigene App-UUID
  `13a10429-2939-457a-a284-c996cfc519c5` (Makefile `APP_UUID`).
- **Entscheidung: Weg 1, pico800 erweitern.** Gebaut werden nur `cpu.c`, `antic.c`,
  `gtia.c`, `pokey.c`. Die Speicherkarte steckt in MCUMEs Glue `atari800.c`, nicht im Kern
  (wegen `PAGED_MEM` geht jeder CPU- und ANTIC-Zugriff über `Atari_GetByte/PutByte`). Sie
  wird durch `rp/src/a8/a8machine.c` ersetzt – ohne Patch am Kern:
  - 64 KB RAM, Seitentabellen (256 Zeiger für Lesen und Schreiben, `NULL` = I/O,
    Schreiben auf ROM in eine Senke).
  - Die Größe des OS-ROMs wählt den Rechner: 16 KB → 800XL, 10 KB (bzw. 12 KB) → 800 mit
    OS-B (48 KB RAM, `$C000–$CFFF` unbelegt).
  - **XL-Banking schon jetzt** (Phase 3 vorgezogen, weil billig): PORTB Bit 0 OS-ROM,
    Bit 1 BASIC, Bit 7 Self-Test bei `$5000`; Eingänge lesen über die Pull-ups als 1.
  - PIA komplett eigen: **Fehler in pico800 `pia.c`** – `PIA_PutByte` maskiert die
    Registernummer mit `0xff03` statt `0x03`, PACTL/PBCTL werden nie geschrieben.
  - `TRIG3` = 0 auf dem XL (keine Cartridge).
  - `POKEYSND_Update(addr, val, chip, gain)` wird bei jedem POKEY-Audio-Schreibzugriff
    gerufen – dort setzt die YM-Übersetzung (Phase 5) an. `pokeysnd.c` wird nicht gebaut.
  - `a8core.h` (per `-include`) liefert Prototypen, die der Kern implizit verwendet
    (GCC 14 bricht sonst ab).
- `a8roms.c`: OS und BASIC von `/atari8/roms` in Flash (`A8ROMS_FLASH`, 28 KB ab
  `0x10119000`: OS als 16 KB ab `$C000`, BASIC, Deskriptor). Namen: `atarixl.rom`,
  `atariosb.rom`, `ataribas.rom` (plus übliche Alternativen, siehe `a8roms.c`).
  `A8_ROMS_IN_RAM=1` legt sie zum Vergleich ins RAM.
- `a8host.c`: core 1 rechnet Frames im PAL-Takt (20.056 µs), misst Last und schlechtesten
  Frame. Setup-Menü `A` zeigt fps, Last, CPU-Zustand, PORTB und den Textbildschirm (SAVMSC).
  Noch kein Bild, Ton oder Eingabe zum/vom ST.
- WLAN aus (`A8_NO_WIFI`), lwIP-Puffer minimal; core 1 wird vor jedem Flash-Schreiben
  gestoppt (Settings speichern/löschen, Werksreset, Sprung in den Booster).
- Host-Test `tools/host/` baut denselben Kern mit `a8machine.c` für den PC (ROMs dafür nur
  aus MCUMEs Arrays, nie in der Firmware).

Gemessen:
- **Host-Test (PC):** 800 mit OS-B bootet ins Memo Pad, 800XL ohne BASIC in den Self-Test
  (Bild korrekt). Beim Memo Pad ist die erste Textzeile oben angeschnitten – gegen
  Atari800 prüfen.
- **Belegung (Release-Build, 250 MHz):** `.data` + `.bss` 146 KB (davon 64 KB Atari-RAM),
  mit 32 KB Heap 175 KB von 192 KB → ~17 KB Reserve. `.data` endet bei `0x20002F90`
  (Klippe `0x20004000`). Flash 237 KB. `CPU_GO` (12 KB) und die Kerntabellen liegen im
  Flash (XIP).
- **Auf dem Gerät (250 MHz / 1,15 V, ROMs im Flash, kein Bild/Ton zum ST):**
  **49,8 fps, Last 49 %, schlechtester Frame 53 %** (C64 zum Vergleich: ~75 % mit Bild
  und Ton). Echtzeit ist damit ohne Optimierung erreicht.
- **ROMs im RAM** (`A8_ROMS_IN_RAM=1`, Heap dafür 24 KB, nur 920 Byte RAM frei):
  49,8 fps, Last 49 %, schlechtester Frame 60 % – kein Gewinn, der XIP-Cache fängt die
  OS-Zugriffe ab (der Höchstwert hängt davon ab, was seit dem Start lief).
  **Entscheidung: ROMs bleiben im Flash**, die 24 KB RAM bleiben frei.

Phase 0 abgeschlossen. Nächster Schritt: Phase 1 (Bild). Reserve für später, falls die
Last mit Bild und Ton zu hoch wird: `CPU_GO`/ANTIC-Renderer ins RAM, `Atari_GetByte` inline
(Patch an `memory.h`).

### Phase 1 – Bild (2026-11-27)

Umgesetzt:
- `a8window.h`: Layout des Cartridge-Fensters, identisch mit dem C64 (Bild, Frame-Nummer,
  Palette, Stempel, YM-Register, Quit-Zähler, Boot-ID) – der Viewer `userfw.s` kommt
  daher fast unverändert aus dem C64-Projekt.
- `a8video.c`: Zeilen 20–219 von ANTICs 240 gehen über 8 Slots und den Inter-Core-FIFO an
  core 0 und werden dort (FIFO-Interrupt) zu ST-Bitplanes mit Zeilenstempeln.
  **Farbreduktion:** jede Atari-Farbe hat eine nächste ST-Farbe (3 Bit/Kanal); pro Frame
  wird gezählt, am Frame-Ende die Palette für den nächsten gewählt: ST-Farbe 0 (auch der
  ST-Rand) = COLBK, die übrigen 15 = die häufigsten Farben. Farben, die im Satz bleiben,
  behalten ihren Index (stabile Zeilen bleiben ungestempelt); fehlende Farben nehmen die
  nächste vorhandene. Die mit einem Frame veröffentlichte Palette ist die, mit der seine
  Zeilen umgerechnet wurden.
- `a8input.c`: minimal – Joystick, F1/F2/F3 = START/SELECT/OPTION, F10 = zurück zum
  Desktop. YM-Register im Fenster stumm.

Gemessen (Gerät): BASIC-Bildschirm „READY“ korrekt, Farben gut; F10 führt zum Desktop.
**49,8 fps, Last 51 %, schlechtester Frame 52 %** (Übergabe der Zeilen kostet core 1 ~2 %).
RAM: noch 11,5 KB frei. **Achtung:** `.data` endet bei `0x20003D90`, nur 624 Byte unter
der Klippe `0x20004000` – die `__not_in_flash_func`-Funktionen liegen in `.data`. Weitere
RAM-Funktionen nur nach Blick in die Map.

Offen: Konsolentasten noch nicht geprüft (im BASIC-Editor ohne Wirkung; Self-Test erst
mit Tastatur über `BYE`). Farbreduktion bei vielen Farben/DLIs noch nicht gesehen.

### Phase 2 – Tastatur (2026-11-28)

Umgesetzt (`a8input.c`):
- **Abbildung nach Zeichen, nicht nach Position:** jede Taste liefert den Atari-Code des
  Zeichens, das auf der deutschen ST-Tastatur steht, ohne und mit SHIFT (POKEYs KBCODE
  trägt SHIFT/CTRL selbst: ST-SHIFT+7 → Atari `/`, SHIFT+8 → `(`). Mit CTRL geht der
  ungeshiftete Code mit CTRL-Bit (Grafikzeichen, CTRL+Pfeile wie am Atari). Ü/Ö/Ä →
  `@` (SHIFT `\`), `[`, `]`. Der Atari liest eine Taste: die zuletzt gedrückte zählt.
  SKSTAT-SHIFT folgt den ST-SHIFT-Tasten.
- Sondertasten: Undo = BREAK, Help = HELP, CapsLock = CAPS, F4 = Atari-/Inverse-Taste,
  Cursor, Insert/Delete/Clr-Home, F1–F3 = START/SELECT/OPTION, **F5 = RESET**
  (XL: PIA, ANTIC, CPU zurück, RAM bleibt; 800: RESET-NMI), **F6 = Kaltstart** (mit F3
  gehalten startet der XL ohne BASIC – `a8machine_input` bleibt über den Reset erhalten),
  F10 = zurück zum Desktop.
- Der Befehls-Callback läuft aus dem Flash (sonst wächst `.data` durch Inlining);
  `.data` endet bei `0x20003CF0` (784 Byte unter der Klippe).

Gemessen (Gerät): alle Tasten funktionieren, BASIC-Programme lassen sich eingeben und
laufen, Konsolentasten, RESET und Kaltstart wirken.

### Phase 4 – Dateien (2026-11-28)

Umgesetzt (`a8sio.c`, `a8media.c`, `a8menu.c`):
- **SIO-Trap:** SIOV `$E459` im OS wird zu `D2 00 60` (ESC $00, RTS); `cpu.c` wird beim Bau
  gepatcht (`patch_mcume.cmake`), damit `ESC_Run` `a8esc_run` aufruft. D1 liest Sektoren
  aus einer ATR-Datei (Status, Lesen; Schreiben/Format → 144 schreibgeschützt).
- **Prüfsumme:** Das XL-OS prüft beim Einschalten die Summe über `$E000–$FFF7` +
  `$FFFA–$FFFF` (Wort bei `$FFF8`) und geht bei Abweichung in den Self-Test. Nach dem
  Patch wird sie korrigiert (nur wenn sie vorher stimmte).
- **XEX:** virtuelle Diskette mit einem Bootsektor bei `$0100` (DOSVEC → Lader → `ESC $40`
  je Segment, dann INITAD/RUNAD).
- **Dateizugriff:** Core 1 bittet Core 0 per Handshake (`a8media_read`, `a8media_poll`),
  weil FatFs nur auf Core 0 läuft.
- **Menü:** F10 (Atari pausiert), Liste aus `/atari8`; Return bootet ohne BASIC (OPTION
  100 Frames gehalten), Space mit BASIC, E auswerfen, R Neustart, Q zum Desktop.

Gemessen (Gerät): `test.xex`/`test.atr` laufen, Gremlins und Midway laufen. Guild of
Thieves bootet und fragt nach Disk 2; mit D (ATR in D1 einlegen ohne Neustart) läuft es weiter.

### Phase 5 – Ton (2026-11-28)

Umgesetzt (`a8sound.c`): einmal pro Atari-Frame werden POKEYs `AUDF`/`AUDC`/`AUDCTL`
gelesen (pico800 baut ohne `SOUND`, `POKEYSND_Update` ist dort ein leeres Makro) und als
YM2149-Register 0–11 ins Fenster geschrieben; der ST schreibt sie bei jedem VBL.
- Teiler d: (AUDF+1)·28 bei 64 kHz, ·114 bei 15 kHz, AUDF+4 bei 1,79 MHz; 16-Bit-Paare
  AUDF(lo)+256·AUDF(hi), +7 bei 1,79 MHz. YM-Periode = d·250000/1773447 (16.16-Faktor 9239).
- Verzerrung: Bit 5 → Ton; `$C0` (4-Bit-Poly) → Ton 7,5× tiefer; `$80` → Rauschen
  (Periode/2); `$00`/`$40` → langsameres Rauschen. Volume-only (Samples) und Hochpass
  fehlen; der XL-Tastenklick (GTIA CONSOL) auch.
- Die drei lautesten Kanäle spielen und behalten ihren YM-Kanal; Lautstärke linear →
  YM logarithmisch (15 + 2·log2(v/15)). Bei Pause (Menü, Dump) Stille.

Diagnose wie beim C64: Keypad `(` Overlay (CPU, ANTIC, POKEY, D1) über dem laufenden Bild
(`a8video_setOverlay`, Bildpalette bleibt), Keypad `)` Dump nach `/atari8/a8dump.bin`
(256 Byte Kopf, dann 64 KB RAM).

Gemessen (Gerät): `sound.xex`-Akkord, Gremlins, Midway und BASIC-`SOUND` klingen gut;
49,8 fps, 47 % Last. `.data` endet bei `0x20003C40`.

### Phase 6 – Module (2026-11-28)

Umgesetzt (`a8cart.c` Banking, `a8cartstore.c` Flash):
- CAR (Typ aus dem Header) und ROM ohne Header (8/16 KB). Typen wie Atari800: 1, 2, 8, 9,
  10, 11, 12–14, 22–25, 26–32, 33–38, 39–42, 50, 51, 54–56.
- Das ROM liegt in 8-KB-Slots im Flash hinter dem Code (`__a8cart_data_start` bis zum
  Deskriptorsektor `0x10118000`, derzeit 856 KB). Leere Bänke zeigen auf den gelöschten
  Slot 0, gleiche Bänke teilen sich einen Slot; die Slot-Tabelle steht im Deskriptor. So
  passen die (meist halb leeren) 1-MB-Module: gemessen 136–392 KB belegt. Gleiches Modul
  (Name, Größe, Datum, Lage) wird nicht neu geschrieben. Core 1 wird dafür angehalten und
  neu gestartet (Kaltstart mit Modul), RAM des Atari dient als Puffer.
- `$D5xx` geht an `a8cart_read/write`; `mapCartArea()` blendet `$8000`/`$A000` über RAM
  und BASIC; XL: TRIG3 = Modul bei `$A000` sichtbar.
- Menü: Return/Space auf Modul = einstecken + Kaltstart (D1 bleibt); Diskboot nimmt das
  Modul heraus; E leert D1 und nimmt das Modul beim nächsten R heraus.

**Fehler gefunden:** ANTICs Player/Missile-DMA (`pmg_dma`) liest `memory + PMBASE` direkt,
nicht über `Atari_GetByte`. `memory` war 0 → auf dem RP2040 Lesen ab `0x00000000`
(falsche PM-Grafik oder Busfehler, Core 1 hängt). Jetzt `memory = a8machine_ram`
(PM-Daten im ROM zeigen das RAM darunter). Gefunden mit dem Host-Test unter
AddressSanitizer.

**SIO-Trap umgebaut:** Programme, die das OS ins RAM kopieren und den `JMP` bei SIOV auf eine
eigene SIO umbiegen (Ultima II–IV als AtariMax-1-MB-Module laden so aus ihren Bänken), landeten
im Trap. Jetzt bleibt SIOV ein `JMP`; `a8sio_patchOs` setzt ESCRTS `$00` an dessen Ziel
(XL: `$C933`) und korrigiert beide XL-Prüfsummen (`$C000` über `$C002–$DFFF`, `$FFF8` über
`$E000–$FFFF` ohne `$FFF8/9`). ROM-Deskriptor „A8R2“, damit alte Flash-Kopien neu entstehen.

Außerdem: Dateiliste im Menü alphabetisch (Namen beim Öffnen in einen Heap-Block, beim
Schließen frei). Setup-Menü wieder so lang wie im Template (24 Zeilen; eine Zeile mit allen
40 Spalten belegt zwei, weil der Cursor umbricht): sonst rollt es, und
`term_refreshMenuLiveInfo` schreibt die SELECT-/SD-Zeile an die alte Stelle. `[F]irmware`
ohne Hello setzt den ST zurück (RESET, 500 ms halten, NOP) und startet nach dessen
Veröffentlichung von Maschine/TOS (innerhalb 15 s).

Gemessen (Gerät): `test.car`, Bellum (AtariMax 128), Ultima II–IV, Hawkquest, Drelbs, Caverns of
Callisto (AtariMax 1 MB), Wonderboy (MegaCart 1 MB) laufen; 49,8 fps, 56 % Last bei Bellum.

### Ganzes Bild: 240 Zeilen mit unterem ST-Rand (2026-12-06)

Der ST zeigt bei 50 Hz alle 240 Zeilen, die ANTIC liefert; das Fenster mit 200 Zeilen, das der
Display-Liste folgte (`a8lines.c`), ist entfallen.
- **Unterer Rand:** MFP Timer B (Event-Count, zählt die vom Shifter angezeigten Zeilen) löst am
  Ende von Zeile 198 aus, scharf gemacht im VBL-Queue-Eintrag. Der Handler (IPL 7) wartet, bis
  das Low-Byte des Videozählers (`$FFFF8209`) 0 ist: die Bildschirme liegen auf 256-Byte-Grenzen,
  Zeile 199 endet bei `$7D00`, und ab dem Ende von Zeile 198 ist das das erste Mal. Dann 60 Hz,
  22 NOPs, 50 Hz (bis v1.0.0 26 NOPs, siehe unten).
- **STE (v1.0.1):** Die 60 Hz müssen vor dem Beginn der nächsten Zeile vorbei sein, bei 60 Hz
  etwa Takt 52, beim STE schon Takt 36. Mit 26 NOPs endeten sie nach der Rechnung bei Takt
  20–40 der nächsten Zeile; der Shifter holt diese Zeile dann 2 Byte länger, die Bitplanes
  verrutschen um ein Wort, auf dem STE flackerte das Bild. Mit 22 NOPs ist es Takt 4–24.
  Findet der Handler das Low-Byte schon beim ersten Lesen 0, hat ihn ein anderer Interrupt
  aufgehalten, und der Rand bleibt in diesem Bild zu. Auf ST und STE geprüft.
- **Timer C (v1.0.2):** Das geschah etwa alle 19 s: Der Timer-C-Handler von TOS (200 Hz, jeder
  vierte Tick lang: GEM-Timer, Sound, Tastenwiederholung) läuft auf IPL 6 und hält Timer B auf;
  bei 50,05 Hz gegen 50 Hz traf dieser Tick so oft Zeile 199, und der untere Rand fehlte ein
  Bild lang. Solange der Viewer Timer B hat, senkt eine Weiterleitung am Timer-C-Vektor auf
  IPL 5, ebenso der Tastatur-Handler. Timer B steht in der Rangfolge des MFP über beiden.
- **Gemessen** (ST, NEC-LCD, Testmuster): 245 Zeilen sichtbar. Der Shifter prüft das Bildende um
  Takt ~500 der Zeile: mit 12 NOPs blieb der Rand in vielen Frames bzw. ganz zu, mit 26 in
  keinem. Ein aus dem Basisregister im VBL berechnetes Zielwort für den Zähler verpasste
  gelegentlich Frames (die Hauptschleife setzt den nächsten Bildschirm, bevor der Shifter
  nachlädt); das Low-Byte braucht das Basisregister nicht.
- **Fenster** 240 × 160 Byte + 480 Byte Stempel, endet bei `$FABB12`. Der Viewer hat zwei eigene
  Bildschirme mit je 8 leeren Zeilen darunter (der Shifter zeigt bis zum VBlank weiter; hinter
  TOS' Bildschirm ist kein Platz), 82 KB Block. Volle Kopie ~23 ms.
- **60 Hz:** kein Rand, der Viewer kopiert die Zeilen 20–219. Text (F10-Menü, Meldungen,
  Status-Overlay) beginnt deshalb bei Zeile 20; das Menü färbt die Zeilen darum dunkelblau.
- Das Bild sitzt 20 Zeilen tiefer als vorher (der obere Rand bleibt). Den oberen Rand zu öffnen
  (~29 Zeilen) bräuchte eine abgezählte Warteschleife ab dem VBL, weil Timer B dort nichts
  zählt.
- Timer B ist damit belegt; DLI-Farben per Timer B (Phasenplan Punkt 8) müssten sich ihn teilen.
- Gemessen: Spiele bei 50 fps, WORST 12.929 µs; `.data` endet bei `0x20003C60`.

## 1. Konzept (gleich wie beim C64)

- Der **RP2040** der Cartridge emuliert den Rechner: core 1 rechnet den Atari (CPU, ANTIC,
  GTIA, POKEY, PIA), core 0 macht alles andere (Bildumwandlung, Befehle vom ST, SD-Karte, Menü).
- Der **Atari ST** (normaler ST, keine STE-Funktionen) ist nur Terminal: Er zeigt das Bild
  (Low-Res 320×200, 16 Farben), spielt den Ton über den YM2149 und liefert Tastatur und Joystick.
- Dateien (Disk-Images, Programme, Cartridges, ROMs) kommen von der SD-Karte der Cartridge.
- Grundlage ist `md-microfirmware-template` (als Remote `template`), der Emulatorkern ein
  Git-Submodul unter `third_party/`, das **nie** im Submodul geändert wird; Korrekturen werden
  beim Build per CMake-Patchskript angewendet (wie `rp/src/c64/patch_mcume.cmake`).

## 2. Der Kern: MCUME `pico800` – was er kann und was nicht

MCUME enthält `MCUME_pico/pico800` (RP2040), `MCUME_pico2/pico800` (RP2350, fast identisch)
und `pico5200`. `pico800` ist eine stark abgespeckte Fassung von **Atari800** (GPL v2+,
David Firth / Atari800-Team), ca. 10.800 Zeilen:

| Vorhanden | Fehlt |
|---|---|
| 6502 (`cpu.c`, mit ESC-Opcodes `$F2`/`$D2` für Traps, `ESC_Run` ist leer) | XL/XE-Speicherverwaltung (PORTB-Banking, OS-ROM ausblendbar, Self-Test, BASIC an/aus) |
| ANTIC zeilenweise (`antic.c`), gibt pro Zeile 320 Pixel als 8-Bit-Palettenindex aus (`emu_DrawLinePal16`, 240 Zeilen) | 130XE-Zusatzspeicher (4 × 16 KB) |
| GTIA, POKEY, `pokeysnd.c` (Sample-Synthese) | SIO-Laufwerk (`sio.c` ist ein 55-Zeilen-Stumpf), ATR, XEX-Lader |
| PIA (Joystick-Ports) | Cartridge-Typen außer 8/16 KB ohne Banking |
| Atari 800 mit **OS-B**, 48 KB RAM (`MEMORY_SIZE 0xC000`, Schreiben nur unter `$8000`) | BASIC, PAL/NTSC-Wahl, Tastatur-Feinheiten |

Die OS-ROMs liegen als C-Arrays im Submodul (`romatariosa.h`, `romatariosb.h`, `romatarixl.h`).
Sie sind urheberrechtlich geschützt (Atari) und dürfen **nicht** in die eigene Firmware
eingebaut und veröffentlicht werden – siehe Abschnitt 6.

**Konsequenz:** `pico800` reicht als Start für Bild/Ton/Takt, aber 800XL/130XE heißt: Speicher-
verwaltung, SIO und XEX selbst ergänzen. Zwei Wege, in Phase 0 zu entscheiden:

1. **pico800 erweitern** (wie beim C64: Kern + eigene Module + Patches). Schnellster Start,
   bekannter Weg. Fehlende Teile aus Atari800 übernehmen (gleiche Lizenzfamilie, GPL v2+ → v3 ok).
2. **Aktuelles Atari800 direkt** (`memory.c`, `sio.c`, `binload.c`, `cartridge.c`) zuschneiden.
   Genauer, aber deutlich größer; Platz und Takt auf dem RP2040 zuerst messen.

Empfehlung: Weg 1, erst 800 mit OS-B lauffähig machen, dann XL-Banking ergänzen.

## 3. Hardware-Budget (das größte Risiko)

- **RAM:** RP2040 hat 192 KB „normales“ RAM + 64 KB Cartridge-Fenster (`ROM_IN_RAM`, das der
  ST bei `$FA0000` liest; dort liegen Bildpuffer und Austauschdaten). Der C64-Build belegte rund
  171 KB der 192 KB, davon 64 KB C64-RAM.
  - **800XL (64 KB):** passt voraussichtlich ähnlich wie der C64.
  - **130XE (128 KB):** 64 KB mehr passen auf dem RP2040 sehr wahrscheinlich nicht. Optionen:
    erst 800XL; 130XE nur auf RP2350 (520 KB); oder Bank-RAM in ungenutzte Teile des
    Cartridge-Fensters legen (eng, prüfen).
    *Nachtrag 2026-12-26: umgesetzt, auf dem RP2040.* Platz schafften kleinere Protokollpuffer
    (256 statt 4.160 Byte Nutzdaten, viermal), ein 4-KB-Befehlsring oben im RAM, der weggelassene
    WLAN-Zustand, 18 statt 32 KB garantierter Heap (Spitze auf dem Gerät 16.180 Byte) und zwei
    Tabellen des Kerns (`pm_lookup_table`, `grafp_lookup`, 9 KB) im freien Teil des
    Cartridge-Fensters (`.a8spare` ab 0xBC00). Die vier Bänke liegen als `a8machine_xeRam` im RAM;
    PORTB Bit 4 blendet die gewählte Bank (Bits 2-3) für die CPU über die Seitentabellen ein,
    Bit 5 für ANTIC über `ANTIC_xe_ptr`. Weil der Kern mit `PAGED_MEM` Bildschirm, Zeichensatz
    und Missiles über die CPU-Sicht liest, wird `antic.c` beim Build gepatcht
    (`a8machine_anticGetByte`). Spielstände hängen die 64 KB hinten an; alte laden weiter.
    Getestet: Prince of Persia (nur 130XE), die 128-KB-Cartridge von The Eidolon.
- **Takt:** Atari-CPU 1,79 MHz (PAL 1,77) statt 0,985 MHz beim C64, dazu ANTIC-DMA und
  DLIs pro Zeile. Der C64 lief bei 250 MHz / 1,15 V (`RP_CLOCK_KHZ`, `RP_VOLTAGE` im Makefile).
  In Phase 0 als Erstes messen, ob `pico800` auf core 1 Echtzeit schafft.
- **Flash:** App-Slot endet bei `0x10120000` (danach Booster, nie beschreiben). Beim C64:
  Code, dahinter Cartridge-Daten bis zu einem 4-KB-Deskriptor, dann 24 KB für ROMs von der SD.

## 4. Was vom C64-Projekt übernommen werden kann

Fast 1:1:
- **ST-Seite `target/atarist/src/userfw.s`** (Viewer): kopiert sich ins ST-RAM, kopiert
  geänderte Zeilen (Zeilenstempel) in einen Doppelpuffer, wechselt im VBL, setzt die Palette pro
  Bild, schreibt YM-Register aus einer Queue im VBL, übernimmt den ACIA-Vektor (`$118`) für
  Tastatur/Joystick und schickt eine 16-Byte-Tastenmatrix per Befehl, reicht die ersten 50 VBLs
  an TOS durch und schaltet den Tastenklick (conterm Bit 0/1) aus, Boot-ID-Prüfung → bei
  RP-Neustart ST-Reset über `$4`, Q-Beenden über Zähler im Fenster, F10-Menü als Text-Overlay.
- **core-0-Bildpipeline (`c64video`)**: Zeile als Palettenindizes → ST-Bitplanes ins Fenster,
  Stempel pro Zeile. `pico800` liefert bereits Zeilen mit 320 Pixeln – gleiche Schnittstelle.
- **Menü (`c64menu`)**: sortierte Dateiliste, Overlay, Boot-ID.
- **Flash-Speicher für Cartridges (`c64cart`)**: 8-KB-Slots, Deskriptor, leere Bänke belegen
  nichts, gleiche Datei wird nicht neu geschrieben. Für Atari-CAR (XEGS, Williams, OSS, SDX,
  AtariMax …) wiederverwendbar.
- **ROMs von SD (`c64roms`)**: beim ersten Start in Flash kopieren, Trap-Opcodes einpatchen.
- **Diagnose:** Status-Overlay (Keypad `(`), Dump (Keypad `)`) nach `/…/dump.bin` mit
  Crash-Record, core-1-Position, Zustand; `tools/dev/c64dump.py` (state, dis, hex, find, trace);
  PC-Trace-Ring (`C64_PC_TRACE`: Adressbereich / SP-Grenze / BRK).
- **Release-Kette:** `Makefile` (`deploy`, `release`), `.github/workflows/release.yml`,
  `tools/make_apps_json.py` (apps.json mit previous_versions), `desc/app.json`, `.gitignore`
  (Spiele, Fotos, Dumps nie committen).
- **Agents** in `.claude/agents/`: `sidecartridge-md-expert`, `atari-st-expert`,
  `static-analysis-expert` übernehmen; `mcume-expert` durch einen Atari-8-Bit-Agenten ersetzen
  (6502, ANTIC/GTIA/POKEY/PIA, SIO, OS-ROM, Atari800-Quelltext).

### Dateien aus `sidecart_c64_emu` holen

Das neue Repo frisch aus `md-microfirmware-template` anlegen (nicht dieses Repo kopieren) und
nur die Dateien holen, die im C64-Projekt gegenüber dem Template geändert oder neu sind.
Am einfachsten direkt aus dem Nachbarverzeichnis `../sidecart_c64_emu` kopieren. Das C64-Repo
nicht als zweites Remote eintragen: Ein Fetch holt seine Tags mit, und ein mitgepushter C64-Tag
(`v0.4.0`) hat in diesem Repo ein Release mit den C64-Dateien ausgelöst.

Fast unverändert:
- `.claude/agents/sidecartridge-md-expert.md`, `atari-st-expert.md`,
  `static-analysis-expert.md` (im Analyse-Agenten den Projektnamen anpassen)
- `tools/make_apps_json.py`
- `.github/workflows/release.yml`
- `Makefile` (`deploy`, `release`, Takt/Spannung; App-UUID ersetzen)
- `.gitignore` (Spiele/Fotos/Dumps; `*.d64`/`*.crt` → `*.atr`/`*.xex`/`*.car`)
- `rp/src/memmap_rp.ld` (Code / Cartridge-Daten / Deskriptor / ROMs; Größen nach Phase 0)

Als Vorlage, angepasst:
- `target/atarist/src/userfw.s` – der ST-Viewer; Tastenbelegung, Befehlsnamen, YM-Queue für POKEY
- `rp/src/emul.c` – core-1-Start, Menü, Befehls-Callbacks
- `rp/src/CMakeLists.txt` – Kern als Bibliothek, Patchskript, Trace-Option
- `rp/src/include/constants.h`, `rp/src/main.c` (Takt), `rp/src/lwipopts.h` – kleine
  Änderungen, mit `git diff template/main -- <datei>` ansehen
- aus `rp/src/c64/` (umbenennen, z. B. `a8video.c`):
  - `c64video.c/.h` – Zeilen → ST-Bitplanes mit Stempeln; Farbreduktion neu
  - `c64menu.c/.h` – Menü, sortierte Liste, Boot-ID
  - `c64cart.c/.h` – Flash-Speicher; Banking für CAR-Typen neu
  - `c64roms.c/.h` – ROMs von SD in Flash
  - `c64input.c/.h` – Tastenmatrix vom ST; Zuordnung neu
  - `c64host.cpp/.h` – core-1-Pause/Reset beim Flashen, Dump, core-1-Marker
  - `emuapi.h`, `platform_config.h` – Schnittstelle zu MCUME
  - `patch_mcume.cmake` – nur als Muster, Inhalt ist C64-spezifisch
- `tools/dev/c64dump.py` – Dump-Format und 6502-Disassembler übernehmen, Chipregister auf
  ANTIC/GTIA/POKEY/PIA umstellen
- `desc/app.json` – Name, Beschreibung, Tags, neue UUID

Nur zum Nachschlagen:
- `docs/ARCHITEKTUR.md` (Messungen und Entscheidungen zur ST-Ein-/Ausgabe gelten weiter)
- `README.md`, `CHANGELOG.md` (Gliederung als Muster)
- `.claude/agents/mcume-expert.md` (Muster für einen Atari-8-Bit-Agenten)

Nicht kopieren:
- `c64drive.c`, `c64machine.cpp`, `c64sid.c` – beim Atari ersetzt durch SIO/XEX/POKEY
  (höchstens abschauen, wie Traps und die YM-Übersetzung gebaut sind)
- `rp/src/include/target_firmware.h` (wird beim Build erzeugt)
- `icon.png` (neues Icon, z. B. mit 800XL)
- Dumps, Fotos, Spiele, `dist/`

## 5. Was neu bzw. anders ist als beim C64

### Bild
- ANTIC: Display-Listen, viele Modi, Scrolling, 320 Pixel Breite in normaler Playfield-Breite
  (weite Playfields werden beschnitten), typischerweise 192 Zeilen → passt auf 320×200.
- **Farben sind die eigentliche Schwierigkeit:** GTIA hat 128/256 Farben, der ST zeigt 16 aus
  512 gleichzeitig. Pro Zeile nutzt ein Spiel meist ≤ 9 Farbregister (4 Playfield, Hintergrund,
  4 Player), aber DLIs ändern Farben zeilenweise. Plan: pro Bild die benutzten Atari-Farben
  zählen, auf 16 ST-Farben reduzieren (nächste Farbe in der 3-Bit-pro-Kanal-ST-Palette);
  später optional Palettenwechsel pro Zeilenband per MFP Timer B auf dem ST.
- GTIA-Modi 9/10/11 (16 Helligkeiten/Farben) brauchen eigene Abbildung.

### Ton
- POKEY: 4 Kanäle, Polynomzähler, 16-Bit-Kopplung, Hochpass. YM hat 3 Kanäle + Rauschen.
  Wie beim SID: Register übersetzen (Frequenz, Lautstärke, „distortion“ → Rauschen),
  vierten Kanal weglassen oder mischen. `pokeysnd.c` (Sample-Synthese) wird nicht gebraucht.

### Eingabe
- Atari-Joystick (DB9) ist elektrisch wie der ST-Joystick – Abbildung trivial, 1 Feuerknopf.
- Tasten, die der ST nicht hat: START / SELECT / OPTION (z. B. F1–F3), HELP (ST-Help), BREAK,
  RESET (Warmstart), Inverse/Atari-Taste, CAPS. Shift/Control über POKEY SKSTAT/KBCODE.
- Paddles nicht vorgesehen.

### Dateien
- **XEX** (Binärdateien): einfach auf der RP-Seite laden – Segmente in den Speicher schreiben,
  INITAD (`$02E2`) nach jedem Segment anspringen, RUNAD (`$02E0`) am Ende. Wie der LOAD-Trap
  beim C64.
- **ATR** (Disk-Images): High-Level-SIO über Trap auf `SIOV` (`$E459`, ESC-Opcode wie in
  Atari800 `sio.c`): Sektor lesen/schreiben direkt aus dem Image. Viel einfacher als die
  1541-Frage beim C64, weil das OS alle Diskzugriffe über SIOV leitet. **Aber:** Spiele mit
  eigenem SIO-Lader (POKEY seriell direkt, Kopierschutz, Turbo) laufen damit nicht – gleiche
  Grenze wie Schnelllader beim C64. Später optional: POKEY-SIO auf Byte-Ebene emulieren.
- **CAR** (Cartridges mit Header): Typ aus dem Header, Banking im Flash wie beim C64.
- ATR-Schreiben: erst nur lesen; Schreiben auf SD ist möglich, aber Vorsicht wegen core 1 (s. u.).

### ROMs
- Atari-OS (XL/XE: 16 KB, „Rev. 2“) und BASIC (8 KB, Rev. C) sind urheberrechtlich geschützt →
  wie beim C64 von der SD laden (`/atari8/roms/…`), nicht mitliefern.
- Alternative zum Mitliefern: **AltirraOS** und **Altirra BASIC** (freie Nachbauten von Avery
  Lee). Lizenz vor dem Einbau prüfen; damit liefe die App ohne Nutzer-ROMs. Kompatibilität mit
  manchen Spielen geringer als mit dem Original-OS.

## 6. Gelernte Lektionen (gelten unverändert)

- **RAM-Klippe:** Im C64-Build musste `.data` unter `0x20004000` bleiben (16-KB-Ausrichtung des
  Befehlsrings `commRing`). Neue Globals uninitialisiert anlegen oder Map prüfen.
- **Flash schreiben nur mit gestopptem core 1** (`multicore_reset_core1`), weil core 1 aus dem
  Flash (XIP) läuft; danach neu starten. Beim C64: Cartridge einlegen = pausieren, core 1 reset,
  flashen, neu starten.
- **HardFault-Handler von fatfs-sdk führt BKPT aus** → ohne Debugger hängt core 1 (Lockup).
  Darum Dump mit Crash-Record und `addr2line` auf der ELF **genau** des Builds, der den Dump
  geschrieben hat (ELF vor dem nächsten Build sichern).
- **Kein Debug-Probe:** Dev-Loop über `make deploy` (Release-Build mit Dev-UUID
  `44444444-4444-4444-8444-444444444444`) und Upload über die Dev-API des Boosters
  (`sidecart.local`); Nutzer wechselt in den Booster. Release-Builds auch zum Entwickeln, sonst
  fehlt Flash.
- **Typische Kernfehler**, die beim C64 echte Spiele kaputt machten und beim Atari-Kern geprüft
  werden sollten: undokumentierte Opcodes, Doppel-Schreibzugriff von RMW-Befehlen auf I/O,
  Dummy-Lesezugriffe bei indizierter Adressierung, IRQ/NMI-Flanken- vs. Pegelsemantik
  (ANTIC NMIST/NMIRES, POKEY IRQST), Pull-ups an Eingangs-Ports (PIA PORTA/PORTB), sofortiges
  Auslösen beim Setzen des Vergleichswerts. Jeweils gegen einen Referenzemulator prüfen.
- **Referenzemulator:** Beim C64 VICE (x64sc) mit Binär-Monitor für Speichervergleiche. Für den
  Atari: **Atari800** (Linux, gleicher Ursprungscode, gut vergleichbar) oder **Altirra**
  (genauer, Windows/Wine, mit Debugger).
- **Hypothesen mit Belegen prüfen:** Beim C64 waren mehrere plausible Ursachen falsch (Raster,
  Sprites, NMI); erst Dump/Trace-Vergleich mit VICE fand die echte Ursache.
- **Store:** Veröffentlichung über GitHub-Release mit `apps.json` am Release; der Store
  (`sidecartridge-microfirmwares-store`) bekommt einmal einen PR mit dem Origin
  (zuerst Testkanal `origins/atari-st-test.json`). Eigene App-UUID erzeugen und in
  `desc/app.json` eintragen.
- **Arbeitsweise:** Commit erst nach Gerätetest; Commit-Messages englisch, keine
  KI-Attribution; Tags nur lokal setzen, der Nutzer pusht; Datumsänderung in
  `target_firmware.h` vor dem Commit zurücknehmen.

## 7. Phasenplan

0. **Machbarkeit:** Template-Repo anlegen (neue UUID), MCUME als Submodul, `pico800` als
   Bibliothek bauen, core 1 starten, Atari-800-OS-B (von SD) booten, **Takt messen**
   (Frames/s ohne ST-Ausgabe). RAM- und Flash-Belegung aus der Map notieren.
   Entscheiden: pico800 erweitern oder Atari800 zuschneiden; 800XL vs. 130XE.
1. **Bild:** Zeilen → ST-Bitplanes, Palette pro Bild mit Farbreduktion, Viewer aus dem C64
   übernehmen. Ziel: Memo-Pad/Self-Test bzw. BASIC-Bildschirm.
2. **Eingabe:** Tastaturmatrix → POKEY KBCODE/SKSTAT, Konsolentasten, Joystick, BREAK/RESET.
3. **XL-Speicher:** PORTB-Banking, XL-OS, BASIC an/aus (OPTION beim Booten).
4. **Dateien:** XEX-Lader, dann ATR über SIOV-Trap, Menü mit Dateiliste (F10).
5. **Ton:** POKEY → YM.
6. **Cartridges:** CAR-Typen im Flash.
7. **Release:** README, CHANGELOG, GitHub Actions, Store-PR (Testkanal).
8. Danach: Kompatibilität (Spieleliste gegen Atari800/Altirra), DLI-Farben per Timer B,
   ggf. 130XE auf RP2350.

## 8. Offene Fragen für den Start

- Schafft `pico800` auf dem RP2040 bei 250 MHz Echtzeit (PAL, 50 Hz)?
- Reicht das RAM für 64 KB Atari-RAM + Kern + Template (Map nach Phase 0)?
- Original-OS von SD oder AltirraOS mitliefern (Lizenz)?
- Wie viele Farben brauchen typische Spiele pro Bild, und reicht eine Palette pro Bild?
