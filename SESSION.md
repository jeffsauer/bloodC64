# bloodC64 — Session notes (2026-12-31)

## Current status (2027-01-02: C128 phase 2 — VDC 80-col renderer on screen, 197/197)

`blood check` ok, **197/197 tests** green. The C128 now renders its VDC
screen: the GUI shows the 80-column BASIC boot banner with the blinking
cursor, ported from VICE `src/vdc/` (vdc.c, vdc-draw.c, vdc-mem.c).

- **Renderer** (new `vdc.blood`): the full VDC video engine as
  `Machine.vdc_r` — tables (CRSRBLINK, DISPLAYEDWIDTH, semigfx masks),
  `Vdc.new/reset/powerup` (power-up RAM pattern + reg defaults),
  `calculate_xsync`/`calculate_charwidth` (immediate, r22/r25) and
  `update_geometry` (deferred to vsync end, per VICE), the per-line alarm
  handler `tick`/`draw_line` (row latch + vert_fine_adj, interlace,
  vsync 25/21 lines, frame counter, lightpen/attribute blink), and
  `render_line` for text / bitmap / idle incl. the chip's own borders
  (left/right border columns from reg 26 low nibble). Pixel expansion is
  direct instead of VICE's hr/pdl/pdh lookup tables: an 80-col text byte
  becomes 4 pixels `(n&8?fg:bg, n&4?fg:bg, n&2?fg:bg, n&1?fg:bg)`,
  double-pixel mode doubles each bit (verified against `init_drawing_tables`).
  Cursor inversion uses the exact wrapped-address arithmetic; the j==82→41
  fill quirk and the reg-9 FLI `attribute_offset` case are ported literally.
- **Wiring** (`machine.blood`): power-cycle → `Vdc.powerup` (clears VDC
  RAM), soft reset → `Vdc.reset` (keeps RAM, like VICE's `vdc_reset` on
  every reset); per-cycle `Vdc.tick` when `is_c128`; `c128_vdc_read`
  status byte (busy clock = cycles + 43/4, + blklen·66/100 fill, +
  blklen·120/100 copy; reg 31 data; reg 16/17 reads clear lightpen) and
  `c128_vdc_store`'s full VICE side-effect switch (regs 0,1,2,3,6,8,9,
  14,15,16/17,18/19,22,24,25,27,28,30,31).
- **GUI** (`gui.blood`, `crt.blood`): `gui_paint_locked` shows the VDC
  framebuffer when `is_c128 && !c64_mode` — 856 x canvas_height (PAL 288),
  full-frame crop (the VDC draws its own borders), VDC 16-color palette
  (`vdc_rgb`, from `vdc-color.c`) and VDC pixel aspect 0.921875 PAL /
  0.76704375 NTSC (`vdc_get_pixel_aspect`); the CRT palette pipeline is
  refactored (`crt_adjusted_palette_vdc`) so blur/CRT adjustments apply to
  the VDC palette too. C64 mode and C64 machines keep the VIC-II path.
- **Tests** (`c128_tests.blood`): unit tests for VDC geometry (100-col
  reset fallback, 80-col + hsync 112 clamp, double-pixel charwidth), a
  text-line render (known screen/attr/font pattern at the expected pixels
  + borders), idle render, plus register side effects; the boot smoke now
  asserts framebuffer content (288-row canvas, frames advanced, font
  pixels on screen). Suite 197/197.
- **GUI verified in the omabox box `bloodC64`**: `-machine c128` shows the
  cyan-on-black 80-column banner ("COMMODORE BASIC V7.0 122365 BYTES
  FREE" … "READY.") with the blinking block cursor at 50.1 fps; the
  default C64 path is unchanged (40-col banner with borders).

Phase 3 (1571/1581 + D71/D81) is next; then Z80/CP/M and settings/UI parity.

## Current status (2027-01-02: C128 phase 1 — MMU/memory map, boots to 80-col BASIC, 192/192)

`blood check` ok, **192/192 tests** green. C128 emulation phase 1: the
same binary now also emulates a C128, selected at startup.

- **Machine selection**: `Machine` key in the `[C64SC]` config file
  (`c64`/`c128`) plus a `-machine` CLI override (startup only, no hot
  swap); invalid values are ignored (resources test). C128 ROMs live in
  `res/rom/c128/` (kernal-318020-05, basiclo-318018-04,
  basichi-318019-04, chargen-390059-01, kernal64/basic64 for C64
  mode); `fc_find_c128_roms` looks for them next to the executable and
  prints a clear error when the set is incomplete.
- **C128 memory** (`machine.blood`, from VICE c128mmu.c / c128mem.c):
  the `$D500-$D50B` window with RAW stores, MCR readback
  (`(mmu[5]&0x0f)|0x30|40/80-bit`), P0H/P1H latches committed by
  $D507/$D509, reg 11 = 0x20, ≥ $0C = 0xff; `$FF00-$FF04` raw readback
  and the mmu[0]-reload quirk (and the rule that $D5 stops being the
  MMU window when mmu[0] bit 0 selects I/O off); page 0/1 wrap chain
  with shared-RAM limits and forced-bank targets; RAM bank switching
  via mmu[0] bit 6; $4000-$BFFF BASIC / $C000 editor / $E000 KERNAL
  ROM banking with write-through to RAM; chargen and function-RAM
  windows; parallel port at $00/$01 (0x57 pull-up, capacitor bit 7)
  driving the color-RAM half selection; $D800-$DBFF color-RAM window
  (low-nibble stores, phi1-OR reads); C64-mode entry via pport/config64
  (configs 0-7 without a cart).
- **40/80 key**: the `c128_40col` flag feeds peek bit 7 (0 = down =
  80 columns, the real-hardware power-on default). VICE's own default
  (key up) is a quirk; with our polarity the KERNAL takes the VDC path
  and the banner lands in VDC screen RAM — verified by test (the
  COMMODORE pattern is in VDC RAM and absent from RAM). The final
  mmu[5] is $37 (not VICE's $B7): the CIA1 serial toggle
  (LDA $D505 / AND #$F7 / STA $D505) re-stores the peek, and bit 7 of
  the RAW value is never consulted again.
- **VDC stub** (no renderer yet — phase 2): status byte 0xA1, register
  pointer with read masks, reg-31 data read/write with pointer
  increment, reg-30 fill/copy exactly per VICE vdc_perform_fillcopy;
  the font load and screen clear during boot go through it.
- **CIA PRA read fix** (`cia.blood`): case 0 now returns
  `port_a | (ddra ^ 0xff)` (VICE `(PRA | ~DDRA)`) — floating input pins
  read high. Required for the C128 KERNAL's CIA2-PRA wait loop at
  $E3AE and matches the open-collector IEC lines on the C64; the 8
  replay baselines were re-recorded (identical across two runs).
- **Tests**: `c128_tests.blood` grows 11 → 18 — unit tests for bank +
  ROM banking, the $D5xx window + $FF00-$FF04 quirks, pport, the
  color-RAM window, the VDC stub, C64-mode entry/exit (MCR bit 6
  latches, $D5 open bus in C64 mode, soft reset returns to C128 mode)
  and a P1 boot smoke (cold start to the $C25E editor wait, stable
  idle, final MMU file, KERNAL/BASIC vectors, banner placement).
  Suite 192/192.
- **GUI verified in the omabox box `bloodC64`**: `-machine c128` opens
  the window and runs at 50.1 fps / 100% cpu with the VIC-II rendering
  main RAM (green border + grey display — the banner lives in VDC RAM
  and only becomes visible when the phase-2 VDC renderer lands); the
  default C64 still boots to READY. (No VDC display in P1 by design.)

Phase 2 (VDC 80-column rendering) is next; then 1571/1581 + D71/D81,
Z80/CP/M and settings/UI parity.

## Current status (2027-01-01: file chooser last row clickable, 174/174)

`blood check` ok, **174/174 tests** green. Fixed the Smart-attach file
chooser: the last item of the left-column list could not be clicked.

- Root cause: `fc_list`'s `on_input` returned `.Take` for pointer
  `.Down`. Per `pkg/ui` view.blood, a `Down` returning `.Send`/`.Take`
  latches an `InputGrip` pointer capture (until `Up`/`Cancel`) and moves
  keyboard focus to the node; the grip swallows the following `.Up` of the
  row's `button_box`, so the click on the final row never resolved to
  `.ChooserClick`. A headless repro reproduced exactly the reported
  pattern: with the `.Take` arm, middle rows work but the last row is
  dead; without it, every row works.
- Fix (`chooser_ui.blood`): removed the `.Down { .. } => .Take` arm so
  pointer Downs fall through to `_ => .Pass`; rows handle their own clicks.
  Safe because keyboard focus is set explicitly via
  `ui.Cmds.focus(.fc_list)` on dialog open (gui.blood) and on every
  `.ChooserClick`, and typeahead is fed by `poll_host_keys` ->
  `pending_typeahead` -> `.Tick`, independent of UI focus/capture.
- New `chooser_click_tests.blood` (1 test, headless): drives the real
  `gui_draw_chooser` with a 9-item listing, clicks each row 0..8 and
  asserts each delivers `.ChooserClick { ix }`. Verified as a real guard:
  re-adding the `.Take` arm makes it fail (`-1 != 8`), reverting passes.

Verified in the omabox box `bloodC64`: Smart attach opens in
C64Games (9 items), the last item `Tetris_C64_EN.zip` now
selects/highlights and previews on click; double-click attach and
arrow-key/typeahead navigation unchanged.

## Current status (2027-01-01: VICE border-mode geometry crop, 173/173)

`blood check` ok, **173/173 tests** green. The display now crops the VIC
framebuffer to the window VICE shows for each `VICIIBorderMode`, so the
border areas are proportional to x64sc instead of showing the whole raster:

- `gui.blood`: `gui_border_window` ports the (left border, right border,
  first/last displayed line) table from VICE `src/vicii/vicii-timing.h`
  for all four standards x four modes (including NTSC's wrap of the last
  lines past the raster end, per the "Y display ranges" note);
  `gui_border_crop` anchors the window on the gfx area and clamps it to the
  raster — debug mode's 136px left border does not fit bloodC64's gfx
  offset (92), so debug degrades to the full raster, which is debug mode's
  intent; `gui_pixel_aspect` ports `vicii_get_pixel_aspect` (PAL 0.9365,
  PALN 0.9077, NTSC 0.75, NTSC-old 0.7617) so the display width is scaled
  like VICE (PAL normal 384x272 -> ~1.32 physical, i.e. 4:3-ish).
  `gui_rgba` takes the crop plus kx/ky: display lines past the raster end
  wrap (NTSC), blur neighbours read across the full raster so crop edges
  blend correctly, scanline shade stays tied to the source VIC row.
  `gui_paint_locked` fits the aspect-corrected box (crop.w x aspect) into
  the viewport, centered — the old fixed 4:3 box is gone (View.image
  stretches to the given size anyway, so the old code distorted the
  raster). `GuiScreen.crop_mode` keys the texture cache so live border-mode
  switches re-render even while paused.
- `gui_tests.blood` / `crt_tests.blood`: `gui_rgba` call sites updated to
  the new signature; new tests cover the NTSC wrap, the per-standard/mode
  crop geometry and the pixel aspect.

Verified in the omabox box `bloodC64` (PAL default): normal mode measures
32/320/32 px columns and 35/200/37 row borders at horizontal 3.29x /
vertical 3.51x scale (exact, the difference is the pixel aspect); Full
shows ~79% gfx, Debug the full raster, None the zoomed 320x200 window; all
four switch live from Settings -> Display and back.

## Current status (2027-01-01: CRT adjustments panel implemented, 170/170)

`blood check` ok, **170/170 tests** green. The CRT statusbar panel from
VICE's `crt_control_widget` (statusbar variant) is ported to Blood:

- New `crt.blood`: `CrtParams` (Brightness, Contrast, Saturation, Tint,
  Gamma, Blur, Scanline shade) with `from_resources`/`is_neutral`, the
  slider helpers (`crt_set_slider`, `crt_reset`, `crt_slider_clamp`), the
  palette math (`crt_adjusted_palette`), the blur kernel
  (`crt_blur_weights`, `crt_blur_luma`) and `crt_shade_factor`. The color
  math mirrors VICE `video_calc_palette`'s non-CRT path (BT.601 YCbCr
  round trip, per-mille units) and is exact identity for all 16 `vic_rgb`
  colors at neutral.
- `gui_ui.blood`: "CRT" pill (green LED when active) next to the warp/pause
  toggles in the status bar, toggling a 128px panel below it. Panel layout
  mirrors VICE's statusbar 2-column grid (header row + 4 rows of 24px:
  Brightness|Contrast, Saturation|Tint, Gamma|Blur, Scanline shade alone)
  plus a Reset button. Panel visibility persists in config (`ShowCrtPanel`);
  it hides with the status bar. All edits live-apply like VICE's resource
  widgets; new `GuiMsg` variants `.CrtToggle`, `.CrtSlider`, `.CrtReset`.
- `gui.blood`: `gui_rgba` applies gamma/brightness/contrast/saturation/tint
  via a per-frame adjusted palette (rebuilt only when `GuiScreen.sig`
  changes — a signature of the 7 params), then the blur pass (fixed-point
  64/1000 lerp weights, black-pixel gray-fringe case matching VICE's
  Y-blend) and the scanline shade factor on odd rows. Fallback triangle
  path uses the adjusted palette + shade factor too.
- `resources.blood`: 8 new `[C64SC]` keys with VICE-compatible names
  (`VICIIColorBrightness`, `VICIIColorContrast`, `VICIIColorSaturation`,
  `VICIIColorTint`, `VICIIColorGamma`, `VICIIPALBlur`,
  `VICIIPALScanLineShade`, `ShowCrtPanel`), per-mille values parsed with
  clamping.
- New `crt_tests.blood` (15 tests): neutral identity, per-parameter math,
  saturation/tint, blur weights/luma, shade, slider clamp/reset, config
  round-trip + parse clamping, blur/shade texture paths, chrome height,
  chrome messages. `gui_tests.blood` updated for the new `gui_rgba`
  signature.

Verified in the omabox box `bloodC64`: panel opens/closes from the CRT
pill (pill LED follows, chrome grows/shrinks), Brightness 170% brightens
live, Gamma 2.00 darkens midtones, Blur 95% softens text edges
(crop-verified), Scanline shade 50% draws horizontal CRT stripes, and
Reset restores all-neutral values with plain rendering.

**Future work**: VICE's three PAL-only VIC-timing controls (oddline phase
/ oddline offset / U-only delayline) are skipped — they change raster
timing, not framebuffer post-processing, so they don't belong in this
panel. Revisit when (if) the core exposes raster-level effects.

