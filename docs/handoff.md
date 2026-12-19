# MSR-nx handoff

Fork: github.com/redlambert/MSR-nx (public, GPL-3.0). Upstream FurryLilManChild/MSR-nx. msr2ds
(gminustwo/msr2ds) is a source of ideas and code. Game files never go in any repo.

## Building (Alec's PC)

- `C:\MSR-nx-src`: a git copy of the fork, updated by the build script on every run
- `C:\MSR-game`: code.bin, exheader.bin, official.nro (shader pack)
- `C:\MSR-kit`: an msr-kit download; only libuam.a and analyze.py are used now
- Each build: upload changed files to the fork on GitHub, then in devkitPro's MSYS2 terminal:
  `bash /c/MSR-nx-src/tools/switch/local_build.sh /c/MSR-game /c/MSR-kit`
- Output: `Downloads\MSR-nx_<version>.zip` holding `switch/msr/msr.nro`
- Changing `tools/gen/*.py`, `runtime/cpu/*.h` or `runtime/os/*.h` forces a 15 to 60 minute retranslate
- Logs: `sdmc:/switch/msr/switchlogs/runNNN/receipt.txt`

## State (0.8.9)

- 0.8.8's frame timing never ran: the vsync event was refused (00001272). 0.8.9 owns the game window
  (main_nx.c defines __nx_win_init, __nx_win_exit, nwindowGetDefault) and takes the event from that
  display, then tries "Internal". Waiting on a 0.8.9 log: Frame rate 30, Frame timing Screen for a
  minute, then Timer for a minute in the same area
- Next: texture packs (Azahar/Citra format, msr2ds native/runtime/msr/textures.cpp). ALBW-nx already
  has runtime/gpu/dk/texpack.c: check it first and share one loader between the two forks
