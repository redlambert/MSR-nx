# MSR-nx

A native Nintendo Switch port of **Metroid: Samus Returns** (Nintendo 3DS, 2017), made by static recompilation.

It is not an emulator: the game's ARM code (`code.bin`) is translated to C and compiled for the Switch, its 3DS
system services are rewritten natively, and the 3DS graphics chip (PICA200) is drawn with deko3d. You need your own
copy of the game.

## Status

**Version 0.6.1 is a test release.** The game is playable from the start, at the 3DS's 30 frames per second,
handheld or docked at stock clocks. Since 0.6.0: an optional 60 frames per second, which holds docked with the CPU
on boost. It has not been played to the end, so expect problems further in, and please report them (see below).

| Part | State |
| --- | --- |
| Code translation | Done: all 22,697 functions |
| System services | Files, saves, input, sound, timing |
| Renderer | deko3d: the game's shaders translated ahead of time, missing ones compiled on the Switch and cached |
| Screens | Four layouts, including a single-screen mode for TV play |
| Resolution | 1x, 1.5x or 2x for the 3D top screen |
| Frame rate | 30 (as on the 3DS) or 60 |
| Threads | The game's graphics commands run on their own CPU core, beside the game, as the 3DS's GPU did |

Session-by-session notes: [docs/progress-log.md](docs/progress-log.md).

### Known issues

- Only the early areas have been played. Anything past them is untested.
- The first time an unusual effect appears, its shader is compiled on the Switch (about a second, the effect is
  missing meanwhile). It is saved to `sdmc:/switch/msr/shadercache/` and is instant after that.
- At 2x the GPU works hard: expect slowdown handheld at stock clocks. Raise the GPU clock in the port menu or use
  1.5x.
- 60 frames per second holds docked with the CPU on boost, at 1x and (just) at 1.5x. Handheld it runs at about 40
  (GPU 307 MHz) to 48 (GPU 460 MHz): the GPU is the limit there. 2x at 60 is too much for the GPU.
- At 60 the game runs with patches to its frame timing. If anything moves at the wrong speed at 60 and not at 30,
  please report it.