## Current status (2027-01-01: VICE settings panel implemented, 155/155)

`blood check` ok, **155/149→155 tests** green. The VICE settings dialog
(Preferences → Settings..., Alt+O) is implemented in Blood with `pkg/ui`,
mirroring VICE 3.11's `uisettings.c`:

- New `settings_ui.blood`: `SettingsState` (selected category, open dropdown,
  speed/ROM text drafts, pause bookkeeping) + `gui_draw_settings`. Layout is
  a centered ~780x520 panel titled "C64 settings :: <cat>" with a left
  category tree (Host, Machine, Display, Audio, Input devices, Cartridges —
  VICE's "Peripheral devices" omitted, nothing supported there) and right
  live-applied widgets. Bottom bar carries VICE's three checkboxes
  ("Save settings on exit", "Confirm on exit", "Pause when showing settings")
  next to Close.
- **Live-apply model** like VICE's resource widgets: every edit mutates
  `chrome.res` immediately (no OK/Cancel). `gui.blood` applies combos
  (video standard / SID with a "takes effect after restart" notice, border
  mode, joy devices with live `apply_joy_keys`) and bools (warp, keyset,
  sound, statusbar, cartridge reset, and the three exit/pause flags). Speed
  edits recompute `frame_ns`; ROM text edits update the resource drafts.
- **PauseOnSettings**: opening the dialog records the machine's pause state
  and pauses if `pause_on_settings`; Close restores the prior state
  (mirrors VICE `settings_old_pause_state`).
- `gui_ui.blood`: `GuiDialog.Settings`, six `GuiMsg` variants, `.Settings`
  draw dispatch, the `.SettingsDialog` action arm, and Alt+O hotkey
  (`111 => .SettingsDialog`; Shift+Alt+O stays SettingsDefault).
  `resources.blood`: `.SettingsDialog => true` (menu item no longer greyed).
- Tree rows use `button_box` with `.Fill` width (full-width rows like VICE's
  tree, and a reliably clickable hit area); each joystick gets its own row.
- New `settings_tests.blood` (6 tests): ix round-trips/clamps, speed
  parse+clamp+change reporting, ROM field writes, `SettingsState.open`
  drafts, category count, and `.SettingsDialog` support + hotkey.

Verified in the omabox box `bloodC64`: dialog opens from the menu, all six
categories render with correct VICE widgets, the video-standard dropdown
opens and selecting NTSC applies with the restart notice, checkboxes show
correct initial states, and Close dismisses. (Synthetic `alt+o` from omabox
does not set the host hotkey flag, so the Alt+O path was confirmed by code
+ unit test rather than by synthetic keypress.)

## Current status (2027-01-01: file dialogs verified in the omabox GUI, 149/149)

`blood check` ok, **149/149 tests**, full suite green with no special
flags. All five chooser dialogs verified end-to-end in the omabox box
`bloodC64` (1:1 window shots, pixel-localized clicks):

- **Smart attach** (Alt+A): breadcrumbs, Places, path field + Go, file
  list, T64 preview, zip preview with nested contents, filters. Enter on
  a zip attached and autostarted (Arkanoid crack intro played).
- **Disk8** (Alt+8): the "Disk images" filter narrows to D64s; the D64
  directory preview (programs, BLOCKS FREE) is correct.
- **Cart** (Alt+C): renders with its CRT/Raw/All filters.
- **Save settings to...**: Home navigation, filename-field typing, Save
  wrote a real `[C64SC]` resource file into the box home with the status-
  bar notice; **Load settings from...** round-tripped it back
  ("Loaded settings from ...").
- **Double-click on a preview entry** now attaches the image with the
  clicked program preloaded: double-clicking the ARKANOI1_T64 preview
  loaded and autostarted the game (crack intro raster bars, then the
  Arkanoid title). Single click still only selects (`psel`).

Code changes this round:

- `fc_submit_path` in `filechooser.blood`: submit-path resolution
  (selected file, else typed path, else save-name joined onto the dir)
  moved out of `gui.blood` so it is testable headless; two new tests
  cover `apply_path` (dir -> go, file -> select, missing -> error) and
  the save-name resolution / preview-reset behavior.
- `FileChooser.pv_last_click` / `pv_last_click_ns` plus the double-click
  branch in `.ChooserPreviewClick` (same 500 ms rule as the file list);
  reset on refresh and preview changes.
- "[ ] Attach read-only" stays greyed (`.ChooserNoop`): VICE 3.11 has the
  checkbox, but bloodC64 never writes back to images yet, so there is
  nothing to gate; comment added at the widget.

## Current status (2027-01-01: file chooser, test suite green with no flags)

`blood check` ok, **147/147 tests**, full suite green with no special
flags (~57 s wall). Pushed as `a767243`, `14d1690`, `943878f`, `934031c`,
`2496a27`. GUI phases 3-4 from the section below are done.

- **File chooser** (`a767243`, `14d1690`, `934031c`): Blood-native
  in-window chooser — directory listing, filters, D64/PRG image previews,
  ROM lookup; keyboard focus for the path/filename fields, typeahead,
  Enter applies the typed path. Wired into the attach and settings
  dialogs (in-window, VICE-style).
- **Startup** (`943878f`): ROMs are located next to the executable
  (the old cwd-relative lookup broke when starting elsewhere); stale
  audio FIFOs from killed runs are removed at startup.
- **Test timeouts** (`2496a27`): `opcode_timing` built a fresh `Machine`
  per opcode — 256 x ~271 ms, dominated by the reSIDfp FMC calibration
  tables in `Sid.new` — ~70 s, over the 30 s default. It now builds one
  machine and per opcode restores the post-reset CPU (`init_cpu`), then
  injects bytes into RAM: same timing semantics, ~2 s. Restoring the
  full CPU (not `Machine.reset`) matters because `Cpu.reset` leaves
  N/V/Z/C dirty and the 8 branch opcodes time differently on dirty flags.
- The five real-game boot tests take 19-55 s under full-suite parallel
  load and hit or hover over the 30 s case timeout (DOH flipped
  pass/fail between runs), so they get `@timeout(ms: 120000)`: DOH zip,
  TETRIS1+Lemmings, ARKANOI1+tetris.prg, typed LOAD, zip autostart
  integration. Pure-logic tests keep the 30 s default.
- Measured (temporary benchmarks, deleted): `Cpu.step` ~80 ns (~25 M
  cyc/s, ~25x real C64); `Machine.new` ~271 ms of which `Sid.new`
  ~249 ms (FMC calibration, millions of `OpAmp.solve` calls); SINC
  resampler ~2.3 ms. The timeouts were a test-budget problem, not an
  emulator-speed deficit.
- FMC table caching: investigated and dropped — not needed. The tables
  are read-only constants (pure functions of chip-model data, no RNG or
  clock; every runtime use is an indexed read), but `Sid.new` runs only
  from `Machine.new`, i.e. once per process, and every
  reset/power-cycle/soft-reset/cart-attach path goes through `Sid.reset`,
  which keeps the existing tables. There is no repeated rebuild to cache;
  the 249 ms is a one-time startup cost. Blood also has no global mutable
  state (`static mut` refused; services are lexical and would need
  ~55 call sites touched), so a cache could not be shared anyway. If the
  one-time 249 ms ever matters, the lever is speeding up `OpAmp.solve`
  calibration, not caching.

## Current status (2027-01-01: VICE-style GUI, phases 0-2)

`blood check` ok, **143/143 tests**. Pushed as `602fb47`, `2a1e720`,
`30cbbdb`, `1b3991b`, `810b1f5`.

Jeff's GUI decisions: full VICE menu with unsupported items greyed out;
in-window dialogs; bloodC64's own config file (never VICE's vicerc); file
chooser written in Blood (phase 3).

- **Resources** (`resources.blood`): VICE resource names, `[C64SC]` file
  at `~/.config/bloodC64/bloodC64rc`; `-default`, `-config`, `-addconfig`,
  `-dumpconfig`, `-warp`, `-sound`, `-soundvolume`, `-speed`, `-joyport`,
  `-windowwidth/-windowheight`. Machine controls: pause, advance frame,
  warp, soft reset vs power cycle, drive 8 reset, runtime attach/detach
  (disk, zip, crt, prg/p00/t64 with autostart), fliplist add/remove/clear.
- **GUI** (`gui_ui.blood`, `gui.blood`): VICE menubar (File, Edit,
  Snapshot, Preferences, Help) with cascading submenus, checkmarks and
  VICE hotkeys; unsupported items greyed out. Status bar: message line,
  % cpu and fps, clickable warp/pause, shift lock, drive 8 track/LED,
  joystick ports, mute and volume. About dialog; temporary path-entry
  attach dialog until the file chooser. Focus gate: while a menu or dialog
  is open, keys don't reach the C64 and held C64 keys are released.
