# Third-party notices

msr.nro is built with these, each under its own license:

| Part | Used for | License |
| --- | --- | --- |
| [libnx](https://github.com/switchbrew/libnx) (switchbrew) | Switch system calls and services | ISC |
| [deko3d](https://github.com/devkitPro/deko3d) (fincs) | the renderer's GPU interface | zlib |
| [uam](https://github.com/devkitPro/uam) (devkitPro), commit 5a5afc2 | compiling missing shaders on the Switch | zlib; its parts imported from Mesa are MIT |
| devkitA64's newlib and libstdc++ | C and C++ runtime | their own licenses, shipped with devkitPro |
| [gminustwo/msr2ds](https://github.com/gminustwo/msr2ds) `native/runtime/interp_full.c` | the fallback interpreter (`runtime/cpu/interp_arm.c`) | GPL-2.0-or-later |
| [gminustwo/msr2ds](https://github.com/gminustwo/msr2ds) `native/runtime/msr/music.cpp`, `layered_fs.cpp` (v2.5.0) | the music mods' track converter and RomFS replacement (`runtime/os/music_mods.cpp`) | GPL-2.0-or-later |
| [stb_vorbis](https://github.com/nothings/stb) (Sean Barrett), [dr_wav, dr_mp3, dr_flac](https://github.com/mackron/dr_libs) (David Reid) | decoding music mod tracks (`runtime/os/audio_decoders/`) | public domain, or MIT / MIT-0 |
| [gminustwo/msr2ds](https://github.com/gminustwo/msr2ds) `src/msr/bottom_classifier.h` | the single-screen bottom screen classifier, ported to C (`runtime/switch/bottom_class.c`) | GPL-2.0-or-later |

Read as reference while writing our own code:

| Project | What it helped with | License |
| --- | --- | --- |
| [fearkov/zakuro](https://github.com/fearkov/zakuro) | 3DS service and GPU behaviour | MIT |
| [gminustwo/msr2ds](https://github.com/gminustwo/msr2ds) | Samus Returns function discovery (its analysis cross-checked ours); the addresses and logic of the extras (`runtime/os/extras.c`, `tools/gen/generate.py` GATED and ENTRY_HOOKS) | GPL-2.0-or-later |
| [JohnUzoka/TriAevum-Switch](https://github.com/JohnUzoka/TriAevum-Switch) | 3DS to Switch porting lessons, deko3d shader approach | GPL-3.0-or-later |
| [3dbrew](https://www.3dbrew.org/) | 3DS hardware and service documentation | wiki |

The game itself (code and data) is Nintendo's and is not included: every user supplies their own dump.
