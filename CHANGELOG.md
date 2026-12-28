# Changelog

PS Vita port of [mstan's SuperMetroidRecomp](https://github.com/mstan/SuperMetroidRecomp).
All credit for the recompilation, the framework and the widescreen renderer goes to the
original authors — see [CREDITS.md](CREDITS.md).

## v0.5.1 (r24) — 2026-12-28

Download: [downloads/SuperMetroid-Vita-r24.vpk](downloads/SuperMetroid-Vita-r24.vpk)

### Fix
- **Phantoon no longer freezes the game at his first eye-opening attack** (Wrecked Ship).
  His AI calls its flame-spawn code in bank `$A7` with a pushed long call. When that
  call ran as compiled code, the shared dispatch routine left the CPU's program bank at
  the caller's `$A0`, so Phantoon's next indirect jump landed on `$A0:CF5E` instead of
  `$A7:CF5E`, hit a BRK at `$A0:CF60` and parked the game in the crash loop while the
  music kept playing; the hang watchdog then closed the app after 10 seconds. The
  dispatch routine now switches to the callee's bank for the call and restores the
  caller's afterwards.
- This is mstan's upstream fix (snesrecomp commit `3cbd954`, released in
  SuperMetroidRecomp v0.3.13, upstream issue #28), backported to the Vita build. Thanks
  to the player who reported it with a trace.
- Checked on the desktop build of this code: before the fix the game froze as Phantoon's
  AI reached his eye-opening step; with it, the fight ran for 90 seconds through the
  eye-open and fireball-rain attacks. That run kept Samus invincible and did not attempt
  to defeat Phantoon.

Everything else is as in v0.5.0.

## v0.5.0 (r23) — 2026-12-28

Download: [downloads/SuperMetroid-Vita-r23.vpk](downloads/SuperMetroid-Vita-r23.vpk)

Builds r22 to r23 were test builds; r23 is released as **v0.5.0**. It has been tested on
hardware, but not exhaustively.

### New: options menu (Select + L)
Press **Select + L** in game to open a panel over the paused game.

- **D-pad Up/Down** picks a row, **Left/Right** or **Circle** changes it, **Cross** or
  **Start** closes the menu.
- Settings are saved to `ux0:data/SuperMetroidRecomp/vita-options.ini` (widescreen,
  scaling and HUD go to `sm-video.ini`) and come back on the next launch.
- The menu header shows the version.

| Option | What it does |
|---|---|
| Quick save / Quick load | Saves or loads a state in a dedicated quick slot. The slot also shows as QUICK in the Select + R save-state browser |
| Rewind | Opens the rewind filmstrip. Turn on **Rewind rec** first; it keeps the last 15 seconds |
| Widescreen | Off / 16:9 |
| Scaling | **Fill** (stretched to the screen, default) · **Integer** (exact 2x, square pixels, borders) · **Int wide** (2x; in 16:9 the view widens to fill the screen's width — shows more of each room but is the heaviest mode) · **Sharp** (2x sharp pixels, then smoothed to fill the screen) |
| Scanlines | Off / Light / Strong. Only in **Integer** and **Int wide**, where every SNES line is exactly two screen rows; greyed out in the other modes |
| Colour | Original / CRT (the SNES-on-TV gamma curve, with the darkest shades kept visible on the Vita 1000's OLED). Works in every scaling mode |
| Brightness | 80–120%. Raise it to make up for scanlines |
| HUD | In 16:9: energy and minimap at the screen edges, or centred |
| FPS | Frame-rate counter, top left |
| Perf HUD | Live readout, top left: `G` game, `S` sound, `D` drawing (ms per frame), `slow` frames over 18 ms, `crk` audio crackles |
| Perf log | Timing lines in `log.txt` every 5 seconds, for bug reports |
| Pacing | Vsync (smoothest, default) / Timer (the SNES's own 60.1 Hz) |
| Rewind rec | Keeps snapshots for Rewind. Costs some speed, so it is off by default |
| Inf energy | Keeps Samus at full energy (session only) |
| Touch | Turns all the touch-screen double-tap shortcuts on or off |

For a CRT look: **Scaling Integer** (or Int wide), **Scanlines Strong**, **Colour CRT**,
**Brightness 110–120%**.

### New: scaling and touch shortcut
- Four scaling modes (see the table). **Double-tap the top edge** of the touch screen to
  cycle them without opening the menu.
- The left-half (16:9) and right-half (infinite energy) double taps still work below
  that top strip.

### Performance
- **Sound emulation is cheaper.** The sound CPU now runs a whole instruction at a time and
  moves the sound chip, timers and pending messages forward in one step, instead of
  doing all of that on each of its ~17,000 clock ticks per frame. The output is
  bit-identical (checked against the old code over 240 million cycles). Voices at zero
  volume skip their sample smoothing. Sound work dropped from about 6.5–9 ms to
  4–5.5 ms per frame on the Vita.
- **Fewer hitches and crackles.** Log lines and battery-save writes used to run on the
  game thread and stalled one frame every few seconds, often for half a second. They now
  run on a low-priority background thread. Audio underflows (crackles) went from 88 in
  13 minutes to 5 in 19 minutes of play in Fill mode.
- **Pacing follows the Vita's vsync** (60.000 Hz) instead of a timer at the SNES's
  60.1 Hz, so frames are no longer delivered on two alternating rhythms.
- **Rooms with several enemies:** the five shared enemy collision routines now run as
  native code instead of in the interpreter.
- Measured on Fill across Brinstar and the Kraid fight: about 1 frame in 100 misses a
  vsync.

### Fixes
- Item and save message boxes no longer show copies in the 16:9 side areas.
- Menus and the save-state browser no longer set off the hang watchdog (a deliberate
  crash after 10 seconds without a frame) and respond at full speed.

### Diagnostics (Perf log on)
- `[slow]` lines break down every frame over 35 ms (game, sound, drawing, waiting).
- `[interp-hot]` and `[interp-pc]` list the routines that still run in the interpreter.
- Every options-menu change is logged.
- The old files still work: an empty `profile` file turns the Perf log on, and an empty
  `pacing_timer` file selects Timer pacing.

### Known issues
- Door transitions still stall for one or two frames (about 0.1–0.15 s). The new
  `[slow]` lines are there to find the cause.
- **Int wide** asks the second CPU core for about 2.6 ms more per frame and drops
  frames in heavy rooms. Fill and Integer are smoother.
- The main gameplay loop still runs in the interpreter (about 1.3 ms per frame); it is
  kept there because item message boxes pause inside it.
- Select + L can open the menu by accident mid-game (Select switches weapons, L aims).
- Scanlines on the Vita's dense screen look subtle; they are not available in Fill.
- A full playthrough has not been verified on the Vita.

## r21 — 2026-10-27

Download: [downloads/SuperMetroid-Vita-r21.vpk](downloads/SuperMetroid-Vita-r21.vpk)

### Performance
- **Door transitions are much faster.** The game decompresses each room's graphics
  through an entry point (`$80:B0FF`) that takes its source address from the bytes after
  the call. That entry was never declared to the recompiler, so all 63 call sites ran the
  whole decompression in the slow interpreter — roughly 1.3 s of CPU per door on the
  Vita. It is now native code. Over 43 door transitions on the desktop build, interpreted
  work dropped by 82%. This removes most of the door-transition slowdown and the audio
  cuts that came with it.
- `LoadLevelScrollAndCre` (room loading) is now native code too; its starting register
  widths were declared wrong, so the recompiler had always skipped it.
- About 100 more routines compile as a side effect: the recompiler had been misreading
  the argument bytes after those 63 calls as instructions.
- **Full speed again with current VitaSDK.** Newer VitaSDK builds of SDL2 default to an
  OpenGL ES renderer (through vitaGL) that cost about 12 ms per frame and several seconds
  at start-up. The port now asks SDL2 for its native GXM renderer. The log lists the
  available renderers and the one in use.

### Fixes
- **16:9: junk beside the pause map.** While the map faded out after unpausing, the
  widescreen renderer treated the frame as gameplay and drew room tiles in the side
  areas. Fixed (the 4:3 view was never affected).

### Build
- Links with current VitaSDK: `vitaGL`, `vitashark`, `SceShaccCgExt`, `taihen_stub`,
  `mathneon`, `SceShaccCg_stub` and `stdc++` are named explicitly, in dependency order.
- Desktop builds: `SM_PIPELINE=1` reproduces the Vita's pipelined compose thread, for
  testing the Vita rendering path on a PC.

### Known issues
- The room-object handler (`PlmHandler_Async`) still runs in the interpreter on purpose:
  item and save message boxes pause inside it. Rooms with many objects can still dip
  below 60 fps.
- In 16:9, the side areas show enemies the game keeps in memory. Enemies that only spawn
  or move once they enter the original 4:3 view (for example Zebs coming out of pipes)
  appear when they reach it — that is how the game itself works.
- The door-transition speed-up was measured on the desktop build; the Vita gain is
  expected to be larger (about 3 µs per interpreted instruction there).
- A full playthrough (Mother Brain, escape, credits) has not been verified on the Vita.

## r18 — 2026-10-20

First public release.
- Door-transition freeze fixed (an enemy routine returning through an uncompiled
  function leaked stack bytes).
- Saves persist when the game is closed with the PS button (battery SRAM is written
  shortly after every in-game save).
- Skipping the new-game intro no longer gives 900 missiles or changes the controls.
- The game's NMI handler, sound queue and Samus routines run as native code.
- Faster 16:9 drawing (vectorized layer blending) and the audio thread at idle priority
  across cores 0–2.
- Runs at 444 MHz.