- **Autostart fix:** drive 8 was only enabled when an image was attached;
  with no drive at power-on the KERNAL leaves ATN/CLK/DATA low, so a drive
  enabled later never sees the ATN edge and LOAD hangs at SEARCHING FOR *.
  Drive 8 is now on from power-on (VICE default), and runtime autostart
  power-cycles first like VICE's autostart.c. Tests in
  `attach_runtime_tests.blood`.
- **Audio FIFO** now `$XDG_RUNTIME_DIR/bloodC64-<pid>.fifo` (fallback /tmp),
  removed on normal exit.
- DOH: 50.3 fps, no late frames; warp ~385% / 193 fps. Jeff confirmed
  Smart attach of the DOH zip works on his desktop.
- Open: `dos1541.bin` and other ROMs are found relative to the cwd (start
  from the repo); stale FIFOs remain after a kill. Next: phase 3 (Blood
  file chooser with D64 preview), phase 4 (settings dialog).

## Current status (2027-01-01: GUI audio latency)

`blood check` ok, **126/126 tests** (replay hashes unchanged). Pushed as
`56933fa`.

- **Audio** (`gui.blood`, `hostkeys.c`): DOH sound effects lagged the
  graphics by ~460 ms. The 20 frames run before the window opens left
  ~400 ms of samples queued in the `sid.fifo` pipe to `pw-cat` for the
  whole session, and `pw-cat` added its default 100 ms. Now the
  pre-window samples are dropped, `pw-cat` runs with `--latency 20ms`,
  the FIFO stays open for the session (the per-frame open/close let
  `pw-cat` exit on EOF), and queued audio beyond ~40 ms is discarded
  before each write so the queue cannot grow (bounded latency, like
  VICE's sound buffer).
- Measured in omabox (write to capture): ~460 ms before, ~75-85 ms after.
  No gaps of 15 ms or more in DOH gameplay audio; Tetris, SID_Player, the
  Lemmings intro and the DOH crack intro still play. Jeff confirmed the
  sounds line up on his desktop.

## Current status (2027-01-01: GUI texture presentation, DOH smoothness)

`blood check` ok, **126/126 tests** (replay hashes unchanged). Pushed as
`a171393`.

- **GUI** (`gui.blood`): the VIC frame was drawn as two triangles per
  same-color run; DOH's busy playfield made that tens of thousands of
  triangles and the window presented only ~12-37 times/s. Now one cached
  texture (`ui.WindowHost.image`) uploaded once per new emulated frame or
  scale change, integer-scaled up to 4x (nearest neighbour, sharp), like
  VICE's framebuffer texture. A single frame timer replaces the extra
  timer each input event added.
- DOH gameplay in omabox: ~50 presents/s, median 19.8 ms, max 28.6 ms;
  CPU ~40% (was 76-99%). Sprite logs confirmed emulation already matched
  VICE (ball moves every frame). Jeff confirmed smooth on his desktop.
- Tests: 2 new GUI tests (`gui_tests.blood`).
- Open: DOH sound effects lag the graphics (audio latency); some omabox
  DOH runs froze on old and new builds (Shift right after start, after
  losing a life), not investigated.

## Current status (2027-01-01: SID filter summer fix, DOH intro audio)

`blood check` ok, **124/124 tests** (replay hashes unchanged). Pushed as
`7a304df`.

- **SID filter** (`sid.blood` `update_mixing`): the input-summer table
  section used the mixer offsets (0, 1, 1+1<<16, ...) instead of reSIDfp's
  summer offsets (0, 2<<16, 5<<16, 9<<16, 14<<16). A regression from the
  reSIDfp rewrite `f0b1842`; `f65fd9f` had them right. Any voice routed
  into the filter railed to near-DC and was removed by the external
  high-pass.
- Symptom: Arkanoid DOH crack intro (voices 2+3 through low-pass) was
  silent. Unfiltered music (Tetris, SID_Player) was unaffected.
- Test: "sid 8580 filter passes a voice routed through it".
- Checked headless in omabox via SID output WAV (intro music present);
  SID_Player, Tetris, ARKANOI1.T64, Lemmings still produce audio.

## Current status (2026-12-31, late night: Lemmings, BA timing, drive sync)

`blood check` ok, **123/123 tests**. Pushed as `2c0c11b`.

- **VIC BA timing** (`vic.blood` `step_cycle`): BA was computed before
  advancing raster_cycle/raster_y, so it went low 1 cycle late. Now
  computed for the upcoming cycle like viciisc (incl. sprite DMA
  lookahead). A `STX $DD00` starting at cycle 9 of a badline now stalls.
- **1541 sync** (`drive.blood`, `machine.blood`): `catch_up_at` keeps a
  persistent `stop_cycles` (VICE drivecpu.c) so instruction overshoot is
  not dropped; CIA2 `$DD00/$DD02` writes catch up to `cycles + 1`
  (c64cia2.c write offset).
- Symptom: Lemmings' 2-bit fast loader corrupted bytes (black screen
  after trainer). Now: menu, Alt+N disk swap, level 1 play. Arkanoid DOH
  reaches its title.
- Tests: badline BA stall of `STX abs` (cycle 9 vs 8), catch_up phase.
  Replay self-baselines re-recorded for MusicIrq, SimpleSplits, SID_Player
  (1-cycle BA shift); not yet visually rechecked against x64sc.
- Rechecked in omabox: tetris.prg, ARKANOI1.T64, Tetris zip/TETRIS1.D64.

## Current status (2026-12-31, night: zip autostart, fliplist)

`blood check` ok, **121/121 tests** (replay hashes unchanged). Pushed as
`220e983`.

- **Zip** (`zip.blood`): Blood-native reader, EOCD search (with comment),
  central directory, local headers, stored + deflate, CRC-32, data
  descriptor; clean errors for encryption, other methods, ZIP64.
  Hand-written RFC 1951 inflate (stored, fixed, dynamic). In memory, no
  temp files.
- `-autostart`, `-autoload`, `-8`, `-cartcrt` accept `.zip`: first
  `.d64/.t64/.prg/.crt/.p00` in central directory order (case-insensitive,
  docs skipped); prints `zip: <path>: using '<name>'`.
- **Fliplist**: several `.d64` in a zip, sorted by name; Alt+N next,
  Shift+Alt+N previous (VICE keys); prints the attached disk.
- Tests: `zip_tests.blood` + `testdata/zip/` (10 tests).
- Checked in omabox: Arkanoid (T64 zip) and Tetris (D64 zip) reach titles;
  Arkanoid DOH zip verified only to the crack intro.
- Known issue: Lemmings goes black after the trainer prompts, also from
  the plain `LEMMING0.D64` (x64sc reaches the menu from disk 0), so it is
  an emulation bug, not zip. Next to investigate.

## Current status (2026-12-31, night: CIA ICR read fix, Arkanoid)

`blood check` ok, **111/111 tests** (replay hashes unchanged). Pushed as
`bf2d4a4`.

- **CIA ICR read** (`bf2d4a4`): `$DC0D`/`$DD0D` returned
  `irq_pending | irq_mask`; now returns `irq_pending & $1F` plus bit 7 when
  `irq_pending & irq_mask & $1F` is nonzero, then clears (VICE `ciacore.c`).
  Regression test in `cia_tod_sid_tests.blood`.
- Symptom: `ARKANOI1.T64` autostart, space, Esc, N, Return, N went to a
  black screen. The CIA2 NMI handler at `$F903` tests `$DD0D & $08` (SDR);
  the mask bit made a Timer B NMI look like SDR, so it ran CLRSCR with
  `$0288=0`, overwrote `$0314` and jammed.
- Rechecked in omabox: Arkanoid title, menu and story match x64sc; tetris.prg
  and TETRIS1.D64 autostart fine.

## Current status (2026-12-31, evening: 1541 drive, cartridges)

`blood check` ok, **110/110 tests** (8 replay hashes unchanged). Pushed as
`869c665`, `bb42228` (1541), `7fedffa` (cartridges) and merge `7c8472f`.

- **True 1541 drive** (`869c665`, tests `bb42228`), following VICE: drive
  6502 reusing `Cpu` (`is_drive` bus), 2 KB RAM, VICE's 1541 DOS ROM
  (`res/rom/dos1541.bin`); shared 6522 VIA core (`via.blood`); VIA1 + IEC
  wired-AND bus with ATNA XOR and ATN CA1 IRQ; VIA2 with stepper/spindle,
  GCR head (`gcr.blood`, D64 -> GCR, zone byte rates), 10-bit SYNC detector
  (a lone `$FF` data byte is not SYNC; that was the track 17 READ ERROR 23),
  byte-ready -> SO; lockstep 1.0 MHz vs PAL via 16.16 sync factor with
  catch-up on CIA2 `$DD00/$DD02` access.
- CLI: `-8 <d64>` attaches; `-autostart` handles `.d64` (LOAD"*",8,1 + RUN),
  `.t64`, `.prg`, `.crt`.
- TETRIS1.D64: `LOAD"$",8` directory matches x64sc; autostart reaches the
  title and plays. Speed 216 fps with drive vs 222 without.
- Not yet: writing back to the .d64 file, G64/NIB/D71/D81, 1571/1581,
  units 9-11, fast loaders needing sub-instruction timing.
- **Cartridges** (`7fedffa`, `cart.blood`, `cart_tests.blood`): CRT parser;
  full 32-config PLA with GAME/EXROM incl. Ultimax open-bus holes and VIC
  ROMH fetch; reset/NMI hooks; `-cartcrt`, `+cart`, `-cartreset`. Types:
  generic 8K/16K/Ultimax, Simons' BASIC, Ocean, Fun Play, Super Games,
  System 3, Dinamic, Magic Desk, EasyFlash (RAM + AM29F040 flash). Not yet:
  Action Replay, Final Cartridge (freezers).
- Synthetic 8K CRT screen matches x64sc byte for byte.
- `bloodC64.opcode_timing` needs `--timeout='bloodC64.opcode_timing=120'`
  under load.

## Current status (2026-12-31, later: VIC collisions, borders, cycle-exact)

`blood check` ok, **94/94 tests**. Pushed as `177ccc8`, `e6f99eb`,
`718c679`. Items #2, #4, #3 of the VICE parity review (in that order),
following VICE `src/viciisc/`.

- **Sprite collisions** (`177ccc8`): `$D01E` sprite-sprite and `$D01F`
  sprite-background (multicolor `%01` counts as background), per pixel for
  hires, multicolor, expanded and border sprites; clear on read, writes
  ignored; `$D019` bits 2 (MMC) / 1 (MBC) only on 0 -> nonzero.
- **Vertical scroll / borders / ECM** (`e6f99eb`): text and bitmap rows
  from VC/RC with yscroll-driven badlines (`allow_bad_lines` latched on
  line `$30`); RSEL 24/25-row vertical border flip-flop so the open
  top/bottom border trick works, combined with the CSEL side borders; ECM
  text and invalid modes 5/6/7 (black, fg mask kept); idle `$3FFF`/`$39FF`
  fetch in open borders. VIC geometry now comes from `model.blood`.
- **Cycle-exact VIC** (`718c679`): per-cycle viciisc sequencer (Phi1
  g-access, Phi2 c-access, per-cycle border flip-flops, xsmooth pipeline,
  per-cycle sprite DMA, shift and register sampling); badline (cycles
  12-54) and sprite DMA BA/AEC stealing (CPU stalls on reads while BA is
  low, writes continue); exact raster IRQ cycle; lightpen `$D013/$D014`
  and `$D019` bit 3.
