/* MSR-nx: the music mods' decoders (os/audio_decoders, unmodified), compiled here once with their own
 * warnings off (tools/switch/nxbuild.sh). music_mods.cpp uses their declarations only. */
#define DR_WAV_IMPLEMENTATION
#include "audio_decoders/dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "audio_decoders/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "audio_decoders/dr_flac.h"
#include "audio_decoders/stb_vorbis.c"
