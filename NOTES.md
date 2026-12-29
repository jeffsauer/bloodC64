# bloodC64 — VICE 3.11 port notes

Port of VICE (`x64sc`, C64) to Blood, written from scratch from the VICE
3.11 sources in `../original` (not from Copper64).

## Verified (run against original `src/x64sc`)

| Case | Original | bloodC64 |
|---|---|---|
| `-version` / `--version` | `x64sc (VICE 3.11)`, exit 0 | `bloodC64 (VICE 3.11)`, exit 0 (program name differs by design) |
| `-help` / `-h` | 1984 lines, exit 0 | 223 lines, exit 0 (C64-relevant subset only — see below) |
| `-bogus` | `Unknown option '-bogus'.`, exit 255 | same, exit 255 |
| `-console -limitcycles 1000` | exit 0 (no ROMs) | exit 0 |

`blood check`, `blood test` (16 tests), `blood lint` (warnings only),
`blood build` all pass.

## Architecture

- `cpu.blood` — 6510 fetch-decode-execute (VICE `src/6510core.c`), incl.
  unofficial opcodes VICE implements; cycle counts with page-cross/branch extras.
- `machine.blood` — PLA memory map (`src/c64/c64memsc.c`), VIC/SID/CIA I/O,
  keyboard matrix (`.vkm`), PRG injection (`$2A/$2D` pointers, `RUN\r` queue).
- `vic.blood` — VIC-II register map, bad lines, raster IRQ, text/multicolor
  and sprite rendering (VICE `src/vicii/*`). One line per raster line, not
  the cycle sequencer.
- `sid.blood` — 6581/8580 register map, 16-bit phase, ADSR rate table,
  one-pole filter. Not reSID's analog model.
- `cia.blood` — 6526 timers/TOD/IRQ (`src/ciacore.c`), 60 Hz divider.
- `loader.blood` — PRG/P00/TAP/CRT headers, D64 sector geometry (21/18/19/17).
- `gui.blood` — `pkg/ui` window painting the framebuffer; `main.blood` —
  single-dash CLI (`src/main.c`, `src/initcmdline.c`).

## Unportable / done differently

- **Help is a subset.** VICE's `-help` lists ~1900 options for all machines
  (C64, C128, PET, VIC-20, Plus/4, etc.). Only C64/x64sc-relevant options
  are implemented; the rest would be dead flags.
- **No real ROMs.** KERNAL/BASIC/chargen are loaded from
  `res/rom/*.bin` (`-kernal`/`-basic`/`-chargen`) if present; without them
  the CPU runs RAM at `$FFFC`. VICE's `data/C64/` ROM set is not shipped.
- **No reSID / FastSID, no 1541 drive emulation.** SID is a native core;
  `-8` attaches a D64 image to `Machine.drive` but no IEC bus drives it.
- **VIC fetch is line-based**, not cycle-accurate fetch units; bad-line
  timing is approximate (display-enable + line range, not the `$30..$F7`
  fetch-window rule).
- **CIA TOD** increments every 16465 cycles regardless of PAL/NTSC.
- **GUI audio** is sampled into `sid_samples` but not played; the window
  is `pkg/ui`, not SDL/GTK.
- **D64 GCR decode** in `loader.blood` is a nibble-table approximation;
  `d64_directory` follows the track-18 chain only.
- **Autostart** injects the PRG and queues `RUN\r` via the keyboard
  matrix (VICE `AUTOSTART_MODE_RUN`), not the VirtualFS/disk-image paths.