- **PLA `$01` fix** (in `718c679`): LORAM/HIRAM/CHAREN bits were mapped
  wrong, so `$01=$35` did not give I/O plus RAM vectors at `$FFFE/$FFFF`.
  That broke SimpleSplits and MusicIrq.
- Demos: SimpleSplits, MusicIrq, SID_Player now match x64sc (bloodC64
  shows the full frame, so more border is visible).
- Replay hashes: unchanged by steps 1-2; all 8 re-recorded in step 3
  (cycle timing, BA stealing, sprite DMA, `$01` banking).
- Speed: about 173 fps unthrottled in omabox (5.8 ms/frame vs 20 ms PAL).
- Rechecked in omabox: tetris title scroll and bands, docs, Y bitmap,
  joystick gameplay; BASIC.

## Current status (2026-12-31, later: keyboard, RESTORE, joysticks)

`blood check` ok, **81/81 tests** (replay hashes unchanged). Committed and
pushed as `04eb5da`. Item #2 from the VICE parity review.

- **Held keys** (`machine.blood`, `keymap.blood`, `gui.blood`): host key
  down/up set and clear the 8x8 matrix using VICE's `sdl_sym.vkm` symbolic
  map (host-shifted symbols such as `"` become the C64 key plus virtual
  SHIFT; `=`, `+`, `*` are deshifted). `queue_text` is only for paste and
  autostart. Quick taps are held 120000 cycles so the KERNAL scan sees
  them; a repeated key waits, then leaves a gap so the release is seen.
- **Matrix scan**: CIA1 port A/B reads do VICE's bidirectional scan with
  ghosting, ANDed with the joystick lines.
- **Keys**: arrows are CRSR (left/up add SHIFT); F1/F3/F5/F7, F2/F4/F6/F8
  as SHIFT+; Home = CLR/HOME; Backspace/Delete = DEL; Insert = INST;
  Esc = RUN/STOP; Tab = C=; Left Ctrl = CTRL; End = left arrow;
  PgDn = up arrow; Caps Lock = shift lock; PgUp = RESTORE.
- **RESTORE**: edge-triggered NMI, combined with CIA2's NMI.
  RUN/STOP+RESTORE returns to READY.
- **Joysticks**: numpad (VICE keyset 1): KP8/2/4/6, diagonals KP7/9/1/3,
  fire KP0 or KP.; default port 2; `-joyport 1|2`; Alt+J swaps ports.
  No gamepad: `pkg/ui` does not expose gamepad events.
- **`hostkeys.c`**: Linux `pkg/ui` delivers no key-up events and printable
  keys only as text, so this wraps the Wayland `wl_keyboard` listener to
  track press and release (the original listener still runs).
- Tests: `input_tests.blood`.
- Verified in omabox: BASIC typing, cursor editing, RUN/STOP+RESTORE;
  tetris playable with the port 2 numpad joystick (fire starts the game).

## Current status (2026-12-31, later: CIA TOD, serial port, SID reads)

`blood check` ok, **70/70 tests**. Committed and pushed as `7c2a8bc`.
Item #8 from the VICE parity review.

- **CIA TOD** (`cia.blood`, `machine.blood`): BCD tenths, seconds, minutes,
  hours plus AM/PM on both CIAs, ticked from the 50 Hz (PAL) / 60 Hz (NTSC)
  power line with CRA bit 7 choosing the divider. Hours read latches until
  tenths is read; hours write halts until tenths is written; CRB bit 7
  routes writes to the alarm; an alarm match sets ICR bit 2 (IRQ on CIA1,
  NMI on CIA2). VICE 12-hour quirks included. Like VICE, reset leaves the
  clock stopped at 1 AM until tenths is written. Old 13-bit counter removed.
- **CIA serial port**: SDR output shifted out on Timer A underflows using
  VICE's delay pipeline; ICR bit 3 two cycles after the 15th underflow.
  Input mode keeps SDR; no CNT/SP source, so no input interrupts.
- **SID reads** (`sid.blood`): `$D41B` OSC3, `$D41C` ENV3, paddles `$FF`;
  write-only registers return reSIDfp's decaying bus value (0x1D00 cycles
  on 6581, 0xA2000 on 8580; reading halves the remaining time).
- Tests: `cia_tod_sid_tests.blood` (9 tests).
- Replay hashes re-recorded: the hash now includes the four TOD registers
  instead of the old counter. With TOD excluded, old and new states match
  for all 8 demos.
- Rechecked in omabox: tetris title, docs, high-score prompt, bitmap; BASIC.

## Current status (2026-12-31, later: zinc64 test port)

`blood check` ok, **61/61 tests**. Committed as `82746b7`.

- **Ported tests**: zinc64 `crates/engine/tests/cpu_timing.rs`
  (`opcode_timing`, plus page-cross cases), all six `cia1_tb123_*` Timer B
  tests from `cia_timing.rs`, `program_cia1tab` from `c64_tests.rs`, Klaus
  Dormann's functional test, replay regression from `replay.rs`, and a
  keyboard-wait test for `TestKeyboardWait.hex`. Klaus is tagged `slow`
  but takes about 2 seconds and remains in the default suite.
- **Test data**: copied from `zinc64/original` into `testdata/`:
  `data/cia1tab.prg` and `cia1tab.asm`; `bin/6502_functional_test.bin`;
  `bin/` demos `Scroll.prg`, `SimpleSplits.prg`, `SineAndGraphics.prg`,
  `KoalaShower.prg`, `FloydSteinberg.prg`, `Message.prg`, `MusicIrq.prg`
  and `SID_Player.prg`; and `bin/TestKeyboardWait.hex`.
- **Licenses**: zinc64 is GPL-3.0-or-later; Klaus Dormann's
  `6502_functional_test.bin` is GPL-3.0; the demos and keyboard listing are
  Kick Assembler examples redistributed by zinc64, whose original
  copyright remains with their authors. Per-file sources and licenses are
  in `testdata/README`.
- **CIA fixes** (`cia.blood`, `machine.blood`): timers now follow VICE
  `ciacore.c` / `ciatimer`, including start and load delays, latch-write
  behavior, Timer B cascading on the following cycle, and PB6/PB7 timer
  outputs. CIA1/CIA2 mirrors cover `$DC00-$DCFF` and `$DD00-$DDFF`. CIA
  writes are applied after the instruction's cycles, on the store cycle.
  The existing underflow test clocks 8 times for the new delays.
- **CPU fixes** (`cpu.blood`): corrected cycle counts for zero-page indexed
  loads/stores, STA (zp),Y, indexed read-modify-write, LAX zp,Y, SAX zp,Y,
  and illegal (zp,X)/(zp),Y read-modify-write instructions.
- **Replay hashes** (`replay_tests.blood`): bloodC64 self-baselines after
  400 autostarted frames, not zinc64's hashes.
- **Known demo rendering differences vs x64sc** (not fixed): SimpleSplits
  is missing the horizontal grey bands; MusicIrq is missing the red bars at
  the left and right edges; SID_Player bars may be too wide. Re-record the
  replay hashes when these are fixed.
- **cia1tab PB column**: `cia1tab_tests.blood` asserts the expected TA and
  TB columns only. zinc64's PB column has the low bits clear, whereas
  bloodC64's port B latch starts at `$FF`, so PB is not compared.
- Rechecked the release build beside x64sc in omabox: tetris title scroll
  and color bands, space to TETRIS DOCUMENTS, ESC to the high-score prompt,
  Y to the grayscale bitmap with music, and BASIC `PRINT 2+3` prints 5.

## Current status (2026-12-31, later: CPU decimal mode and illegal opcodes)

`blood check` ok, **42/42 tests**. Committed and pushed as `b0d11d3`.
Item #7 from the VICE parity review.

- **Decimal ADC/SBC** (`cpu.blood`): now per VICE `6510core.c` NMOS
  behavior. ADC: Z from the binary sum, N/V from the intermediate before
  the high-nibble fix. SBC: N/V/Z/C from the binary subtraction, only A
  BCD-corrected.
- **Illegal opcodes**: SLO/SRE/RLA/RRA now combine with A (ORA/EOR/AND/ADC,
  RRA decimal aware); DCP is DEC+CMP; ISC is INC+SBC (decimal aware);
  `$DB`/`$FB` were wrongly JAM; `$EB` is unofficial SBC. ARR binary and
  decimal flags, SBX `(A&X)-imm`, ANE `$EF` / LXA `$EE` constants,
  SHA/SHX/SHY/TAS `(high+1)` with page-cross address corruption, TAS sets
  SP, LAS, NOP variants (operand reads, lengths, cycles), exact JAM list.
  ANC/ALR/LAX/SAX already matched.
- **BRK** pushes PC+2 with B set; **`$89`** is a 2-byte NOP, not BIT.
- Klaus Dormann's `6502_functional_test.bin` (from
  `zinc64/original/bin`, run at `$0400` as a temporary test) reaches the
  success loop at `$3463`.
- Not done: VICE-style interrupt polling (IRQ sampled before the last
  cycle, branch-taken quirk); interrupts are still taken after the whole
  instruction in `machine.blood`.
- Note: the existing `dbg_tests` write to `/tmp/opencode`, which must exist.

## Current status (2026-12-31, later: tetris after high-score prompt)

`blood check` ok, **29/29 tests**. Committed and pushed as `0fe352a`.

Sequence: title, space, RUN/STOP (ESC), then Y to reset high scores.
bloodC64 showed a black screen with corrupted audio, then (after the first
VIC fix) a corrupted bitmap. Now matches x64sc: multicolor bitmap in VIC
bank 3 (`$DD00`=$C4, `$D011`=$BB, `$D016`=$F8, `$D018`=$39, screen
`$CC00`, bitmap `$E000`), same music.

- **Black screen** (`cia.blood`, `cpu.blood`, `machine.blood`): CIA
  register map was wrong (timer latches belong at `$DC04-$DC07`) and had a
  fake prescaler; CIA2 interrupts were delivered as IRQ instead of NMI;
  BIT did not set Z; taking the IRQ cleared the VIC raster flag.
- **Corrupted bitmap** (`vic.blood`): the VIC read KERNAL ROM at `$E000`
  instead of the RAM underneath (char ROM is only visible at `$1000` /
  `$9000`); the video-matrix counter advanced every raster line instead of
  once per character row (RC=7); frame start cleared the idle state, so
  the bitmap started one character row late.
- New tests in `cpu_tests.blood` and `machine_tests.blood`; fixed timer
  latch addresses in `loader_tests.blood`.
- Rechecked in omabox: space to docs, ESC to high-score prompt, title
  scroll, BASIC typing.

## Current status (2026-12-31, later: keyboard on tetris title / RMW write-back)

`blood check` ok, **27/27 tests**. Committed and pushed as `88bb12c`.

- **Space did nothing on the tetris title** (`cpu.blood`): the keyboard
  matrix was fine. The title polls `$DC01` for space in its main loop,
  while the raster IRQ handler acknowledges with `INC $D019`. A real 6502
  read-modify-write writes the original value back before the result; that
  first write is what clears the IRQ flag. bloodC64 wrote only the result
  (bit 0 clear), so the IRQ stayed pending, re-fired right after RTI, and
  the main loop never ran. Added the dummy write-back to the memory forms
  of INC/DEC/ASL/LSR/ROL/ROR and the illegal RMW opcodes, as VICE does.
  New test in `cpu_tests.blood`.
- Verified in omabox: space goes from the title to TETRIS DOCUMENTS, same
  as x64sc; BASIC typing still works. The title responds to space only.

