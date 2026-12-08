#!/bin/bash
# Builds the Switch runtime and links msr.nro (inside the devkitA64 container).
set -e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd /w
mkdir -p nxrt nxout
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
CFLAGS="-O2 $ARCH -ffunction-sections -fdata-sections -fno-strict-aliasing -ffp-contract=off -Wall -Wno-unused -Wno-format-truncation -D__SWITCH__ -I$DEVKITPRO/libnx/include -I/r/cpu -I/r/os -I/r/gpu -Inxout"
for f in cpu/dispatch.c cpu/interp_arm.c os/extras.c os/log.c os/mem.c os/svc.c os/kernel.c os/boot.c os/hle_apt.c os/hle_hid_gsp.c os/hle_fs_cfg.c os/sched.c os/hle_dsp.c os/dsp_audio.c os/audio_stretch.c gpu/pica_cmd.c gpu/pica_shader.c gpu/sw_raster.c gpu/sw_light.c gpu/frame_plan.c gpu/capture.c gpu/vsgen.c gpu/eye_reuse.c gpu/dk/dk_pica.c switch/port_menu.c switch/bottom_class.c switch/main_nx.c; do
  if [ "$f" = "gpu/dk/dk_pica.c" ] || [ "$f" = "switch/main_nx.c" ]; then while [ ! -f nxout/dk_shaders.h ]; do sleep 1; done; fi
  aarch64-none-elf-gcc $CFLAGS -c /r/$f -o nxrt/$(basename $f .c).o
done
aarch64-none-elf-g++ $CFLAGS -fno-exceptions -fno-rtti -I/r/gpu/dk -c /r/gpu/dk/vram_ref.cpp -o nxrt/vram_ref.o
# music mods (os/music_mods.cpp): the decoders with their own warnings off, the converter with
# exceptions on (it catches running out of memory on a long track and retries it alone)
aarch64-none-elf-gcc $CFLAGS -w -c /r/os/music_decoders.c -o nxrt/music_decoders.o
aarch64-none-elf-g++ $CFLAGS -std=gnu++17 -c /r/os/music_mods.cpp -o nxrt/music_mods.o
echo RUNTIME-OK
if [ "$1" = "link" ]; then
  # the shader pack (made from game data, never committed) goes inside msr.nro when there is one
  PACKOBJ=""
  if [ -f shaders.pack ]; then
    printf '.section .rodata.msr_pack,"a"\n.global msr_pack_data\n.global msr_pack_end\n.balign 256\nmsr_pack_data:\n.incbin "/w/shaders.pack"\nmsr_pack_end:\n' > nxout/pack_blob.S
    aarch64-none-elf-gcc $ARCH -c nxout/pack_blob.S -o nxout/pack_blob.o
    PACKOBJ=nxout/pack_blob.o
  fi
  # the fragment configurations the pack was made from, for the start-up self-test (game-derived too)
  if [ -f fs.bin ]; then
    printf '.section .rodata.msr_fsrec,"a"\n.global msr_fsrec_data\n.global msr_fsrec_end\n.balign 16\nmsr_fsrec_data:\n.incbin "/w/fs.bin"\nmsr_fsrec_end:\n' > nxout/fsrec_blob.S
    aarch64-none-elf-gcc $ARCH -c nxout/fsrec_blob.S -o nxout/fsrec_blob.o
    PACKOBJ="$PACKOBJ nxout/fsrec_blob.o"
  fi
  # the shader compiler (tools/switch/uam/build.sh puts libuam.a in the build folder)
  UAMLIB=""
  if [ -f libuam.a ]; then UAMLIB="libuam.a"; fi
  aarch64-none-elf-gcc -specs=$DEVKITPRO/libnx/switch.specs $ARCH -Wl,--gc-sections -o nxout/msr.elf nxrt/*.o nxobj/*.o $PACKOBJ $UAMLIB -L$DEVKITPRO/libnx/lib -ldeko3d -lnx -lm -lstdc++
  nacptool --create "MSR-nx" "FurryLilManChild" "0.7.0" nxout/msr.nacp
  elf2nro nxout/msr.elf nxout/msr.nro --nacp=nxout/msr.nacp --icon=/r/switch/res/icon.jpg
  ls -la nxout/msr.nro
fi
