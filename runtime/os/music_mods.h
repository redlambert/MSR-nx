// MSR-nx: music mods. Your own tracks (.ogg, .wav, .mp3, .flac) in sdmc:/switch/msr/music/, each named
// after the game track it replaces, play in place of the game's music.
//
// At start-up each new track is converted once to the game's own format (a DSP-ADPCM BCWAV at the 3DS
// mixer's 32728 Hz) and kept in sdmc:/switch/msr/music-cache/. The RomFS the game reads is then the
// dump's romfs.bin with its file table changed to point those tracks at the converted files, which are
// read as if they sat after the end of the image.
//
// The converter and the BCWAV layout are ported from msr2ds (native/runtime/msr/music.cpp and
// layered_fs.cpp, GPL-2.0-or-later, gminustwo/msr2ds v2.5.0).
#pragma once
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

// Called on the start-up thread while tracks convert: done of total so far, the track being worked on.
// Only called when at least one track needs converting (a start with everything cached never calls it).
typedef void (*MsrMusicProgress)(int done, int total, const char* name);

// Reads dir/romfs.bin's file table, writes dir/music/game tracks.txt if it is missing, matches the
// tracks in dir/music/ to the game's, converts what is not cached and sets up the RomFS reads.
void msr_music_prepare(const char* dir, MsrMusicProgress progress);

// 1 when at least one track replaces one of the game's
int msr_music_active(void);

// The RomFS image's size with the converted tracks after it (original: romfs.bin's level 3 size)
uint64_t msr_music_romfs_size(uint64_t original);

// A read of the RomFS image: the dump's bytes from fp (at base + off), with the changed file table and
// the converted tracks. Returns the bytes read.
uint32_t msr_music_romfs_read(FILE* fp, uint64_t base, uint64_t off, uint32_t want, uint8_t* out);

#ifdef __cplusplus
}
#endif