## Current status (2026-12-31, later: smooth horizontal scroll)

`blood check` ok, **26/26 tests**. Committed and pushed as `6e8a037`.

- **Title logo motion not smooth** (`vic.blood`): `$D016` xsmooth (bits
  0-2) was ignored, so the REMEMBER logo and the line under "proudly
  presents" jumped 0/8 px instead of easing back and forth. Implemented
  fine X scroll plus CSEL (bit 3) 38-column borders; motion now moves
  1-3 px per frame with the same momentum as x64sc.
- **Red/brown dash at the left edge** (between TETRIS +DOCS and (C) 1987):
  the title writes `$D016` at cycle 62 of raster 154 to switch 38 -> 40
  columns for the next line. bloodC64 applied the pending CSEL change before
  painting line 154, exposing the xsmooth gap (x 92-98). Pending left/right
  CSEL changes now apply after the current line's border is painted, and
  the gap is filled with the xsmooth color, matching VICE.
- Verified side by side with x64sc in omabox on `tetris.prg`.

## Current status (2026-12-31, later: sprite X origin)

`blood check` ok, **26/26 tests**, lint only pre-existing warnings.
Committed and pushed as `3e89d6d`.

- **Left edge of tetris scroller bands not color-animated** (`vic.blood`
  `render_sprites`): sprites were drawn 24 px too far right. VICE puts
  sprite register X=24 at the first display pixel
  (`vicii_sprite_offset()` = `screen_leftborderwidth - 24`; PAL left
  border `0x20`); bloodC64 drew at display edge + raw X. The gradient
  sprites behind the masked text missed the first ~3 characters, which kept
  their flat text color. Now `gfx_x + sx + dx - 24` (min 68, no underflow).
  Affects all sprites, not just tetris. Verified side by side with x64sc in
  omabox on `tetris.prg`.
- Known remaining: sprite X/registers are taken at end of line, so mid-line
  sprite X changes are not split within a line (not the cause here).

## Current status (2026-12-31, later: x64sc parity — palette, line, audio)

Everything builds: `blood check` ok, **26/26 tests**, `blood lint` only
pre-existing warnings. Compared side by side with x64sc in the `bloodC64`
omabox box, both running `tetris.prg` (apps run only inside omabox, never
on the host desktop). Committed and pushed as `452e726`.

- **Palette** (`gui.blood`): was the washed 6569r5 conversion without
  x64sc's default `VICIIColorSaturation=1250` / `VICIIColorContrast=1250`
  (pepto-pal). Now uses x64sc's default even-line palette; blue
  (44,61,236) and light blue (115,133,255) match VICE exactly, yellow is
  (255,255,85) vs VICE (255,255,70).
- **Stray blue line under REMEMBER** (`vic.blood`): the title IRQ writes
  `$D018=$18` (inverted charset at `$2000`, space = `$FF`) at cycles 57–62
  of raster 106. bloodC64 applied writes landing past the right edge to the
  line just drawn; VICE applies `changes->next_line` after
  `current_line++`. Those writes now update the carried render state after
  the current line, so line 106 is clear.
- **No audio** (`sid.blood`): reSIDfp mixes the EXT-IN DC term into the
  mixer unless EXT-IN is filtered; without it the inverting mixer railed
  and only a click got through. Added when `filte` is clear. Title music
  verified with `parec` on `omabox-speaker.monitor` in an `--audio` box
  (peaks ~15–16k, rms ~4.2k); console `sid.wav` also has the music.
  (`pw-record` on that monitor recorded zeros; use `parec`.) A GUI run
  started outside the project dir has no `res/` ROMs and never reaches the
  title — not an audio bug.
- **Speed**: measured 50.12 fps (tetris title) / 50.13 fps (READY) vs PAL
  50.125 Hz with a temporary counter (removed); no pacing change needed.
  If it feels slow, rebuild (`blood build --release --opt 2`).
- **D64**: `-autostart TETRIS1.D64` does not work yet (treated as a PRG,
  garbage screen) — no 1541/IEC emulation. Use `tetris.prg` for now.

## Current status (2026-12-31, later: tetris title bands fixed)

Everything builds: `blood check` ok, **26/26 tests**, `blood build` ok,
`blood lint` only pre-existing warnings. The tetris title screen now
matches the VICE golden: all 4 text bands render as text ("PROUDLY
PRESENTS" orange, docs/highscore scroller green, "(C) 1987 BY MIRRORSOFT
LIMITED" white, red scroller). Verified in an omabox box with
`-autostart tetris.prg`. Committed and pushed as `3b88e63`.

Root causes (the earlier "unresolved" note below is resolved):

- **Sprite priority by color, not mask.** The title uses an inverted
  charset at `$2000` (space = solid $FF) with black text on black; letter
  strokes are background holes and the multicolor gradient sprites behind
  the text show through them (the user's "text acts as a mask" hint was
  right). `render_sprites` treated any pixel matching bg/border color as
  background, so black text let the sprites paint the whole band. Fix:
  per-pixel `fg_mask` in `vic.blood` with VICE `gfx_msk` rules (hires: bit
  set; multicolor: pairs 10/11; MC text uses color RAM bit 3); background-
  priority sprites draw only where the mask is clear.
- **Raster IRQ gated on `$D019` instead of `$D01A`.** The raster handler at
  `$1b72` (starts at line 0, waits for `$6a`, then `$D018=$18` and moves the
  sprites through the bands) was not run on time. Fix: latch raster pending
  on the compare line, assert IRQ when `$D019 & $D01A`; `$D019` reads return
  flags with bits 4-6 set and bit 7 = IRQ asserted; writes ack the 1 bits.
  Closed border is repainted after sprites (VICE
  `raster_line_draw_borders`), removing sprite bars in the right border.
- **CIA `$DC0D` write replaced the mask.** Bit 7 set now enables the written
  bits, bit 7 clear disables them (`ciacore.c`). The title writes `$01` to
  disable the timer IRQ; previously that enabled it and the timer IRQ ran
  the raster handler at drifting lines (~70% of frames broken).
  `loader_tests.blood` timer test now enables with `$81` and checks `$01`
  disables.

Known remaining (not visible on this screen): idle-line foreground mask is
left clear; xsmooth does not shift graphics. REMEMBER clipped at the left
is the logo's own scroll (golden shows the same). A thin blue line under the
REMEMBER logo in the bloodC64 render is worth comparing against VICE.

## Current status (2026-12-31, end of session)

Everything builds: `blood check` ok, **26/26 tests**, `blood build` ok.
GUI boots to `READY.`, typing/paste/Ctrl+C/V work, SID audio plays.
The tetris title screen (`tetris.prg` from `C64Games/` run via
`-autostart`) renders: `REMEMBER` logo (hires bitmap, still clipped at
the left edge), the 4 text bands, and `ONCE UPON A TIME…` hires logo.
The 4 text bands are still broken (see the 2026-12-31 unresolved note
below). GUI/console verified in the `bloodC64` omabox box.
Recent work, committed and pushed to `main` (`06daae8`):

- **Raster-scheduled register changes** (`vic.blood`, uncommitted
  before `06daae8`): `$D011`/`$D016` (mode, fg) and `$D018` (screen/char
  base) schedule `FgChange`s at char_x; `$D020` schedules border
  changes; `$D021..$D024` (bg color + idle/xsmooth) schedule `BgChange`s
  at pixel position; `$D019` IRQ/R flag bits unchanged. Render-time
  state (`render_mode`, `render_idle_bg`, `render_xsmooth_color`,
  `render_bg_color`, `render_border`, `render_screen_base`,
  `render_char_base`) is carried across lines and updated at end of line
  (VICE raster-changes model: changes at position 0 apply at the start
  of the next line). During the line, changes are applied per-segment
  in `render_text_line`; fg/bg/border lists are insertion-sorted by
  position before the pixel loop (position-0 merges from `next_line_*`
  at line start).
- **Full sprite rendering** (`vic.blood` `render_sprites`, rewritten):
  hires + multicolor sprites; `x_exp` (48px, 2px per logical px) /
  `y_exp` (42 lines, data_line = line/2); `$D010` x-position MSB;
  hires: 24 logical 1-bit px (3 bytes/line, MSB-first); MC: 12 logical
  2-bit px (3 bytes/line; 2px per logical normal, 4 when x-exp;
  transparent=0, 1=$D025 mc_color1, 2=sprite's own color $D027+n,
  3=$D026 mc_color2). Sprite pixels are drawn at gfx offset (x 92..412),
  clipped to the frame. Priority: sprite behind text (priority bit set,
  `$1B` n) only draws where the frame holds a background/border color
  (text ink hides it); foreground sprites draw over the line.
- Removed the temporary per-line debug `eprintln` and the
  `needs { std.sys.Stdio }` plumbing it added in `vic.blood` /
  `machine.blood` / `gui.blood`.

Unresolved (known bug, NOT yet fixed): the 4 text bands of the tetris
title screen render as horizontal pink/yellow/white/green gradient
stripes instead of the actual text lines ("PROUDLY PRESENTS" (orange),
"RIS +DOCS +HIGHSCORE SAVER" (green), "(C) 1987 BY MIRRORSOFT" (white),
"NOSTALGIA…" (red), black background — per VICE golden screenshot).
The REMEMBER and ONCE UPON A TIME hires-bitmap logos render, and the
REMEMBER logo is still clipped at the left edge (R cut off). Suspects:
the band region is being rendered in the wrong mode (hires bitmap vs
standard text), the band text lines are not standard text (user hint:
"i believe the text bands act as masks for the bands"), or raster
state carries across the wrong lines. Compare VICE golden
(`/tmp/golden-screen.png`) vs current render (`/tmp/blood-box5.png`).
Not committed work to be undone — `06daae8` contains the changes.

## Current status (2026-12-29, end of session)

Everything works: `blood check` ok, **26/26 tests**, `blood build
--release --opt 2` ok. GUI boots to `READY.`, typing/paste/Ctrl+C/V work,
SID audio plays live via `pw-cat`/`sid.fifo` (GUI and console). Recent
fixes, all committed and pushed to `main`:

- **SID envelope LFSR feedback** (`dec9641`): the extra `<< 1` put the
  feedback in bit 15 instead of bit 14, making the LFSR cycle with period
  30 so `env` stayed at 170 forever and every voice output was constant
  DC (only a click when `$D418` set the volume). reSIDfp form:
  `((lfsr << 14) ^ (lfsr << 13)) & 0x4000`.
- **CIA TOD alarm latch** (`64e3bba`): CIA2's TOD alarm is 0 (KERNAL
  never sets it) with mask 127. The TOD counter wraps at 8191 → 0 every
  8192 increments (~137 s), setting interrupt flag bit 0x10. The IRQ
  handler only reads `$DC0D` (CIA1) — there is no `LDA $DD0D` anywhere
  in the KERNAL — so CIA2's flag never cleared, IRQ re-fired after every
  `RTI`, and the CPU spun in the handler forever, freezing BASIC mid-`POKE`
  and leaving the SID at the last (low) frequency playing continuously.
  Fix: clear bit 0x10 when the TOD counter increments past the alarm.
- **+ / * keys** (`00beeb4`): deshift keys per VKM; `queue_text` presses
  (5,0)/(6,1) unshifted, not LSHIFT around them.
- **Cycle accuracy** (`625107b`): branch 3/4, IZY 5/6, `BIT` imm 2,
  JAM `0xFF` removed, ARR carry from bit 6, CRB one-shot bit, SID noise
  LFSR feedback `<< 1`.
- **`examples/sinewave.prg`** (`df00bbc`): tokenized from `sinewave.bas`.