- Single-screen mode reads the bottom screen to know what is up (msr2ds's classifier: the HUD, menus, the gallery
  viewer, text such as the prologue's). A screen it reads wrongly stays on the top screen view: tap minus or plus to
  pause and see the bottom screen.

## Download and install

You need a Switch with custom firmware (Atmosphere) and your own copy of the game: the USA cartridge, dumped
**decrypted** as a `.3ds` file (GodMode9 makes one with "Dump cartridge" and then "Decrypt").

1. Download `MSR-nx-v0.6.1-switch.zip` from this repository's **Releases** page.
2. Extract the zip to the root of your SD card. It creates `switch/msr/` with `msr.nro` in it.
3. On a PC with Python 3, make the game files from your dump with the script in the zip:
   `python extract_3ds.py "Metroid - Samus Returns (USA) (En,Fr,Es).3ds" msr_files`
   It writes `code.bin`, `exheader.bin` and `romfs.bin` (about 680 MB) and checks them against the supported
   version.
4. Copy those three files into `switch/msr/` on the SD card, next to `msr.nro`.
5. On the Switch, hold **R** while opening any game to get the homebrew menu with full memory, and start **MSR-nx**.

Your save is kept in `sdmc:/switch/msr/save/`.

## Controls

The 3DS buttons are on the same Switch buttons (A, B, X, Y, L, R; plus is Start, minus is Select). The touch screen
works in handheld mode wherever the bottom screen is shown.

| Switch | Does |
| --- | --- |
| Hold minus (half a second) | Port menu (the game pauses) |
| ZR | Next beam (taps the beam list on the bottom screen for you) |
| D-pad | Aeion abilities, as on the 3DS |
| Both sticks pressed in | Picture of the screen, saved to the run's log folder |
| L + R + plus + minus | Quit |

In single-screen mode, minus or plus pauses the game and shows the bottom screen (map and Samus screens); it goes
back when the pause menu closes. Energy, missiles, the Aeion gauge, the selected beam and the Metroid counter are
drawn over the top screen. Menus on the bottom screen (file select, options, amiibo, a new ability's screen) are
shown by themselves; the gallery viewer shows its picture with the counter beside it; text on the bottom screen's bare
backdrop (the prologue's lines, the title's prompt) is drawn over the top screen as subtitles, and touching them
touches that text.

## The port menu

Up/down picks a row, left/right changes it, A confirms, B or minus closes. Settings are saved to
`sdmc:/switch/msr/settings.ini`.

| Setting | Choices |
| --- | --- |
| Screen layout | Top large with bottom small, side by side, stacked, single screen |
| 3D screen resolution | 1x (native), 1.5x, 2x |
| Frame rate | 30 (3DS) or 60; for 60, play docked with the CPU clock on boost |
| Graphics thread | On (the default) or off, for comparing |
| CPU clock | Stock (1020 MHz) or boost (1785 MHz) |
| GPU clock | System default, 460, 614 or 768 MHz |
| Frame counter | On or off |
| Minimap (single screen) | On (the default): the bottom screen's map around Samus in the top right during play |
| Show newest frame | On (the default): the GPU never runs more than about one picture ahead, so the newest picture reaches the screen when the GPU is the limit (60 fps at 2x). Off for comparing |
| Gallery unlocks | The amiibo extras (Metroid II art, concept art, the sound test) in Options > Gallery |
| Every difficulty | Normal, Hard and Fusion offered for every file's New Game, a new file's too |
| Fusion suit | Samus in the Fusion suit at any difficulty (damage stays the difficulty's). Her model changes at the next save load or area load; the HUD changes at once |
| GPU test | For measuring, not saved (every start is Normal). Plain pixels: every draw colored by one tiny shader, so the picture looks wrong on purpose. Capture 1 s: when the game draws again, every GPU step of the next 60 pictures is timed on its own (the game stutters meanwhile) and written to `sdmc:/switch/msr/capture.csv`, with a summary in the receipt. Old descriptors: a descriptor set per draw, as before 0.8.3, for comparing. Trace 1 s: 60 pictures with every GPU step timestamped where it starts and ends, no waits added, to `sdmc:/switch/msr/trace.csv`. A/B descriptors: the shared set and a set per draw take 10 second turns, each turn's result in the receipt |
| GPU sync, Copies | Renderer options for testing; leave them at Fewer waits and From images |
| Button mapping | Any Switch button for each 3DS button and for Next beam |

## Music mods

You can replace the game's music with your own tracks, as `.ogg`, `.wav`, `.mp3` or `.flac` files.

1. Start the game once. It makes `sdmc:/switch/msr/music/` with `game tracks.txt` in it: every music track the
   game has, with its length and whether it loops.
2. Put your tracks in `sdmc:/switch/msr/music/`, each named after the game track it replaces (for example
   `m_title99.ogg`). Letter case does not matter. A name the game has in two folders (`music` and `maps`)
   replaces both.
3. Start the game. Tracks that are new or changed are converted once to the game's format, with a progress
   screen (a whole soundtrack can take a few minutes the first time), and kept in
   `sdmc:/switch/msr/music-cache/`. Later starts use the cache and take no extra time.

Loops: a track with `LOOPSTART` and `LOOPLENGTH` (or `LOOPEND`) tags in samples (`.ogg`, `.flac`), or a `.wav`
with a sampler (`smpl`) loop, loops there. Any other track loops from its start where the game's track loops, and
plays once where the game's plays once (jingles, the ending). Mono tracks play in both speakers.

To go back to a game track, remove yours from the folder. The cache folder is never cleaned up by the port:
delete `music-cache/` whenever you like and the tracks are converted again at the next start. The receipt
(`switchlogs/`) has a `music:` line for each track saying what was made of it, or why it was skipped.

## Reporting problems

Open an issue with where in the game it happened, what you saw, and the newest folder from
`sdmc:/switch/msr/switchlogs/` (`receipt.txt` and any pictures in it). The last thirty runs are kept.

## Building

The game's code is generated from your own `code.bin`, so there is nothing to build without the game.

1. `tools/extract_3ds.py` on your dump, into `extract/` (never committed).
2. `tools/gen/generate.py` translates `code.bin` to C.
3. The Switch build runs in devkitPro's devkitA64 Docker image: see [tools/switch/README.md](tools/switch/README.md).

## Credits and license

MSR-nx is licensed under the GPL, version 3 or later (see [LICENSE](LICENSE)), since 0.7.0 includes msr2ds's fallback
interpreter (GPL-2.0-or-later). The code written for MSR-nx before that is also available under its original MIT
license ([LICENSE-MIT](LICENSE-MIT)). Third-party parts are listed in [NOTICE.md](NOTICE.md).
Metroid and Samus Returns are trademarks of Nintendo. This project is not affiliated with Nintendo and contains no
game data.
