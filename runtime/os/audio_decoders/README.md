# Audio decoders

The music mods' tracks (runtime/os/music_mods.cpp: .ogg, .wav, .mp3, .flac) are read with these single-file
decoders, unchanged, as msr2ds v2.5.0 ships them (externals/audio-decoders):

| File | Project | Commit | License |
| --- | --- | --- | --- |
| `stb_vorbis.c` | [nothings/stb](https://github.com/nothings/stb) | 6b5799bae8a1fe3792691ef4b72ae26434c3e799 | MIT or public domain (its end) |
| `dr_wav.h` | [mackron/dr_libs](https://github.com/mackron/dr_libs) | dfbebc36e7a17a0f9511798c1bd77d96f0e74413 | Public domain or MIT-0 (its end) |
| `dr_mp3.h` | [mackron/dr_libs](https://github.com/mackron/dr_libs) | dfbebc36e7a17a0f9511798c1bd77d96f0e74413 | Public domain or MIT-0 (its end) |
| `dr_flac.h` | [mackron/dr_libs](https://github.com/mackron/dr_libs) | dfbebc36e7a17a0f9511798c1bd77d96f0e74413 | Public domain or MIT-0 (its end) |