## Current status (2026-12-28, end of session)

Everything works: `blood check` ok, **20/20 tests**, `blood build
--release --opt 2` ok, `-console -limitcycles 19656` exit 0. GUI on
`special:agent` shows the periwinkle border / medium-blue display /
light text, `READY.` with no click, typing (incl. quotes, backspace),
Ctrl+V / middle-click paste with auto-`LIST`, Ctrl+C copy, and a
cursor blinking at the real KERNAL rate (~1.33 s per toggle). The
history below (blank blue screen, `@` screen, init stall) is all
resolved — see the dated fix sections from "Fixed (2026-12-28,
later session)" onward.

## Objective

- Port VICE (https://vice-emu.sourceforge.io) to Blood:
  clone the original to `/home/jsauer/Data/Development/Blood/vice/original`,
  create the Blood project `bloodC64` at
  `/home/jsauer/Data/Development/Blood/vice/bloodC64`, matching CLI flags,
  output format, GUI and exit codes; full port including GUI, VIC, SID and
  peripherals; `blood check`, `blood test`, `blood build` pass; binary
  output identical to the original.
- Do NOT use Copper64 as a template — Blood implementation from scratch,
  solely based on the VICE original.
- Fix GUI: when running `bloodC64` a window opens but is all black, then a
  Hyprland modal dialog says the application is not responding.
- Then: blue screen full of `@` symbols (usually means something wrong
  loading the ROM files) — fix so the C64 screen shows the BASIC prompt /
  `READY.`.

## Requirements / constraints

- Read the Blood skill / `blood guide` completely before writing code;
  Blood is newer than training, not Rust — trust `blood guide` and the
  skill over instincts.
- Blood installed via mise on Omarchy Linux; consult the Omarchy skills
  for additional info.
- Port tests too, or write Blood tests covering the same cases.
- Note anything unportable / done differently, and why.
- Match original behavior: same CLI flags, same output format, same GUI
  as close as possible, same exit codes.
- GUI must actually display the C64 screen (not all black, not
  `@`-filled) and not hang / freeze the window manager.

## Decisions

- Original source: VICE 3.11 tarball from SourceForge
  (`https://downloads.sourceforge.net/project/vice-emu/releases/vice-3.11.tar.gz`,
  14.50M), extracted to `/home/jsauer/Data/Development/Blood/vice/original`
  with `--strip-components=1`. GitHub `VICE-Team/vice.git` is 404;
  SourceForge SVN/git URLs are not git repos; `VICE-Team/svn-mirror` HEAD
  `6dab92f1876372341766a205a01423cefd4ae2b5`.
- Focus: main binary `x64sc` (C64), not all VICE machines yet.
- Planned Blood architecture (from scratch, not Copper64):
  `cpu.blood` fetch-decode 6510 taking `Machine` directly,
  `machine.blood` PLA/Bus, `vic.blood` line raster, `sid.blood` native,
  `cia.blood`, `loader.blood` PRG/P00/TAP/D64/CRT, `gui.blood` `pkg/ui`,
  `main.blood` CLI.
- Package: name `bloodC64`, namespace `bloodC64`, entry `bloodC64.main`
  (see `package.blood`; deps `ui` + `ui.app`, version `3.11`).
- ROMs: PAL rev 3 set copied to `res/rom/` —
  `kernal-901227-03.bin` → `kernal.bin` (8192 B),
  `basic-901226-01.bin` → `basic.bin` (8192 B),
  `chargen-901225-01.bin` → `chargen.bin` (4096 B);
  defaults in `main.blood`; `-kernal`/`-basic`/`-chargen` override.
- GUI Tick: at most one `Machine.run_frame` per Tick, resync
  `next_frame_at_ns` to the wall clock (a catch-up loop can never
  terminate: one frame costs ~50 ms real vs 19.95 ms emulated).
- VIC bank: selected by CIA2 port A bits 0–1 inverted
  (VICE `c64cia2.c` `store_ciapa` / `vicii_set_vbank`), NOT by `$D018`
  bits 0–1; chargen ROM mapped where `(cpu & 0x7000) == 0x1000`
  (VICE `vicii_set_chargen_addr_options(0x7000, 0x1000)`).

## Work state — completed

- Read Blood guides: `blood guide`, `std`, `language`, `ownership`,
  `effects`, `ui`, `testing`, `packages`, `traps`, `style`; Omarchy
  skill; Copper64 reference (only to discard it).
- Cloned/extracted VICE 3.11 to `/home/jsauer/Data/Development/Blood/vice/original`;
  built the original `x64sc` at `original/src/x64sc` (SDL2 UI,
  20,053,048 B, built 2026-12-27 21:59).
- Verified original CLI: `-version`/`--version` → `x64sc (VICE 3.11)`
  exit 0; `-help`/`-h` → 1984-line list, exit 0; `-bogus` →
  `Unknown option '-bogus'.` exit 255; `-console -limitcycles 1000`
  without ROMs → exit 0.
- Captured full help to `/tmp/opencode/x64sc-help.txt` (1984 lines).
- Studied key VICE constants: PAL 985248 Hz, 63 cycles/line, 312 lines,
  19656 cycles/refresh; NTSC 1022730 Hz, 65/line, 263 lines; VIC-II PAL
  504×312 / NTSC 520×263 framebuffer, display area x 92..412, y 51..251
  (320×200, 40×25); palette `vicii_palette_6569r5` YUV in
  `src/vicii/vicii-color.c`; models in `src/c64/c64model.c`; PLA in
  `src/c64/c64memsc.c`; CPU in `src/6510core.c`; VIC in
  `src/vicii/vicii.c`; SID in `src/sid/sid.c`; D64 in
  `src/diskimage/diskimage.c`.
- Extracted keyboard matrix from
  `data/C64/sdl_sym_us_pi_4-500_bmc64.vkm` (keysym row column).
- `blood new` created `bloodC64` (Blood 0.0.25); `blood pkg lock`
  verified deps `ui` + `ui.app`.
- Wrote from scratch: `model.blood`, `cpu.blood`, `cia.blood`,
  `sid.blood`, `vic.blood`, `machine.blood`, `keymap.blood`,
  `loader.blood`, `gui.blood`, `main.blood`, `cpu_tests.blood`,
  `machine_tests.blood`, `loader_tests.blood`, `NOTES.md`.
- `blood check` ok; **`blood test` 17/17 pass** (16 real tests + 1 debug
  test, `dbg_tests.blood`); `blood lint` warnings only;
  `blood build` → `./bloodC64` (1,414,904 B, built 2026-12-28 00:25).
- CLI diff: `-version` → `bloodC64 (VICE 3.11)` exit 0; `-help` 223
  lines exit 0 (C64 subset); `-bogus` exit 255;
  `-console -limitcycles 19656` exit 0 (with and without ROMs).
- Fixed `u8` overflow traps: `push`/`pull`/`sp` wraps, and
  `INX`/`INY`/`DEX`/`DEY`/`INC`/`DEC` wrap (`cpu.blood:230` was
  `cpu.x + 1`); `-console -limitcycles 19656` with real ROMs now exits 0.
- GUI window opens: `timeout 3 ./bloodC64` → exit 124 (window was open,
  killed by timeout).
- Fixed GUI hang: `gui_on` `.Tick` catch-up loop ran frames until
  `wall < next_frame_at_ns`, but one `run_frame` costs ~50 ms real
  (6510 core ~390k cycles/s in Blood native codegen), so `wall` always
  advanced past `next`; the loop never terminated, the event loop never
  returned, Hyprland Wayland ping timed out. Fix: run at most one frame
  per Tick and resync `next_frame_at_ns = wall + frame_ns`.
- Fixed `op_cmp`/`AXS` underflow (`reg - v` traps when `reg < v`):
  `diff = (reg.to_u64() + 256 - v.to_u64()) & 0xff`.
- Fixed no-argument path loading empty ROM vectors: `main.blood` now
  loads `res/rom/basic.bin`, `kernal.bin`, `chargen.bin` via
  `load_if_exists` like the flag path.
- Cut blocking warmup in `gui_main` from 150 to 20 frames (window opens
  in ~1 s instead of ~7.6 s).
- Reverted `Vic.tick` move-by-value experiment (alias fights:
  `view_escapes`, `use_after_move`); kept working `m.vic.clone()`
  version — it was not the bottleneck (commenting out
  `render_text_line`/`Cia.clock`/`Sid.clock` still 0.51 s for 196560
  cycles).
- Fixed `@` root cause in `vic_read` (`vic.blood`): old code used
  `vic_bank_base = (3 - (regs[0x18] & 3)) * 16384` → screen `$0400`
  read from CPU `$C400` (zeros → code 0 → `@`). New code (lines 60–72):
  `cpu = ((~m.cia2.port_a & 3).to_u64() * 16384) + addr`, chargen when
  `(cpu & 0x7000) == 0x1000`, else RAM/BASIC/KERNAL by CPU address.
- Verified VIC fix: 300-frame debug test passes — `$D018 == 0x14`,
  `$D011` bit 4 set, `$0400 == $20`, `$0401 == $20`, frame pixel at
  y=60, x=100 is bg 6. GUI screenshot after fix changed: blue 218,966 px
  / light-blue 317,398 px (was 127,893 / 408,471) — display area now
  drawn, not just border.
- Verified individual `Machine.step` calls advance PC/cycles normally
  (20-step trace: PC 64740→64950, cycles 2→73, steps 2–6).
- `Machine.run_frame` advances exactly 19659 `total_cycles` per frame
  (verified, 3 frames + 1).
- `$FD50` RAM test exits: `LEFT fd50 range at step=560771 pc=65069`
  (`$FE2D`), `$0282 == 8`, `$0288 == 4`, `c2` walks pages 4→59 in
  200k steps (~4000 steps/page, ~3 cycles/step). So init passes that
  stage in ~86 frames.

## Active — init stall, blank blue screen (RESOLVED, see below)

After 600 frames: `$2D == 0`, `$2E == 0`, `$0480 == 32` (space),
PC `58591` (`$E4BF`, `$AA` padding), `$D018 == 20` (0x14),
`$D011 == 155` (0x9B), `$D020 == 14`, `$D021 == 6` — KERNAL/BASIC init
still running, `READY.` never prints.

Evidence (last debug runs):

- Frame-boundary PC trace (frames 0–29) cycles only `$FD33` (64885) –
  `$FD5B` (64918), `sp == 253`, `p == 37/39`, `d019 == 0`, `pend == 0` —
  CPU appeared stuck in `$FCEC → $FDA3 → $FD50 → $FD15 → $FD33 → $FD45
  → $F70A → $FFCC → $ED9C` chain, but never showed `$ED9C`–`$EDA8`
  (the `$DC0D` bit 1 wait). Later shown to be the slow `$FD50` test
  (560,771 steps), not a hard stall.
- After 4M steps: PC cycles `$EA1A` (59914), `$E4BD` (58589),
  `$E5CA` (58706), `$E4BF` (58591); `$2D`/`$2E == 0`; `dc0d == 1`
  (irq_pending bit 0), `dc0f == 8` (CRB bit 3 set, timer B gated by
  timer A underflow); never reached `$E394`.
- 20k-step histogram at step 900k: dominant PCs `$E4DA`/`$E4DD`/`$E4DF`
  (2171 each) and `$EA07`/`$EA0A`/`$EA0C`/`$EA0E`/`$EA0F` (2171 each) —
  the `$E9FA`/`$EA02` clear loop (`LDY #$27`, `JSR $E9F0`, `JSR $EA24`,
  `JSR $E4DA`, `LDA #$20`, `STA ($D1),Y`, `DEY`, `BNE -10`), called
  ~68×; `$E9F0` count 56; `$E5CD` area count 54. `$EA87` (60039),
  `$EAF0` (60176), `$F69B` (63643) never appear in the histogram.
- After 900k steps: `c6=0 cc=12 ce=0 cf=0 0287=0 028a=0 028f=72
  0290=235 d3=0 f3=128 f4=218`.
- PC sequence (200 steps after 900k): `$EA1A`/`$EA0A`/`$EA0C`/`$EA0E`/
  `$EA0F` + `$E4DA` repeated, then `$EA11`, `$E5CB`, `$E5CC`, `$E5C8`,
  `$E9F0`, `$EA24`, `$EA07` loop again.

Suspects (KERNAL disassembly, verified from `res/rom/kernal.bin`):

- `$E5CA` loop: `JSR $E716; LDA $C6; STA $CC; STA $0292; BEQ -9`
  (`$E5CD` target) — loops until `$C6 != 0`. `$C6` is set only by
  `$EAF0` (`$EB40` `STX $C6`, reached via `$EA87` IRQ handler →
  `JMP ($028F)` = `$EB48` → `JMP $EB76` → `JMP $EAE0` → fall-through
  `$EAF0`) or by `$E5F1` (`STX $C6`, X=9, in the `$E5CA` loop itself
  after `CMP #$83`).
- `$E716 → $E684 → $E6B6 → $E8B3 / $E8EA / $E6C4 → $E87C → $E56C →
  $E9F0 → $EA24 → $EA2A → $FFEA ($F69B) → $EA87` chain should set
  `$C6` via `$EAF0`, but `$EA87`/`$EAF0` never appear in the histogram.
- `$E5C8` is `CLC; RTS`; `$E5CA` loop is entered by fall-through from
  `$E5B4`'s `RTS`? (no `JSR $E5CA` / `JMP $E5CA` exists) — entry
  mechanism still unclear.
- `$E9FA` is entered by fall-through from `$E9F0`'s `RTS`? (no
  `JSR $E9FA` exists) — entry mechanism still unclear.
