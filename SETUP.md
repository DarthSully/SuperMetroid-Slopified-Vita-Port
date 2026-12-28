# Installing and building the Super Metroid Vita port

## Playing (no build needed)

1. Download [downloads/SuperMetroid-Vita-r24.vpk](downloads/SuperMetroid-Vita-r24.vpk) (v0.5.1) and
   install it with **VitaShell** (highlight the file → Cross → Yes).
2. Put **your own** legally dumped ROM in `ux0:data/SuperMetroidRecomp/`.
   The supported dump is `Super Metroid (Japan, USA) (En,Ja).sfc`; a single `.sfc` or `.smc`
   file of that exact dump under another name works too. No ROM is included here.
3. Start the game from the LiveArea.

**Controls and extras**

| | |
|---|---|
| Buttons | SNES layout |
| Start (new game) | Skips the intro |
| Select + L | Options menu |
| Select + R | Save-state browser |
| Double-tap the top edge of the touch screen | Cycle scaling (Fill, Integer, Int wide, Sharp) |
| Double-tap the left half of the touch screen | 16:9 on/off |
| Double-tap the right half of the touch screen | Infinite energy on/off |

**Options menu (Select + L)**

The menu pauses the game. D-pad Up/Down picks a row, Left/Right or Circle changes it,
Cross or Start closes it. From it you can:

- quick save and quick load (the quick slot also appears as QUICK in the Select + R browser);
- open Rewind (turn on **Rewind rec** first; it keeps the last 15 seconds);
- switch 16:9, the scaling mode, scanlines, CRT colour, brightness and the HUD layout;
- show the FPS counter or the performance overlay, and turn the Perf log on;
- choose Vsync or Timer pacing, toggle infinite energy, and turn the touch shortcuts off.

Scanlines only work in the **Integer** and **Int wide** scaling modes. CRT colour works in
every mode. Each option is explained in [CHANGELOG.md](CHANGELOG.md#v050-r23--2026-12-28).

Saves, settings and the log (`log.txt`) live in `ux0:data/SuperMetroidRecomp/`. Saves are
written shortly after every in-game save, so closing with the PS button is safe. Menu
settings are kept in `vita-options.ini` and `sm-video.ini` in the same folder.

For performance reports, turn on **Perf log** in the menu (an empty file named `profile`
in that folder does the same) and send `log.txt`.

## Building from source

The build runs on Linux; on Windows use WSL (Ubuntu). The recompiled C is generated from
your ROM on your machine and is never committed.

### 1. One-time setup (WSL Ubuntu)

```bash
sudo apt-get update
sudo apt-get install -y build-essential git cmake ninja-build python3 curl xz-utils bzip2
# Rust (the recompiler's analyzer is written in Rust)
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal
. "$HOME/.cargo/env"
# VitaSDK and its libraries (SDL2 included), via vdpm
export VITASDK=/usr/local/vitasdk PATH=/usr/local/vitasdk/bin:$PATH
git clone --depth 1 https://github.com/vitasdk/vdpm ~/vdpm
cd ~/vdpm && ./bootstrap-vitasdk.sh && ./install-all.sh
```

Add `export VITASDK=/usr/local/vitasdk` and `export PATH=$VITASDK/bin:$PATH` to `~/.bashrc`.

### 2. Get the source and your ROM

```bash
git clone --recurse-submodules https://github.com/DarthSully/SuperMetroid-Slopified-Vita-Port.git
cd SuperMetroid-Slopified-Vita-Port
cp "/path/to/Super Metroid (Japan, USA) (En,Ja).sfc" .
```

Build inside the WSL filesystem (for example `~/`), not under `/mnt/c`: it is much faster.

### 3. Generate the recompiled C

```bash
./tools/regen.sh
```

This checks the ROM against the expected dump and writes `src/gen/` (about 230 MB). It
takes a couple of minutes; the first run also builds the Rust analyzer.

### 4. Build the VPK

```bash
cmake -G Ninja -S . -B build-vita \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DVITA=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita -j"$(nproc)"
```

The result is `build-vita/SuperMetroid-Vita-r24.vpk` (the tag comes from `SM_VITA_BUILD` in `CMakeLists.txt`). Install it as above.

## Troubleshooting

- **`regen.sh`: ROM does not match** — only the exact `Super Metroid (Japan, USA) (En,Ja)`
  dump is supported.
- **Link errors mentioning `std::`, `sceShaccCg…` or `tai…`** — your VitaSDK is older or
  newer than expected; update it with `~/vdpm/install-all.sh` and rebuild.
- **The game is slow and the log shows `render driver in use: opengles2`** — your SDL2
  build has no native GXM renderer; please open an issue with your log.
- **Black screen / no game on start** — check that the ROM is in
  `ux0:data/SuperMetroidRecomp/` and read `log.txt` there.