- `$FD15` entry `Y` value (loop `TYA, DEX, CPX #$15, STA $0259,Y,
  BNE -6`); `$B8`/`$BA`/`$B9` set from `$0259/$0263/$026D` table;
  `$FD50` `STA $0259,X`; `$EAF0` writing `$DC0F` (CRB bit 0) /
  `$DC04/$DC05` (timer B latch) via `$E5C8`/`$E9F0`/`$E684`/`$E6C4`;
  CIA1 timer B never underflowing so `$ED9C` (`LDA $DC0D, AND #$02,
  BNE +10, JSR $EEA9, BCS -12`) waits forever.
- `Cpu.step` `RTS` (`0x60`) / `JSR` (`0x20`) return-address handling
  (push `pc-1` high-then-low; pull low-then-high + 1) and `addr_izy`
  (`0xB1`/`0x91`/`0xD1`, pointer high byte from `((zp+1) & 0xff)`).

KERNAL cold-start chain (verified):

- `$FCE2` (`LDX #$FF, SEI, TXS, LDA #$20, STA $02FD, LDA #$03,
  JMP ($8000)`) → `$FD02` (`LDX #$05, LDA $FD0F,X, STA $03FD,X …`)
  sets `$8000` from `$FD0F` table → BASIC `$A000` → `JMP ($A000)`
  → `$FCEC` (`JMP ($8000), JSR $FDA3, JSR $FD50, JSR $FD15,
  JSR $FF5B, CLI, JMP ($A000)`) → `$FF5B` → `$E518` → `$E5A0`
  (copy `$ECB8`→`$CF00`) → `$E5C8` (compute `$0276..$028C`) →
  `$EAF0` (write `$DC00..$DC0F`) → `$ED9C` waits for CIA1 `$DC0D`
  bit 1 (timer B underflow).
- Vectors: reset `$FFFC` = `$FCE2`, IRQ `$FFFE` = `$FF48`;
  `$D018 == 0x14` means screen at VIC `$0400`, chars at VIC `$1000`
  (chargen ROM).
- `$FD70` RAM test: `LDA ($C1),Y / TAX / LDA #$55 / STA ($C1),Y /
  CMP ($C1),Y / BNE +15 / ROL A / STA ($C1),Y / CMP ($C1),Y /
  BNE +8 / TXA / STA ($C1),Y / INY / BNE -24 → $FD6A / BEQ -28 →
  $FD6A`; `$FD6A` = `STA $C2 / INC $C2 / LDA ($C1),Y`; exits on CMP
  mismatch to `$FD8C` (`CLC, JSR $FE2D, LDA #8, STA $0282, LDA #4,
  STA $0288, RTS`).

## Fixed (2026-12-28, later session)

Two bugs, both in the CPU/IRQ path (not the ROMs, not `$FD15`, not `$EAF0`):

1. **IRQ dispatch pushed `p | 0x30` (B=1)** in `Machine.step`
   (`machine.blood:184`). `$FF48` reads the pushed status, sees bit 4
   set, and takes the BRK vector `$0316 → $FE66` instead of IRQ
   `$0314 → $EA31`. Every IRQ re-ran `FD15/FDA3/E518` and
   `JMP ($A002) → $E37B`, so `$E38B`/`$A474`/`$A644` never ran and
   `READY.` never printed. Fix: `(m.cpu.p & 0xef) | 0x20`.
2. **Missing `BIT` arm** (`0x24` zp / `0x2C` abs / `0x89` imm) in
   `cpu.blood`. `BIT $66` at `$BDE1` fell to `_ => cycles = 2`, so PC
   advanced by 1 and the operand byte `0x66` (ROR zp) then `0x02`
   (JAM) executed as opcodes, jamming the CPU at `$FF48`.

Verified: 3M-step trace — `E422`, `A644`, `E38B`, `A474`, `A483` hit;
`$2D=3`, `$2E=8`; banner + `READY.` at `$04C8` (`18 5 1 4 25 46`);
`blood check` ok, 17/17 tests, `blood build --release --opt 2` ok,
`-console -limitcycles 19656` exit 0; GUI screenshot after ~15 s shows
light-blue border, blue display, `**** COMMODORE 64 BASIC V2 ****`,
`64K RAM SYSTEM  38911 BASIC BYTES FREE`, `READY.` (window at absolute
`[4312, 1038]`, 841×1390; DP-4-local crop `841x1390+872+38`).

## Relevant files

- `/home/jsauer/Data/Development/Blood/vice/bloodC64/vic.blood`:
  `vic_read`, `vic_bank_base` (removed), `render_text_line`,
  `render_sprites`, `Vic.tick` — `@` fix lives here.
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/machine.blood`:
  `Machine.step`, `Machine.run_frame`, PLA, keyboard queue, IRQ dispatch.
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/cpu.blood`:
  6510 core (`Cpu.step`, `op_cmp`, `AXS`).
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/cia.blood`:
  CIA ports/timers/TOD — timer B underflow drives `$ED9C` wait.
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/gui.blood`:
  `gui_paint`, `gui_draw`, `gui_on`, `gui_main` — Tick loop + 20-frame
  warmup.
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/main.blood`: CLI,
  ROM defaults `res/rom/*.bin`, no-args path.
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/dbg_tests.blood`:
  current debug test is `"debug seq"` (900k steps, dump 200 PCs +
  `c6/cc/ce/cf/0287/028a/028f/0290/d3/f3/f4` to `/tmp/opencode/seq.txt`).
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/res/rom/`:
  `kernal.bin`, `basic.bin`, `chargen.bin` (copied from VICE `data/C64/`).
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/bloodC64`: built
  binary (1,414,904 B, 2026-12-28 00:25).
- `/home/jsauer/Data/Development/Blood/vice/bloodC64/NOTES.md`:
  unportable/simplified list (help subset, no reSID/1541, line-based
  VIC fetch, flat 60 Hz TOD, SID sampling not played).
- `/home/jsauer/Data/Development/Blood/vice/original`: VICE 3.11 source
  (extracted tarball).
- `/home/jsauer/Data/Development/Blood/vice/original/src/x64sc`: built
  original binary.
- `/home/jsauer/Data/Development/Blood/vice/original/src/vicii/vicii.c`:
  `vicii_update_memory_ptrs`, `vicii_set_vbank`, chargen mask
  0x7000/0x1000.
- `/home/jsauer/Data/Development/Blood/vice/original/src/c64/c64cia2.c`:
  `store_ciapa` — vbank = `(~byte) & 3`.
- `/tmp/opencode/x64sc-help.txt`: original `-help` capture (1984 lines).
- Debug dumps: `/tmp/opencode/dump.txt`, `pc*.txt`, `pc2_*.txt`,
  `pc3_*.txt`, `st_*.txt`, `trace.txt`, `trace2.txt`, `hist.txt`,
  `seq.txt`, `spf.txt`, `fd70.txt`, `vec.txt`.

## Important context

- Blood 0.0.25 via mise (`~/.local/share/mise/shims/blood`);
  `blood guide list` topics: overview, std, language, ownership,
  effects, bytes, packages, concurrency, testing, ui, perf, ffi,
  style, naming, traps, upgrading.
- VICE `-version` prints `x64sc (VICE 3.11)` (version from
  `src/version.h` / configure.ac `vice_version_major=3, minor=11,
  build=0`); `-help` prints `\nAvailable command-line options:\n\n`
  then `%s %s\n\t%s\n` per option.
- Original build needed shims: `dos2unix`, `xa`, `xa65` in
  `/tmp/opencode` on PATH, configure
  `--disable-pdf-docs --disable-html-docs --enable-sdl2ui
  --disable-gtk3ui --disable-sdlui --disable-ffmpeg
  --disable-network --disable-hvsc --disable-printer`, then
  `make -j$(nproc)`.
- PLA (from `c64memsc.c`): `$01` BANK bits: `$A000-$BFFF` BASIC if
  LORAM+HIROM, `$D000-$DFFF` chargen if CHAREN=1 & LORAM=0 else IO,
  `$E000-$FFFF` KERNAL if HIROM; writes to `$D000-$DFFF` go to RAM
  unless BANK bit1=1.
- VIC display: PAL normal first/last displayed lines 0x10/0x11f,
  left/right border width 0x20; NTSC normal 0x1c/0x112, border 0x20.
- `ui.app.run` signature: `run(title, w, h, move state, draw, on)`;
  `on` is `(mut S, move Msg, mut ui.Cmds<Msg>) -> ()` and must return
  `()` (cmds mutated in place, not returned).
- `bloodC64` GUI: `gui_main` runs 20 `Machine.run_frame` warm-up
  frames, then `ui.app.run("bloodC64", 640.0, 480.0, ...)`; `gui_on`
  `.Tick` runs at most one frame, reschedules with
  `ui.Cmds.after(..., 4000000, .Tick)`.
- Test timeouts: 600 frames takes ~30 s (50 ms/frame); use
  `--timeout='bloodC64.debug ...=90'` for long tests; `blood test
  'bloodC64.debug ...'` filter needs exact name after `blood test`
  (query-v2 refused otherwise).
- Screenshot: window class `bloodc64`, size `846x688`, absolute
  position `[6022, 1740]` on DP-4 (3440×1440 at offset 3440,1000);
  `grim -o DP-4` captures that monitor only, so crop
  `846x688+2582+740`.
- Debug-print plumbing gotchas: `let mut` removed (use `let`);
  no `u8.to_char`; `std.num.to_hex` doesn't exist (`std.text.to_hex`
  returns `Vec<u8>`); `str` has no `+` (interpolate `"${line} ${c}"`);
  test `eprintln` output is swallowed — write to `/tmp/opencode/*.txt`
  with `std.sys.write_text` instead.
- File timestamps at session end: `cpu.blood` 2026-12-28 00:05,
  `machine.blood` 00:04, `vic.blood` 00:22, `gui.blood`/`main.blood`
  00:08, `bloodC64` binary 00:25, `dbg_tests.blood` 01:24 (test-only,
  binary not rebuilt after it).

## Typing fix (2026-12-28, continued)

- Root cause was NOT `0xB1` (LDA `($zp),Y` — `addr_izy` was correct;
  changing it to `addr_izx` broke `$FD15`). It was `io_read` in
  `machine.blood`: `$DC00`/`$DC01` had row and column swapped.
  VICE `c64cia1.c` `read_ciapb`: port-A low bit = row, cleared
  port-B bit = column; `read_ciapa`: port-B low bit = column,
  cleared port-A bit = row. `KeyMap` entries are already VKM
  `(row, column)` and were correct.
- Fix: swap the two loops in `io_read` `$DC00`/`$DC01`.
  Also: `0xA1` (`($zp,X)`) cycles 4 -> 6 (and same for `0x01/21/41/
  61/C1/E1`, `STA 0x81` -> 6, `STA 0x8D` -> 4).
- Verified: `debug kbd9` `EB26` now `a=65` (was 82); `debug kbd5`
  CR scan `$0277=13, $CB=1, $C6=1`; `debug kbd7` (A then CR, 30
  frames each) `$0200=65 0` (`"A\0"`), screen row 6 = `1` ('A'),
  `READY.` intact; `trace9` banner + `$2D/$2E=3/8`.
- `blood check` ok, 17/17 tests, `blood build --release --opt 2`
  ok, `-console -limitcycles 19656` exit 0. `dbg_tests.blood`
  restored from `/tmp/opencode/dbg_tests.bak`.

## Typing speed / quotes / DEL (2026-12-28)

- Slow: `Machine.step` cloned the 157KB VIC framebuffer every cycle
  (3GB/frame). Refactored `Vic.tick`/`render_*`/`vic_read` to take
  `mut m: Machine` only (no separate `vic` param). 300 frames:
  17.3s -> 2.1s. GUI Tick repaint 4ms -> 16ms.
- `"` (34): missing from KeyMap; shifted chars need LSHIFT held so
  KERNAL `$028D` picks `$EBC2` table. `queue_text` now queues shift
  (row 1, col 7) around shifted chars (33-126 set from VKM).
- Backspace/Delete: `queue_text` dropped `c<32` (so `"\x08"` never
  queued). Now any `map_char` char queues down/up; 127 -> (0,0) DEL;
  GUI `.Delete` -> `"\x7f"`.
- Verified: `A"B\r` -> `$0200=65 34 66 0`, screen `1 34 2`;
  `AB` + `"\x08"` + CR -> `$0200=65 0`, screen `1`.
  `blood check` ok, 17/17, build ok, `-console -limitcycles 19656` exit 0.

## Paste BASIC source (2026-12-28)

- `tokenize.blood`: `BasicTokenize.to_prg` — ASCII -> .prg ($0801,
  link/line LE, $00 terminator). Keywords -> tokens $80-$CF from
  BASIC ROM table at $A09E (last char |0x80); operators + - * / ^ > = <
  -> $AA-$AE/$B1-$B3; lowercase -> PETSCII +96 ($C1-$DA), uppercase
  unchanged; quoted strings/numbers/REM/DATA tails verbatim PETSCII.
  Word-boundary rule (TOTAL != TO), FN allows letter, TAB(/SPC(/
  PRINT#/INPUT# longest-first.
- `Machine.paste_basic` tokenizes + `load_prg`. Bug found: `load_prg`
  set `$2B` = high byte of load address; `$2B/$2C` is BASIC start
  (low/high) -> start became $0808. Now `$2B/$2C` = load address,
  `$2D/$2E` = end. (machine_tests.blood updated.)
- GUI `.Text` with len>1 and first non-blank char a digit ->
  `paste_basic` (tokenize + load), else `queue_text` typing.
- Verified: paste `10 PRINT "HI"` / `20 END`, `RUN` -> HI printed;
  paste 4-line program, `LIST` -> all 4 lines detokenized correctly.
  20/20 tests (3 new tokenize), check ok, build ok, console exit 0.

## GUI paste (2026-12-28)

- Root cause: `on_input` `.Text` only fires on typing/IME commits.
  Ctrl+V is a `Key` chord; pkg/ui only handles paste for focused
  `TextField`s (`EditKey.Paste` -> `field_paste`), never for a plain
  `stack` node. So paste did nothing.
- Fix in gui.blood: `.Key { .Char 'v' }` with ctrl/cmd, or middle
  click, -> `GuiMsg.Paste`; `gui_on` reads
  `ui.engine.host_clipboard_read(s.host_handle)` and routes through
  `handle_pasted_text` (numbered -> tokenize + load .prg, else type).
- `gui_main` opens window by hand (`Window.open` + `Scene.new` +
  `sh.run_with`) to keep `host_handle`; `gui_on` returns
  `ui.Cmds<GuiMsg>`. 20/20 tests, check ok, build ok, console exit 0.

## Black-until-focus + live paste test (2026-12-28)

- Root cause: `.Tick` chain only starts on an `.On` event (mouse
  focus); `RunDriver` only re-draws on a `Rebuild` or a due
  `Cmds.after` timer, so the first `gui_draw` (black, cold start
  incomplete) blocked in `poll_window` until a click.
- Fix in gui.blood: `GuiState.machine`/`next_frame` behind
  `Shared<Mutex<...>>` so `gui_draw` (view borrow) advances the
  machine itself; `gui_main` runs the `RunDriver` loop by hand
  (state is linear, `run_with`/`run_app` need `Discard`) and seeds
  `scene.later` with a `Later { due_ns: 16000000, msg: .Tick }` —
  scene time, not wall clock (`rebase_clock` anchors it on the
  first host `EV_TICK`).
- Live test on special:agent: `READY.` appears with no click
  (CPU 6.8% vs 0.2%); `wl-copy examples/sinewave.txt` + middle
  click pastes, `LIST` shows all 9 lines, `RUN` draws the sine
  wave. Note: `omarchy agent computer key`/`type` need
  `python-gobject` from system python3.14 — prepend `/usr/bin`
  (no mise shims) to `PATH`. 20/20 tests, check ok, build ok,
  console exit 0.

## Ctrl+C / Ctrl+V / middle-click paste (2026-12-28)

- Ctrl+V and middle-click already worked (verified: `hyprctl eval
  'hl.dispatch(hl.dsp.send_shortcut({mods="CTRL", key="V"}))'`
  pastes; `click --button middle` pastes) — but `omarchy agent
  computer key ctrl+v` is intercepted by the computer daemon
  itself ("ctrl+v pastes the person's clipboard"), so use
  `send_shortcut` for a real Ctrl+V. Ctrl+C did nothing: no
  clipboard write existed.
- Fix in gui.blood: `GuiMsg.Copy` on Ctrl/Cmd+C; `gui_on` reads
  the 25 rows of screen RAM at $0400 (PETSCII -> ASCII, trailing
  spaces trimmed, blank rows skipped) and writes them with
  `ui.engine.host_clipboard_write(s.host_handle, text)`.
- Live test: Ctrl+C after `LIST` put the banner + listing into
  `wl-paste`; Ctrl+V and middle-click both pasted `sinewave.txt`
  and `LIST`/`RUN` worked. 20/20 tests, check ok, build ok,
  console exit 0.

## Auto-LIST after paste (2026-12-28)

- Pasting a .prg was invisible: the screen stayed at `READY.`
  until the user typed `LIST`. Fix in gui.blood:
  `handle_pasted_text` now returns true when a .prg was loaded,
  and the `.Paste` and `.Text` arms in `gui_on` queue
  `LIST\n` through `queue_text` in that case only (plain text
  pastes still type as keystrokes).
- Live test: middle-click and Ctrl+V paste of `sinewave.txt`
  each auto-printed the full listing with no typing. 20/20
  tests, check ok, build ok, console exit 0.

## Cursor blink / CIA prescaler (2026-12-28)

- Default is PAL (model_for(.Pal), 985248 Hz, 19656 cycles/frame).
- Cursor blinked 256x too fast: KERNAL sets CIA1 timer A latch
  $00FF and CRA $11 (bit 5 clear = prescaler 256), so the IRQ
  period is 65536 cycles (~15 Hz). Cia.clock decremented every
  cycle. Fix: presc_a divider in Cia.clock (tick every 256th
  clock when CRA bit 5 clear).
- Second bug: Cia.write ignored CRA bit 4 (force-load), so the
  timer counted down from $FFFF and the first IRQ took 16.7M
  cycles. Now bit 4 reloads timer_a/timer_b from the latch.
  Also fixed one-shot bit: CRA/CRB bit 3 (0x08), not bit 1.
- Verified: EA31 fires 10x in 200k steps post-cold-start
  (expected ~9.2); $CD decrements ~2 per 120k cycles and $CF
  flips every 20 IRQs (1.31M cycles, ~1.33 s). 20/20 tests,
  check ok, build ok, console exit 0.

## Prescaler broke typing / GUI pacing (2026-12-28)

- Typing missed ~70% of keys: queue_text held each key for one
  20k-cycle drain window, but the scan IRQ now fires every
  65,536 cycles. Fix: hold each key for 5 drain windows
  (100k cycles > one scan period) in Machine.queue_text.
  Verified: "AB\r" -> $0200 = 65 66 0, screen row 1 2.
- Cursor period in cycles was correct (flip-to-flip
  1,316,989 cycles = 20 IRQs), but the GUI ran at half speed:
  Tick every 16 ms vs frame_ns 19.96 ms, and gui_draw reset
  the deadline to now + frame_ns, dropping debt. Fix: accumulate
  t = t + frame_ns. Live: cursor block toggled between shots
  2 s apart. 20/20 tests, check ok, build ok, console exit 0.

## SID sound (2026-12-28)

- Crash: `voice_clock` line 136 shifted `noise` (u16) by 16 ->
  `shift_out_of_bounds`. Noise is a 17-bit LFSR: widened to u32.
- `Cia.clock` timer B also needs the 256 prescaler (CRB bit 5).
- `autostart` loaded the PRG before cold start; `$A644` resets
  `$2D/$2E` to start+2, making the program look empty. Now the
  load is deferred (`pending_prg` at 3M cycles) and `RUN` is
  queued at 3.1M cycles (`queue_delay`).
- Console mode dumps SID samples to `sid.wav` (pkg/audio
  `encode_wav_pcm16`, 44100 Hz mono).
- Baseline: VICE `x64sc -console -sounddev dummy -soundrecdev wav
  -soundrecarg vice-sound.wav` (1000 frames) gives peak 4280 /
  RMS 1633; bloodC64 gives peak 2048 / RMS 1819 over the same
  1000 frames. 20/20 tests, check ok, build ok, console exit 0.

## Palette (2026-12-28)

- The GUI palette was saturated guesses: light blue (14) was
  #0055FF and blue (6) #0000AA, unlike VICE. Replaced `vic_palette`
  with VICE 3.11's 6569r5 TOBIAS_COLORS YUV table
  (src/vicii/vicii-color.c) converted with the CRT renderer's
  formulas: U = sign*chroma*cos(hue), V = sign*chroma*sin(hue),
  R = Y+V, G = Y-(0.1953*U+0.5078*V), B = Y+U. Light blue is now
  #716DAD (periwinkle) and blue #383474 (medium blue), matching
  x64sc's border/background/text. 20/20 tests, check ok, build
  ok, console exit 0.
