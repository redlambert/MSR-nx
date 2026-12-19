# Progress log (newest first)

## 2026-12-19: 0.8.9 test, screen refresh signal from the game's own display

- run035 (0.8.8, Frame timing Screen, frame rate 60): "frame timing: the screen's refresh signal is not
  available (00001272)", so the game stayed on its free-running 60 Hz timer and no "pictures held" lines
  were written. vsync_start opened the default display a second time (libnx's default window already holds
  it); 00001272 is VI module 114, description 9 (read here as the display being open already, not confirmed).
- main_nx.c now defines nwindowGetDefault, __nx_win_init and __nx_win_exit itself (the same steps as libnx's
  display/default_window.c, which they replace at link time), keeps the ViDisplay and takes the vsync event
  from it. If that fails it tries the handheld screen ("Internal") opened on its own. Each try is a receipt
  line with its result code.
- port_menu.c: the startup line also gives the frame rate setting, so a receipt shows whether it ran at 30 or 60.
- Local builds update themselves (like ALBW-nx): tools/switch/local_build.sh makes its folder a copy
  of github.com/redlambert/MSR-nx main on each run (git fetch, reset to it; build/local is untracked and
  kept), restarts itself if the update changed it, and now builds the port's own code and shaders on the
  PC (the file list read from tools/switch/nxbuild.sh, so the GitHub kit and local builds match). The kit
  folder is only used for libuam.a and analyze.py, so a new msr-kit download per build is no longer needed.
  Progress bars with time left for the game code and the runtime, elapsed time for the translate steps.
  Output also goes to Downloads as MSR-nx_<version>.zip holding switch/msr/msr.nro.
  mkshaders.py takes uam's path from the UAM environment variable (uam.exe on Windows).
- 0.8.8 (frame timing follows the screen): vsync thread in main_nx.c, sched_timer_follow and
  sched_timer_set_period in os/sched.c, gsp_vblank following the screen 1.5 ms after each refresh in
  os/hle_hid_gsp.c, port menu row Frame timing (Screen or Timer, vsync= in settings.ini), rows 21 px apart.
- Also in run035: 6 fragment shaders compiled on the Switch while playing (about 450 ms each, in the
  background, 0 draws waited); they go to the shader cache. One "render target set started over" at the
  title screen, by design (surf_reset_all).

## 2026-11-25: 0.8.7 test, 3 screen buffers option, steadier frame counter

- Alec: 60 a second at 1.5x is close now, with the counter moving between 59, 59.9 and 60.4.
- Port menu "Screen buffers" (2, or 3 (smoother); saved as buffers= in settings.ini): main_nx.c swap_make
  remakes the swapchain with 2 or 3 of the 1280x720 output images (room for 3 is always kept) after
  dkQueueWaitIdle, under the queue lock, at the next present. With 2, a picture that misses a refresh by a
  little leaves the GPU waiting for the next one; with 3 it starts the next picture meanwhile (one more frame
  of delay). Receipt: "display: N screen buffers" and the count on each "screen:" line.
- Frame counter: the time from the first to the last shown picture in the window is rounded to whole 60 Hz
  refreshes, so present-time wobble no longer reads as 59.9 or 60.4. Every refresh with a new picture reads
  60.0; only a missed refresh lowers it.
- Menu rows 22 px apart (23 left the new row overlapping the help line).

## 2026-11-24 (night): 0.8.6 test, light values once a draw

- pica_fsh.glsl: each light's colors (col10), position and distance bias and scale (pfloat), spot direction
  (fix13) and the global ambient color came from register words decoded in every pixel. Now dk_pica.c
  fs_lights works them out once a draw into FragmentState.lt[57] (7 vec4 a light, then the ambient), the same
  steps bit for bit (lt_pfloat and lt_fix13 checked against the shader's code on 200000 random words: all the
  same; col10 and fix13 divide by 255 and 2047 as the shader does). FS_UBO_SIZE 0x600 to 0xA00; the kernels' and
  the main thread's uniform slots moved to 0x1400 and 0x1500. glslangValidator: pica_fsh.glsl compiles.
- The shader pack (copied from the official msr.nro) and the cache's fs_ files are the older shader: still
  correct (they read regs and depth where they always were), just slower. fs_select now prefers a shader
  compiled from the current source (fs2_ files in shadercache, RtShader.v2), else takes the older one and asks
  the compiler for the newer in the background (nothing waits); the choice is redone when a compile lands.
  Receipt: "lighting trim" line (draws on each, compiles asked).

## 2026-11-24 (evening): 0.8.5 test, descriptor slots without the start-over wait

- Alec's 0.8.4 session (2x, 614 MHz, A/B for about 2.5 minutes over several areas): the shared descriptor set
  ran 50.4 to 56.9 a second, a set per draw 35.2 to 49.4, turn by turn +6.0 to +21.6 (most +10 to +13). Waits
  for the GPU at the latch: shared about 3 ms a picture, per draw 6 to 10. No visual problems reported.
- Trace (shared): GPU span 17.75 ms a picture, busy 14.61, idle gaps 2.89; 2047 of 10505 steps waited for the
  one before (draws 548, each copy, texup, imgcopy and fill once a copy chain); graphics thread 17.82 ms from
  latch to latch, 1.23 ms of it waiting for the GPU.
- Problem: the whole-set start-over (flush(1)) came every 2 s or so and the CPU waited 35 to 112 ms each time,
  plus a breadcrumb.txt write. Now the image slots are 4 parts; moving to the next part is flush(0) and a fence
  for the part left behind; waiting only if the part ahead is still in use (receipt line when over 1 ms). No
  breadcrumb file.

## 2026-11-24 (later): 0.8.4 test, trace, A/B descriptors, start-over log

- Built so one session answers 0.8.3's open cases (Alec): a partial gain, the limit moving to the CPU, a hitch
  at each start-over, a crash, no change, one place only, noise after a switch.
- GPU test "Trace 1 s": the capture's steps with no barriers: TimestampPipelineTop before a step (its front
  end) and Timestamp after (it and all before it done). A step whose front end is not before the previous
  finish waited for it; one more than 20 us after found the GPU idle. trace.csv (per step; per picture the
  graphics thread's latch to latch time and its wait for the GPU) and a receipt summary: span, busy, idle gaps,
  steps that waited by kind, steps right after a command list was sent (deko3d clears caches there), CPU time
  and GPU wait a picture.
- GPU test "A/B descriptors": shared set and a set per draw take 10 s turns for as long as it is on; the first
  2 s of a turn are left out; a receipt line per turn (pictures a second, draws a picture, GPU wait a picture)
  and the last pair side by side. Leaving it returns to the row's setting (g_desc_menu).
- Descriptor start-over: a receipt line with the CPU's wait, and sdmc:/switch/msr/breadcrumb.txt written straight
  to the card (the receipt is buffered) so a crash or freeze after one leaves a trace.

## 2026-11-24: 0.8.3 test, one shared descriptor set

- Alec's 0.8.2 receipt (2x, 614 MHz): 43 to 45 a second in gameplay (0.8.1: 37 to 40); copy_img 2.8 to 1.1 ms a
  picture. Capture: draws 13.9 ms; without early depth 10.7 ms, all w-buffer (none out of range); 3.41 M pixels
  shaded and 2.91 M passed depth a picture (about 9 screens at 2x). The main w-buffer shader 4694A0118A928360: 77
  draws, 5.9 ms, 0.77 M pixels shaded, 0.49 M passed. The 240 x 320 draws (early depth): 39, 3.2 ms, 1.39 M pixels.
- Every step timed alone costs at least about 10 to 30 us (a LUT upload 11 us, a draw that colors nothing 15 to
  30 us whatever its vertex count), so the capture's sum (20.5 ms) holds 3 to 6 ms of its own overhead; normal
  play still takes about 22.7 ms a picture. So in normal play steps are not overlapping: something between draws
  makes the GPU wait.
- The suspect: each draw (and kernel) bound its own image and sampler descriptor sets (SetTexHeaderPool and
  SetTexSamplerPool, deko3d gpu_base.cpp), always at indices 0 to 3. Changing the pools under draws in flight with
  the same indices only works if the GPU waits for them. Now one set (65536 image, 4096 sampler descriptors) is
  bound once a command list; images go in the next free slots (started over only with the GPU idle, descriptor
  cache cleared), samplers are kept by content. A set of its own only if there is no room (receipt line).
- GPU test row: Old descriptors (a set per draw, as 0.8.2) for the comparison. Compile-checked; not run.

## 2026-11-23 (late night): 0.8.2 test, faster screen copies and a fuller capture

- Alec's 0.8.1 capture (2x, 614 MHz, gameplay; each step timed by itself): 21.7 ms a picture. Draws 13.4 ms
  (about 150 a picture, all with fragment lighting, 1 light). One fragment shader, 0CCB1BD4A92D3CF8, is 85 draws and
  7.2 ms a picture (about 85 us each, mostly under 200 vertices); those draws test and write depth without early
  depth. Then copy_img 2.8 ms (3 a picture, 0.93 ms each), texup 1.4, transfer_img 1.4, imgcopy 0.8, transfer 0.6,
  hires 0.6, clears 0.3, store 0.2, fill 0.1. (At 768 MHz in a menu-heavy stretch: 13.9 ms, the same order.)
- k_copy_img: each pixel of the target is read once for all of its bytes in an output word (four reads of a
  pixel became one at 4 bytes a pixel, two at 3). Checked against 0.8.1's kernel on the CPU (vram_ref.cpp, both
  compiled side by side): 400 random copies, formats 0 to 4, native, 2x and 1.5x images, offsets, row gaps: every
  byte the same.
- Capture: draws also report fragment shader invocations and samples passed (two more counter pairs a step,
  CAP_SLOTS 6), the w-buffer bit and the depth mapping's near and far. Receipt: draw time with and without early
  depth (without: w-buffer, or a depth range outside 0..1), and pixels shaded and passed a picture.

## 2026-11-23 (night): 0.8.1 test, frame capture

- Alec's 0.8.0 receipt (2x, 614 MHz, 60 fps): Normal 37 to 40; Plain pixels 49 to 55 (pica_fsh.glsl about 30% of a
  picture); Effects at 1x no change and no visible difference: both larger 240 x 400 targets (1F08CA00, 1F0EA600)
  go to the top screen (the game's two top pictures), so there is no effect layer. VRAM work stayed about 8.5 ms a
  picture with Plain pixels (draws down about 7.6 ms), so it is its own cost, not draw time landing in its
  segment; about 3.7 ms at 1x. 768 MHz: 1.5x 56 to 59, 2x 44 to 48. The 1F08CA00 240x320 target (native) is the
  same address drawn at the bottom screen's size.
- GPU test row: Normal, Plain pixels, Capture 1 s (Effects at 1x off the menu; its code stays, unused). Capture:
  from the next top-screen latch, 60 pictures with every draw, clear, kernel, VRAM upload, DMA copy, surface upload,
  texture upload, LUT upload and readback between a full barrier and a timestamp on each side (cap_begin, cap_end;
  CAP_MAX 32768 steps). Then sdmc:/switch/msr/capture.csv (frame, kind, GPU us, target, size, larger, fragment
  shader key, early depth, lit, lights, texture units, count, scissor area, depth test, depth write, blend, alpha
  test, stencil) and a receipt summary by kind. For kernels: target q[0], count the invocations, lit 1 when it
  writes an image, textures 1 when it reads one. Not timed: the main thread's screen output.

## 2026-11-23 (evening): 0.8.0 test, GPU cost per target and the GPU test row

- Alec's 0.7.9 receipts: every Speed-ups step and GPU sync Lean ran the same, 37 to 40 at 2x and 60 fps. Fills
  fitted about 2 of 600 fills per 5 s; about 2500 barriers per 5 s left out changed nothing; no draw lacked an
  early-depth shader. Taken out again (dk_pica.c is 0.7.8's plus the changes below).
- Resolution sweep (60 fps, 614 MHz): 1x a locked 60 (GPU idle about a quarter), 1.5x 48 to 53, 2x 37 to 40. GPU
  time a picture about 13, 18.5 and 25.5 ms: about 9 ms whatever the size plus about 4.2 ms per 1x worth of pixels
  (17 at 2x). 1.5x needs about 10% off to hold 60; 2x about half the pixel work.
- Receipt: a line per render target drawn to in each period (draw time between timestamps at target changes,
  draws and lit draws, size, larger size, whether it goes to the top screen). Timestamp kinds TS_SURF0 + slot.
- Port menu "GPU test" (not saved): Plain pixels (plain_fsh.glsl for every draw: texture 0 times vertex color;
  measures what pica_fsh.glsl costs), Effects at 1x (only 240 x 400 targets seen in a top screen display transfer,
  hires_capture, stay at the larger size; the rest and their depth buffers native; a newly seen top screen target
  starts the targets over), Both. surf_get takes the depth buffer's size from its color target in Effects at 1x
  only; Normal is as before.
- main_nx.c keeps 0.7.9's VRAM stats array fix. Compile-checked (clang, aarch64, libnx and deko3d headers);
  plain_fsh.glsl is compiled by uam in the kit workflow; not run.

## 2026-11-23: 0.7.9 test, GPU speed-ups

- Alec's 0.7.8 receipt (handheld, 2x, GPU 614, 60 fps, Show newest frame on): 34 to 48 pictures a second, about
  40 most of the time, every one reaching the screen. GPU idle about 5%: draws about 15.9 ms and VRAM work about
  8.6 ms a picture (24.5 ms; 60 needs 16.7). CPU not the limit (game idle about 85%), no compile waits, the right
  eye almost all skipped. A picture: about 160 draws, 3 fills, 3 copies, 6 transfers, 1 store, 1 texture decode,
  about 27 barriers. Caution on the split: a VRAM segment's timestamp comes before its opening barrier, so the
  time draws take to finish draining can land in "VRAM work"; read the total, not the split.
- Port menu "Speed-ups (test)", cumulative, default + Early depth (3), Off = 0.7.8:
  1 Fills: a GX fill of exactly one whole render target (one surface overlapping, its exact bytes) is only the
  clear at its next draw; the VRAM fill is kept (vfill_pending) and run by vfill_range when anything needs those
  bytes first (store_range, so sync_range, tex_get, transfers and copies, vram_will_write; dk_fill; img_source
  sends it the VRAM way; surf_reset_all). Dropped once the target is drawn into (its store writes every byte).
  Depth targets are never stored, so theirs normally never run.
  2 Waits: kernels with no destination image (fill, copy, transfer, store, the from-image ones) skip their
  closing barrier. Draws never read the VRAM buffer; the next kernel, vram_upload and the DMA copy now open with
  gpu_barrier (free when clean); the CPU reads after flush(1); the screen output opens with its own. Source images
  of those kernels go on a list (8); a draw into one (color or depth) or surf_upload into one barriers first.
  3 Early depth: fs_select found only the plain shader for draws that could test depth early (pack and cache
  lacked the EZ_BIT key), and never asked for it. Now it asks the compiler for that variant in the background
  and keeps drawing with the plain one; the cached choice is redone when a compile lands.
- Receipt: "early depth: N draws; M more could have..." and "speed-ups ...: fills left to the clear (run later),
  barriers left out (waits for an image instead)".
- main_nx.c: the VRAM stats array was 9 words and dkr_vram_stats writes K_COUNT (13): now 16.
- Port menu rows 23 px apart (26 rows). Compile-checked (clang, aarch64, libnx and deko3d headers); not run.

## 2026-11-22 (late): 0.7.5, minimap top right, selected beam on change

- Alec's 0.7.4 screenshot: the minimap's box shows but is empty. hud_fsh.glsl tested look.x > 1.5 (the subtitles'
  card, a plain dark fill) before look.x > 2.5 (the minimap), so the minimap was drawn as a card. Fixed in 0.7.6 (the
  minimap's test first). The minimap at 1.5x (180x120, filtered), as tall as the readouts beside it. Its right edge 8 px in from the picture's (1232), as the other readouts keep 8 px from theirs. Holding the selected beam's pulse still was tried twice (0.7.6, 0.7.7) and
  both flashed in their own ways; 0.7.8 takes it out (Alec): the slot is drawn as the game draws it, pulse and all. The receipt also says every 5 s where the marker came from, the window, and the brightest
  pixel in the window and in the map area.
- Placement (Alec): the minimap in the top right (1000, 8), where the selected beam was. The selected beam, always
  shown, goes right of the energy and Aeion readout at its height (70x70 to 120x120, filtered: look[3] picks the
  linear sampler per piece). hud_fsh.glsl look 0 also takes look.y as a fade (unused for now).

## 2026-11-22 (late): 0.7.4, the minimap

- Single-screen play draws the bottom screen's map around Samus at 2x in the top right, under the beam slot: 120x80 of
  the map area (x 0-252, y 58-213), centred on her marker and eased after it (12 per second), clamped to the area.
  Her marker comes from the game's own minimap (msr2ds native/runtime/msr/minimap.cpp: game object 0x76F314, HUD
  handle +0x17FC, minimap +0x550 vtable 0x6E6120, her icon +0x280 vtable 0x6E5FF8, its rect at +0x10/+0x1C); the four
  code words msr2ds checks match our code.bin. Without a marker, or while the game's map shows a place of its own
  (the DNA scanner's way on: +0x22A/+0x22B), the map's middle. hud_fsh.glsl look 3 (85% opacity, 1.15 gain). Port
  menu row "Minimap (single screen)", on by default; the panel is 712 rows tall now.

## 2026-11-22 (late): 0.7.3, the subtitles as msr2ds draws them

- Alec's 0.7.2 videos: the fixed 2x placement put the title's "Press A to Start" over the logo, the prologue's text
  covered much of its picture, and the text's dark surround still grew and shrank with the cursor's blink (the HUD
  shader drew the box's dark pixels at 30%, and the box followed every picture).
- Now after msr2ds compositor.cpp: the text keyed out of the bottom screen (hud_fsh.glsl look 1: nothing below 0.45
  brightness, all above 0.65, after a gain for the title prompt's dim phases), over a dark card (look 2, 75%). The
  card grows at once, shrinks only after a second without growing (msr2ds: 0.5 s; the cursor's blink is about that),
  restarts when the text's top moves more than 4 rows (new text), and what is drawn eases to it (12 per second).
  Placement fixed per size: short text at 2x with bottom-screen row 120 at 80% of the screen's height (below the
  logo); text taller than 26 rows at 1.5x with row 126 at min(80%, 95% - 90 x 1.5) of it, held 5 s after it was last
  tall; the 1.5x text sampled linearly. The uniforms grew to 48 bytes (a third vec4, look).

## 2026-11-22 (night): 0.7.2, gallery view and steady subtitles

- Alec's 0.7.1 receipt and video: the prologue's lines now show, but the file select, gallery and other title menus
  read as pause pages ("menu, pause map", "map pins"): in this port's bottom picture the title menus keep the game's
  backdrop, so msr2ds's "title menus stand on black" test (dark_fraction(6) > .3) never passed and the gallery's cyan
  edges were never looked for. bottom_class.c now tests the gallery's edges first among menus (only off play: in play
  a gallery read is taken as a menu). On the title screens a menu now holds 15 pictures before it gives way (its
  slides read as the emblem: menu and top-only views alternated in the receipt).
- The subtitles moved and changed size as lines came and the cursor after them blinked (each picture's text box was
  fitted to the screen). Now one fixed placement: the bottom screen at 2x, centred, its last row 8 px above the
  Switch screen's bottom, and only the text's box of it drawn.

## 2026-11-22 (evening): 0.7.1, single-screen mode from msr2ds's bottom screen classifier

- Alec's 0.7.0 test: the extras work (all galleries, every difficulty, Fusion suit). Single-screen mode never showed
  the gallery viewer's picture (its counter flipped the old file select check on and off), the amiibo screen or the
  prologue's lines. The original FurryLilManChild/MSR-nx and every version since recognized only the file select and
  the pause menu frame (two pixel checks); nothing in 0.7.0 changed that.
- runtime/switch/bottom_class.c: msr2ds src/msr/bottom_classifier.h in C (HUD, emblem, menu with its page, text),
  its thresholds unchanged. Checked against the C++ original on 20000 synthetic pictures (rules, columns, text,
  noise, dark and bright backdrops): the same class, page and text box every time.
- main_nx.c single_screen_update: a new view once a class holds 3 pictures and 80 ms (6 to leave a menu). Views:
  top only (emblem, dimmed HUD), HUD readouts, the bottom screen's menu, gallery (top 960x576 with the bottom at 1x
  beside it, the big-small layout's places), and subtitles (the text's box from the bottom screen, at up to 2x,
  bottom middle, drawn with the HUD shader so the backdrop is see-through; touches on it go to that text). A menu over
  play without a Start press waits 1.5 s, or 0.3 s when the HUD has been gone a second (msr2ds #12, #32: the HUD
  misread at pickups, the game's own screens over play).

## 2026-11-22: 0.7.0 test, things borrowed from msr2ds 2.2.0

- msr2ds since 2.0 is a static recompilation too (its own recompiler, Vulkan/OpenGL on SDL); its runtime is not ours,
  its findings about the game are. Read at v2.2.0 (a8f3f96); the kit's analyze.py pin moved there (the file is the
  same as at 4b4296a). All 30 of its instruction patch words checked against our code.bin: all match.
- Baseline (Alec's receipt, 0.6.2, handheld, GPU 614, 2x, single screen): 30 fps steady (30.1 to 30.4 per 5 s).
  60 fps at 2x: 32 to 43 game pictures a second, GPU busy about 98%, but only 65 to 89 presents per 5 s (13 to 17
  a second on screen): present() submits behind all queued game work and waits for its fence, and the game's GX
  commands ran several pictures ahead. Hitches of 380 to 480 ms about every 90 s at 30 and 60 (GPU work dips with
  them: area loading, not shaders; no compile waits all run).
- Fallback interpreter: msr2ds native/runtime/interp_full.c copied as runtime/cpu/interp_arm.c (GPL, repo now
  GPL-3.0-or-later; Alec chose that over writing our own). cpu/dispatch.c runs it for calls to unknown targets
  (until the return address), for top-level pcs that are not entries, and for msr_unknown sites (except "fell off the
  end", whose instruction already ran), calling translated functions natively along the way. Each start address is
  written to the receipt once with its extra_entries.txt line; local_build.sh passes the game folder's
  extra_entries.txt to the generator.
- Differential test on a PC (not committed: it needs the generated code): sampled game functions run translated,
  fully interpreted, and mixed (interpreter with native calls, as the port runs it), from the same random registers
  and memory; registers, flags, VFP and all memory compared (tools/tests/interp_diff_test.c). 8000 sampled, 2752
  ran cleanly natively: 2747 the same fully interpreted, 2748 the same mixed. The rest: interpreter runs past the
  time limit, a jump into data from random input, and one function whose flags differ after its return (the
  translation's switch8 stand-in leaves the flags the helper would set; dead after a call).
- Extras (msr2ds cheats.h, patches.cpp): generate.py GATED compiles each patched instruction as
  `if (msr_extras & bit) replacement else original`, ENTRY_HOOKS calls a port function on entry to four game
  functions (file select state change, text copy, music fade, heap set-up); check_versions stops the build if a word
  or a call does not match. Port menu rows: Gallery unlocks, Every difficulty, Fusion suit. The linear memory word
  (0x704B18) is raised 8 MB at boot and the package heap set-up hook widens the package heap by 8 MB.
- Show newest frame (port menu, on by default): dk_latch waits, at each top-screen latch, for the fence of the
  previous top-screen latch, so the GPU queue holds at most about one picture ahead of present(). Receipt line
  "screen:" counts pictures put on the Switch's screen and the waits.
- Not taken (asked about or deferred): the infinite energy, missiles and Aeion cheats (they call game functions from
  outside the game loop and scan the heap), the HUD built from the game's own state, widescreen.

## 2026-11-12: issue 1, second crash (flying bug touching Samus)

- JAGSTAX's run008 and run009 (0.6.1): "fatal: call to 001892E0, not a known function (from lr
  002DB574)". 0x2DB570 is `blx r3` to a callback stored in an object; 0x1892E0 starts with
  `mov r0, r0` and is reached only through an absolute pointer (literal at 0x14D828), so the
  function list missed it.
- The generator (decode.py, unreached_functions) now also adds, until nothing new turns up:
  pointers anywhere in the image to code no known function covers (Thumb only when it starts by
  pushing lr), and ARM code right after a function's last instruction (past its literal pool and
  zero padding). Each must decode on its own: unconditional first instruction, no byte shared with
  a known function, every path ending in a return or jump. 139 found (13 pointers, 126 after a
  function), now 22,843 functions; untranslated instructions unchanged at 13. The list is written
  to found_functions.txt beside the generated code (not committed).
- Some found entries are pieces of functions whose start is still unknown (they begin with a `bl`);
  they only run if the game calls that address, which is the case they cover.
- Test build "MSR-nx 0.6.2 test".

## 2026-11-11 (later): 0.6.1 packaged

- run004 (0.6.1 test): Mark hit the same objects with no stop; the run ended with his quit.
- 0.6.1 is 0.6.0 plus the issue 1 fix. Release notes in docs/release-0.6.1.md; zip in
  C:\MSR-nx\release.

## 2026-11-11: issue 1, crash when hitting things (0.6.0)

- JAGSTAX's receipt and Mark's run003: the same stop, "unknown call target", r2 0010187F, lr
  00301779. 0x301776 is `blx r2` in the game's printf-style formatter, calling the character
  writer its snprintf passes in. That writer (Thumb, 0x10187E) is never called directly: its
  address is made from the pc (`ldr r2, =offset` then `add r2, pc`), so neither msr2ds's analysis
  nor ours had it, and with no interpreter behind the dispatcher the call stopped the game.
- Fixed in the generator (tools/gen/decode.py): after walking every function it looks for Thumb
  code addresses built from a pc-relative literal plus pc, adds them as functions and walks again.
  7 found (0x10187E, 0x102932, 0x1050EC, 0x105120, 0x105140, 0x1052D0, 0x105510), now 22,704
  functions. Absolute pointers in the whole image and ARM-mode pc-relative ones turned up no others.
- The stop line now names the target address in the receipt (it was only in the full log).
- Test build "MSR-nx 0.6.1 test".

## 2026-11-10 (noon): 0.6.0 packaged

- 0.6.0: 60 fps option and the graphics thread, "(test)" dropped from their port menu rows, logs off
  the game's thread. The frame gap report leaves out port menu time (sched_resumed) and at 30 fps
  counts only gaps over 35 ms. NACP "MSR-nx" 0.6.0. Release notes in docs/release-0.6.0.md; the zip
  is in C:\MSR-nx\release (README, LICENSE, NOTICE, extract_3ds.py, switch/msr/msr.nro).
- Handheld 60 (GPU work per frame cut by about a third) is the next step when this project resumes.

## 2026-11-10 (late morning): 60 holds docked

- run002 (60fps finish test, docked, CPU 1785, GPU 768): 59.7 to 59.9 pictures a second at 1x and
  59.3 to 59.9 at 1.5x, with 0 to 2 late frames per 5 s (300 frames). Game idle went from about
  1.7 s to 3.5 to 3.9 s per 5 s: the receipt lines written and flushed to the SD card on the game's
  thread (about 100 a second) were the cost. At 1.5x the GPU is idle only about 220 ms per 5 s.
- Stock CPU (1020) is enough: with GPU 460 it made 48, with 307 it made 38 to 42, the GPU busy 98%
  in both and the game idle about 2.9 s. Handheld 60 needs the GPU work per frame cut by about a
  third (VRAM work is about 28% of it, draws the rest).
- The "late" count also counts every frame in 30 fps mode, and the longest gap includes time in
  the port menu; read them only for 60 fps stretches.

## 2026-11-10 (later): graphics thread results, 60fps finish test

- run001 (graphics thread test, docked, CPU 1785, GPU 768): 54 to 59 pictures a second at 1x
  (about 30 before), the same at 1.5x with the GPU nearly full (idle 355 ms of 5 s), 16 to 41 at 2x.
  Handheld stock (GPU 307): 32 to 39 with the GPU busy 98%: handheld 60 needs about 40% less GPU
  work, a separate project.
- At 1x nothing was full (game idle a third, graphics thread busy 40%, GPU idle 40%), so a few
  frames a second run long and miss the 60 Hz slot. Suspect, not a diagnosis: 15,156 receipt lines
  "service: APT:A -> handle 126" (the game opens APT:A every frame), each written and flushed to the
  SD card on the game's thread.
- 60fps finish test: receipt and msr.log lines are kept in memory and written by the main loop once
  a second (msr_log_buffered, msr_log_pump); each service is logged once. New report lines: game
  idle split into waiting for the graphics thread and waiting for the screen or a timer; game
  frames, how many missed a 60 Hz slot, the longest gap.

## 2026-11-10 (morning): 60 fps runs read, the graphics thread

- The 60 fps sessions were in run007 and run018 (the 0.5.0 log clean-up bug, fixed). At 60 the
  game mostly made 30 with stretches of 40 to 55, CPU 1785 and GPU 768 MHz, and the GPU idle about
  60 to 65% of the time: not the GPU.
- Every guest thread and the translation of the game's GX commands ran one after another on core
  0 (the baton), and the main thread (screens, input) was on core 0 too. Now: GX commands (PICA
  lists, transfers, copies, fills, DMA) and the renderer's half of the framebuffer latch go in
  order through a queue to a graphics thread on core 1; their interrupts come back through a ring
  and are delivered whenever a guest thread switches or waits (the idle wait now sleeps in 0.5 ms
  steps). msr_fb is set in order with the drawing. Main thread and sound on core 2.
- Port menu "Graphics thread (test)": On (default) or Off. The receipt adds, per 5 s, the game's
  idle time and the graphics thread's busy time.
- Probe with MSR_GXASYNC=1, 240 s of play: 0 of 75 sampled top pictures differ from the run
  without it.

## 2026-11-09 (night, 2): 60 fps test build

- The game advances by the measured time between frames (msr2ds src/msr/frame_rate.h, read as
  reference): its main loop (0x156450) sleeps until 33 ms have passed. tools/gen/generate.py now
  has PATCHES: cmp/rsb with 33 at 0x156484/0x15648C read msr_frame_limit_ms (33 or 16), and three
  interface updates that load a constant 1/30 s (0x49DFF8, 0x4E3BA4, 0x10C6B4) take the measured
  time when msr_fps60 is set. Each patch checks the instruction it replaces. Four units changed.
- Port menu "Frame rate (test)": 30 (3DS) or 60; at 60 the main loop looks at the screens every
  4 ms instead of every 16.7 ms.
- Probe, 90 s of the intro input: about 58.6 pictures per second at 60 against 30 at 30, and the
  pictures at the same moments match (two identical, the others within a small pan), so the game
  does not run fast.

## 2026-11-09 (night): run 26 read, 0.5.0 release prepared

- Run 26 (test 24): every scaler self-test step matches the CPU at 1.5x and 2x, and Mark saw the
  sharper picture. Docked at 768 MHz: 1.5x holds 30 with the GPU about half busy; 2x holds 29.4 to
  29.6 with the GPU about 70% busy (draws about 2.6 s, VRAM work about 1.0 s per 5 s).
- 0.5.0 build: version shown in the receipt and the NRO (MSR-nx, 0.5.0, icon); GPU sync defaults to
  Fewer waits; the "(test)" labels are gone; test-run extras (pictures every 30 s, renderer dumps,
  pause-view pictures) only with sdmc:/switch/msr/debug; the last ten run folders are kept.
- tools/extract_3ds.py makes code.bin, exheader.bin and romfs.bin from a decrypted .3ds with only
  Python; run on Mark's dump, all three match the sha256 sums from 2026-11-07.
- README (install, controls, port menu), LICENSE (MIT), NOTICE.md (third parties); pack 165
  fragment configurations, 195 shaders.

## 2026-11-09 (late, 7): run 25 read, test 24 (texup rewritten)

- Run 25 (test 23 self-test, on the Switch): upload and read back, imgcopy and hires match the
  CPU at 1.5x and 2x; texup differs at every texel. Texel 0,0 (should be pattern 0,0) came from
  pattern row 87 at 1.5x and row 286 at 2x: the GPU did not take the copied part's last row for
  texels past it, so the clamp (two ?: initializers in one declaration, sizes divided in the
  shader) did not work there as on the CPU. Cause inside the compiled shader not known.
- Test 24: k_texup with the large size worked out on the CPU, each step its own statement and
  min() for the clamps; the self-test now also says which pattern pixel a wrong texel came from.

## 2026-11-09 (late, 6): run 24 read, test 23 (scaler self-test)

- Run 24 (test 22) pictures: the large textures do not match their snapshots (a 1.5x copy's
  texture: content shifted and repeated vertically, mean differences of 5 to 11 levels against
  the snapshot placed where k_texup should put it), and the game's later passes compound that
  into dark, banded screens. vram_ops_test passes the same code on a PC.
- Test 23: at start, the scaler's GPU steps (upload, imgcopy, texup, hires) run on a random
  pattern on the GPU and the same code runs on the Switch's CPU (vram_ref.cpp includes
  vram_ops.inc); the receipt says per step whether they match and where they first differ.

## 2026-11-09 (late, 5): run 23 read, test 22 (scaler diagnostics)

- Run 23 (test 21): still dark at 1.5x and 2x, so the copy engine was not the cause.
- Test 22: with the scaler on, both sticks pressed in also saves the renderer's own images at the
  next large top-screen picture: the render target, the large screen picture, and each copy's
  snapshot and large texture (pNNN_target, _screen, _snapK, _texK), with their sizes, states and
  mean levels in the receipt. That shows at which step the picture goes dark.

## 2026-11-09 (late, 4): run 22 read, test 21

- Run 22 (test 20): 1x fine; 1.5x and 2x nearly black (p039 at 1.5x: a dark, enlarged corner of
  the scene; p046 at 2x: black). The receipt shows the large textures in use (276 to 444 per 5 s).
  vram_ops_test now also checks k_texup at 2x (a doubled snapshot gives the doubled 1x texture):
  passes, so the kernel's arithmetic is not it. The snapshot was taken with dkCmdBufCopyImage,
  which deko3d runs on the copy engine, the one step not done by the compute kernels used
  everywhere else; suspected, not proven.
- Test 21: the snapshot is a compute kernel (k_imgcopy) like the rest.

## 2026-11-09 (late, 3): run 21 read, test 20 (scaled textures for the game's own passes)

- Run 21 (test 19): the large pictures were now shown for nearly every picture (141 to 178 per 5 s,
  0 native), yet Mark saw no sharper picture, and the output pictures (p052 at 2x, p059 at 1x) show
  the same native-size detail. Probe frame plan of frame 1500: the eye's target is copied into a
  texture (GX copy to 0x148200), drawn back into the right eye's target with the glow, copied
  again (0x538A00), drawn into the left eye's target, copied again and drawn once more before the
  transfer to the framebuffer. Each copy went through native-size VRAM, so the detail was lost at
  the first one.
- Test 20: a texture copy of a whole scaled target also snapshots its image; a texture read of
  exactly that copy is made from the snapshot at the scaler's size (k_texup). vram_ops_test: at 1x
  it equals store, the game's copy and the texture decode, formats 0 and 1.

## 2026-11-09 (late, 2): run 20 read, scaler fix built as test 19

- Run 20 (test 18): Mark saw 1.5x blockier than 1x and 2x only smoother. The receipt: the large
  pictures were made (148 to 292 per 5 s) but shown for only 17 to 49 of about 200 presents; the
  rest were the native framebuffer shrunk from the large image (nearest at 1.5x: blocky; 2 x 2
  average at 2x: smoothed). Cause found in the code: the framebuffer check used 4 KB page versions,
  and the framebuffer shares its last page with the left eye's render target, written every frame.
- Test 19: the large picture is dropped only when bytes of its own framebuffer are written. Both
  sticks pressed in, and each automatic picture pair, also save tNNN_screen.png / pNNN_screen.png,
  a picture of the whole Switch output.

## 2026-11-09 (late): run 19 read, test 18 (resolution scaler)

- Run 19 (test 17): the beam switches (slot 0 to 1 and back, four times) and eight pause-view
  switches all logged as meant; Mark confirmed the fixes work. 2 new fragment shaders.
- Test 18, the resolution scaler, port menu "3D screen resolution": 1x, 1.5x, 2x. The top screen's
  3D render targets (240 x 400 in VRAM) and their depth buffers get images that size times the
  scale; viewport and scissor scale with them. Stores, transfers and copies from them shrink the
  image back (2 x 2 average at 2x, nearest at 1.5x) so everything the game reads stays native.
  A display transfer of a whole scaled target into a 240 x 400 framebuffer also makes a
  screen-sized picture from the large image (k_hires), and main_nx.c shows that instead of the
  framebuffer while the framebuffer's VRAM is unchanged since. The receipt counts pictures shown
  each way.
- Checked on the PC (vram_ops_test): stores from 2x and 1.5x images equal storing their average or
  nearest native image; a load into a 2x image repeats each native pixel; k_hires at 1x equals the
  transfer to the framebuffer plus the screen output, both flips. The draws at the larger size run
  only on the Switch.
- Pack: 163 fragment configurations, 193 shaders.

## 2026-11-09 (night): run 17 and 18 read, test 17 (single screen follows the pause menu, beams)

- Run 17 (test 16, docked 768 MHz): VRAM work about 600 to 430 ms per 5 s, stores about 1200 to
  150, right-eye draws run about halved, GPU busy about 40% to 30%, steady 29.6 to 30.
- Run 18 (test 16, handheld, GPU 307 MHz, 11 minutes): mostly 29.5 to 30; GPU busy 75 to 95% in
  busy rooms (draws 2.4 to 3.7 s, VRAM work 1.0 s per 5 s). Dips to 21 to 27 mostly with GPU time
  to spare. Handheld at stock is near the GPU's limit: the scaler will need more speed there.
- Test 17, single screen: the bottom screen is shown while the game's pause menu frame is on it
  (the header line at y 24; found in all 7 pause and Samus screen pictures of runs 10 to 18 and in
  none of the other 40), so closing the menu with B also goes back, and the screen that explains
  a new ability comes up. Minus and plus are only the game's Start there now.
- The top-right HUD crop is the lit beam slot (power beam or ice beam so far), and a new mapping
  "Next beam" (ZR) taps the next slot of the beam column, trying the one after if nothing changed.
- Pack: 161 fragment configurations, 191 shaders.

## 2026-11-09 (evening): run 16 read, test 16 (realigned frame plan, copies from images)

- Run 16 (test 15, docked, 768 MHz): the GPU timers check out (the three parts add to about 5000 ms
  each 5 s). Gameplay held 29 to 30 per second with the GPU busy about 35 to 40% (draws about
  1.3 s, VRAM work about 0.6 s per 5 s). The right eye still ran 10 to 19% as many draws as the
  left (the probe: 3%). A white top screen at 85 s set off the white-out capture; replayed on the
  reference renderer it is the same picture (583 of 96000 pixels differ by rounding), so it is the
  game's own. 7 new fragment shaders came back in fs_new.bin.
- Frame plan: operations were matched to last frame's by position, so one more or one fewer early
  on made everything after it run. Now it looks up to 48 places ahead to line the lists up again.
  Probe, 240 s of play: right-eye draws 23331 to 14473, 0 of 75 sampled top pictures differ from
  the run without it. (MSR_FPPOS=1 gives the old matching.)
- Copies from images: a display transfer or texture copy that reads only a render target the GPU
  drew since its last store now reads the target's image directly (k_transfer_img, k_copy_img in
  vram_ops.inc) instead of storing it to VRAM first. tools/tests/vram_ops_test.cpp checks both
  against store-then-transfer and store-then-copy for the game's cases and every format: all pass.
  Port menu row "Copies (test)": From images (default) or Through VRAM. Only the Switch runs this
  path; the receipt counts copies and transfers made from images.
- Pack: 159 fragment configurations, 189 shaders. White-out autocapture off.

## 2026-11-09 (night): test 14, test 15 (GPU timers)

- Test 14: in single screen the file select screen is shown by itself while it is up (found from
  pixels of its frame), back to the top screen when the game loads.
- Right-eye reuse (gpu/eye_reuse.c) was built and checked in the probe: replays of autocapture1
  and capture1 gave top and bottom framebuffers identical to runs without it. But the 240 s
  gameplay probe without it already ran only 23331 right-eye draws against 679648 left-eye draws
  (3.4%): the frame plan has been skipping the unseen right eye since test 9, and the Switch logs
  show the same plan at work. Reuse can save at most those few percent, so it is not in the menu;
  the code stays, off, for the probe (MSR_EYE=1). Two bugs found on the way: fresh tokens repeated
  (see pitfalls) and the eyes' depth buffers were learned from passes that name a depth buffer
  without using it.
- Test 15: GPU timers. Timestamps around each part of the GPU's work give, every 5 s in the
  receipt, "GPU time: draws, VRAM work, elsewhere or idle" in ms (the three should add up to about
  5000, which checks the tick conversion), plus "eyes: left N draws run of M, right N run of M".
  This tells whether test 16 (GX work kept on GPU images) or the draws themselves are where the GPU
  time goes.

## 2026-11-09 (evening): test 12 results, test 13

- Run013 (handheld): Fewer waits recorded about 62% of the barriers Safe did (3952 of 6384) with
  no visible frame rate change. Raising the GPU to 768 MHz with sys-clk made the game much smoother
  for Mark; the main thread's GPU wait fell from about 2.5 s to about 0.9 s per 5 s. The GPU clock
  is the handheld limit; the CPU clock barely matters.
- Test 13: GPU clock setting (system default, 460, 614, 768 MHz; reapplied after docking changes,
  system clocks restored at exit), single-screen HUD drawn with blending (dark backgrounds
  see-through, bright text solid), and in single screen a minus or plus tap sends Start and shows
  the map, another tap goes back.

## 2026-11-09 (late afternoon): tests 11/11b results, test 12 (single screen, GPU sync test)

- Runs 011/012 (handheld, stock): menu, clock switch, pause and settings all worked; 26 shaders
  compiled in play (one vertex shader, 1.9 s, interpreter meanwhile); general shader unused. Mostly
  28.5 to 30; two GPU-bound dips to about 20 (199 to 204 s, 269 to 274 s) with the main thread
  waiting 1.6 to 2.4 s of every 5 for the GPU and nothing compiling.
- Test 12: single-screen layout (bottom-screen readouts cut out and drawn at 2x on the top screen
  while the game's HUD frame is visible; minus tap toggles the map), frame counter, and a port menu
  "GPU sync (test)" row: Safe (every barrier, all caches), Fewer waits (no barrier when nothing was
  recorded since the last), Lean (also no L2 invalidate). Barrier counts go to the receipt. Pack:
  152 fragment configurations, 181 shaders.

## 2026-11-09 (afternoon): test 10 results, test 11 (vertex compiles, port menu)

- Test 10 (docked): the four pack configurations compiled on the Switch drew identically to the
  pack's; 20 shaders compiled in play at about 0.9 s each; the general shader was never used; 29.5
  to 30 pictures per second throughout except 231 to 236 s (about 21), when three new vertex
  shaders ran on the interpreter (462 draws).
- Test 11: runtime/gpu/vsgen.c is pica2glsl.py in C (tools/tests/vsgen_test.sh: identical output on
  all 51 dumped configurations), so vertex shaders missing from the pack are compiled on the Switch
  too (the interpreter draws meanwhile). Two compile threads were not done: uam's front end is
  shared global state (glsl_frontend_init/exit), and on the host the front end, not the optimizer,
  is most of the time (opt levels 0 to 3 all about 120 ms).
- Port menu (runtime/switch/port_menu.c): hold minus, game paused (os/sched.c pause point, clock
  without the paused time), screen layout (top large with bottom small, side by side, stacked, top
  only), CPU clock (stock 1020 or boost 1785 MHz), mapping of the 3DS A, B, X, Y, L, R, Start and
  Select to Switch buttons; saved to sdmc:/switch/msr/settings.ini. A minus tap still reaches the
  game as Select. Touch follows the layout. Pack: 128 fragment configurations, 156 shaders.

## 2026-11-09 (midday): test 9, shaders compiled on the Switch

- Test 9: no white-out in a new area, but the start-up self-test answered the question: the general
  fragment shader differs from the pack's in 84 of 93 configurations, the rewritten one exactly as
  much as test 8's. Local memory was not the cause; the general shader is wrong on the Switch GPU
  for reasons still unknown. With every shader in the pack the game holds 30 pictures per second at
  handheld clocks; the slow spots are configurations missing from the pack.
- Test 10: uam (devkitPro's deko3d shader compiler, pinned in tools/switch/uam/build.sh) is built for
  the Switch and linked in (about 2.3 MB). A missing fragment configuration is specialized on the
  Switch exactly as fsgen.py does (checked byte for byte on the host), compiled on a worker thread,
  and saved to sdmc:/switch/msr/shadercache, which is loaded at start. Its draws sit out until the
  shader is ready; the general shader is only a fallback if a compile fails. The self-test now also
  compiles four pack configurations on the Switch and compares them with the pack's. 112 fragment
  configurations in the pack (19 from run009).

## 2026-11-09 (afternoon): test 8, white-out traced to the general fragment shader

- Test 8: the white-out came back in new areas; the build's own detector caught it and saved a
  capture (autocapture1.bin, run008). Replaying that frame in the probe on the reference renderer
  gives the correct cave picture from the same starting VRAM and command lists, so the fault is in
  the Switch renderer, not in game state. The scene's draws only read textures from FCRAM, the
  bottom screen came out about 3 times too bright as well, and the bloom chain matches.
- Two findings: (1) the fragment key used bit 63 both as part of the hash and as the early-depth
  flag, so 11 of the 27 configurations reported missing were in the pack and still ran on the
  general shader; (2) the general fragment shader is the only shader with local memory (2048 bytes
  per warp, from arrays indexed at run time), and tests 3 to 8 only went bright or white where it
  drew. Neither is proven to be the white-out yet.
- For test 9: keys keep bit 63 clear (the existing pack stays valid), the general shader has no
  arrays (uam: 0 bytes of local memory, 85 registers), 16 new configurations from run008 in the
  pack (93 fragment configurations, 116 shaders), and a start-up self-test that draws every pack
  configuration with the pack's shader, the new general shader and test 8's, and writes which
  differ to the receipt with a picture (selftest.png).
- Frame plan checked against the capture: the skipped operations in that frame (right eye copies
  and its glow chain) only fed draws that a later full-screen draw replaced.

## 2026-11-09 (day): tests 6 to 7

- Test 6 crashed at start (guest memory read before it was mapped; graphics-only queue). Test 6b ran
  the title at 28 to 30 pictures per second, then crashed in a cutscene: command memory only freed
  by waiting flushes (Atmosphere crash report + addr2line on the kept msr.elf). Test 6c: command and
  dynamic memory go around fenced rings; playable, 30 at the start, 6 to 9 in areas with fragment
  configurations missing from the pack; GPU at 307 MHz (handheld).
- White-out (whole screen white with blurred yellow): seen in tests 5 and 6c, in the same kind of
  area. The Switch shaders' lighting and combiner code matches the reference line by line; cause
  unknown. runtime/gpu/capture.c records one frame (ZL + ZR + minus on the Switch); the probe
  replays it on the reference renderer (MSR_REPLAY). Self-check: a title frame and a gameplay frame
  captured and replayed in the probe give byte-identical VRAM.
- Test 7: 11 more fragment configurations, early-depth variants for z-buffer draws, screen output
  waits on its own fence instead of the whole queue under the lock, audio time stretching.

## 2026-11-09 (morning): VRAM on the GPU, vertex fetch on the GPU

- The 3DS VRAM lives in Switch GPU memory. Fills, display transfers, texture copies, DMA into VRAM,
  render target stores and loads, texture decoding from VRAM and the screen conversion run as
  compute shaders from runtime/gpu/dk/vram_ops.inc. tools/tests/vram_ops_test.cpp runs the same
  source on the CPU against the reference code: all cases byte-identical (every transfer format and
  mode, all 14 texture formats, the game's own parameter sets).
- Vertex fetch: pica_vertex_layout gives each shader input's loader, offset, type and size; the
  game's vertex bytes are copied as they are and decoded in the vertex shader. Probe check
  (MSR_VFETCH_CHECK) over 200 s: 504804 draws, 359 million inputs, no difference.

## 2026-11-08 (night): tests 4 and 5, right eye skipped

- Test 4 (one launch cycling four shader modes, pictures saved by the build): mode 1 (translated
  vertex shaders, specialized fragment shaders) looked correct and ran about 10 pictures per second
  at CPU 1020 / GPU 307 / memory 1331 MHz; the old shaders ran 3 to 7. Mode 1 is now the only mode.
- Fragment specialization (tools/shaders/fsgen.py): pica_fsh.glsl with the configuration registers
  as constants; 33 configurations, 9 to 39 registers, no spill.
- The game renders both eyes every frame (its slider read at 0x21B630 returns 0, both eyes are drawn
  anyway). runtime/gpu/frame_plan.c records each frame's GPU operations with the memory they read
  and write, works out which ones feed the shown left framebuffers, and skips the rest next frame
  when the same operation comes up at the same position. Probe check over 240 s of title, intro and
  gameplay: 41% of GPU operations skipped, all 150 saved pictures byte-identical to a run without
  skipping (MSR_NOSKIP=1).
- Readbacks go through a CPU-cached buffer (the uncached dynamic area cost about 2 ms each).
- Remaining costs to attack next: texture copies and display transfers of GPU pictures run through
  the CPU (readback, convert, re-upload), and vertex attributes are decoded on the CPU.

## 2026-11-08 (afternoon and evening): Switch tests 1 to 3, speed

- Switch test 1 (deko3d renderer): reached the title screen, picture upside down (reflected top to
  bottom). Cause, from deko3d's source: OriginLowerLeft sets HAL_TRANSFORM_FLIP_V on the window; our
  present path blits rows in memory order. Fix: screen pictures are stored bottom to top. Confirmed
  fixed by test 2.
- Probe profile (gprof, 14 s of game time): 85% of CPU time was display transfers (bloom chain and
  screen output, about 240 per second) done with float colors. Integer, specialized loops: 6.5 s to
  2.0 s, every saved frame byte-identical. RGBA8 surface readback and upload walk 8x8 tiles.
- Switch test 2: speed meter in the receipt. 1.4 pictures per second; per 5 s, about 4.4 s waiting
  for the GPU, 70 ms of transfers, 95 ms of vertex fetch. Button presses reach the game (A works when
  held, the game was too slow to see short presses).
- Cause of the GPU time, measured from the .dksh headers: the vertex interpreter shader used 255
  registers and 43520 bytes of spill per warp. The fragment uber-shader: 73 registers, 2048 bytes.
- Vertex shader translation (tools/shaders/pica2glsl.py): each configuration (program reachable from
  the entry point, swizzles, output map) becomes its own GLSL shader with plain registers and
  structured control flow; the same text compiles as C++ for the probe's check. 12 configurations
  cover the title screen, intro and first gameplay; the check compared 7.2 million vertices against
  the reference interpreter with no difference. Translated shaders: 20 to 47 registers, no spill.
  Pack format: shaders.pack (built from game data, SD card only). Misses fall back to the interpreter
  and are saved to vs_new.bin. Queue scratch raised to 0xAA00 per warp for that fallback.
- Probe statistics: two 240x400 render targets, no draw samples a render target directly (the game
  copies them with texture copies first), 4 display transfers and about 3 texture copies per frame.

## 2026-11-08 (early morning): first pictures, title screen, gameplay (cloud probe)

- PICA200 command processor, vertex shader interpreter and a software reference renderer (probe
  only, never shipped) write PNG frames. First frame: planet SR388.
- View matrices were NaN: cfg block 0x50005 (stereo camera settings) was answered with zeros and
  the game divided by it. Retail defaults now. Found with a NaN-check build of the generated code.
- Title screen: triangle culling was the wrong way round (every 2D layer culled) and clamp-to-border
  wrap always read texel 0 (final composite black). Fixed.
- File select, story intro, save data written (profile0/*.bmssv), then gameplay.
- "Frozen" first scene: Samus moves with the circle pad, not the d-pad; she was invisible because
  w-buffer depth was computed as w * scale (negative, clamped to 0) instead of (z/w * scale +
  offset) * w. Fixed: Samus on her gunship, running and jumping.
- Native DSP audio: 24 voices (PCM8, PCM16, DSP-ADPCM), status reports, mixer with aux busses,
  output ring for the platform layer, WAV dump in the probe.
- Probe speed: pixel work only for saved frames; 20 s of game time runs in about 19 s.
- Probe options: MSR_SECONDS, MSR_FRAME_EVERY, MSR_FRAMES_AFTER, MSR_INPUT (buttons and circle pad
  over game-time ranges), MSR_WAV, MSR_DRAWLOG, MSR_DUMPRT.

## 2026-11-07 (night): probes 5 to 9 in the cloud (Claude runs the probe loop)

- Probe 6: native fs:USER (SelfNCCH RomFS from romfs.bin offset 0x1000) and cfg:u; the RomFS opened
  and read, then the main thread spun in an ldrex/strex lock slow path (F_0018BA84) on an
  uninitialized lock at 0x7C9D64.
- Probe 7: thread scheduler (`runtime/os/sched.c`): one host thread per guest thread, a baton so
  one runs at a time, strict priority (lower number first), handover at kernel calls, events with
  reset types, recursive mutexes, semaphores, address arbiter wait/signal, sleeps and timeouts on a
  virtual clock. Worker threads ran, but the spin stayed. Probe 6's guess (workers set the lock up)
  was wrong.
- Cause found in the code: F_004271E0 sets the lock up only if F_00428730 succeeds; it returned
  0xC8A0A801 because the byte at 0x76C9E1 was 0. That byte is the "component loaded" output of
  dsp::DSP LoadComponent (0x1ADE10 stores reply word 2 there); the stand-in reply gave 0.
- Probe 8: native dsp::DSP (accepts the firmware upload, audio pipe answers like the firmware,
  semaphore and interrupt events). Past the lock: 12 threads, gsp RegisterInterruptRelayQueue,
  GX TriggerCmdReqQueue, then every thread waiting (main on an arbiter, the GSP thread on its
  interrupt event).
- Probe 9: periodic hardware events on the virtual clock (vblank 59.83 Hz, DSP frame 4.89 ms), the
  GSP interrupt relay queue, GX commands (DMA and memory fill done natively; command lists, display
  transfers and texture copies acknowledged until the renderer exists). Reached hid:USER, then an
  unexpected return at 0x1010A8: `blx 0x2FE048`, the compiler's Thumb switch helper
  (__ARM_common_switch8, byte table after the call). Generator now turns it into a switch.
- Probe 10: crash reading guest address 4 while loading effect assets: the name pointer was wrong.
  `add r1, pc, #112, #30` (a non-canonical rotated immediate, 654 such ADR forms in the game) was
  emitted with the unrotated byte. Fixed: data-processing immediates come from the encoding; the
  instruction test sampler now takes every operand shape (a per-kind cap had hidden this one).
- Probe 11: the asset loader ran through; then fs OpenArchive save data and a stand-in OpenDirectory
  led the game to err:f ThrowFatalError. Added a save data archive in a host folder (format,
  open/create/delete/rename files and folders, directory listing, read/write/size), and err:f now
  stops the probe with the game's error.
- Probe 12: the main thread woke every vblank and slept again: it waits for the GSP to take its
  framebuffer swap (dirty flag in shared memory 0x200). The vblank now latches swaps.
- Probe 13: the game runs its frame loop: about 278 frames in 20 s of game time, each with 8 GPU
  command lists, display transfers and swaps on both screens. Next: the PICA200 command processor.

## 2026-11-07 (evening): probes 1 to 3 on Mark's PC

- Probe 1: the generated code ran from the entry point; the game looped on svc QueryMemory
  (stand-in gave no region info). Fixed: QueryMemory answers from a region table.
- Probe 2: startup reached srv: (RegisterClient), APT:A (cmd 0x0101), heap 0x08000000 size 0x40000,
  linear heap 0x14000000 size 0x37C0000, then "lost control" at 0x0016E754.
- Probe 3 (unexpected-return logging): the constructor loop at 0x104D3C (init_array 0x6FDF18, 1204
  relative entries) called entry 46 (0x603B8C), which tail-calls the false entry 0x610074; that
  function's generated body started at 0x107CB0 (lowest address, a veneer reached by a branch)
  instead of its entry. Cause: functions were emitted in address order with no jump to the entry.
  1,185 of 22,697 functions had code below their entry. Fixed: `goto L_entry` first.
- Lookup now refuses a Thumb target that the function list has as ARM.
- Probe 4: past the constructor at 0x603B8C (new svc 27 DuplicateHandle); stopped at an undetected
  jump table, `ldrlo pc, [pc, r4, lsl #2]` at 0x42571C with its `cmp r4, #6` five instructions
  earlier (stores in between). The jump was taken as a return. Fixed: search 16 instructions back,
  `lo` tables have n entries (`ls` n + 1). Tables found: 141, the same as msr2ds. The 7 remaining
  non-stack loads into pc first switch over the function's block starts.

## 2026-11-07 (day): generator, instruction tests, probe runtime

- 3dsrecomp cross-check (Mark's PC): 22,959 functions, 90.6% code, 5.1% unreached, same largest
  unreached runs as msr2ds. msr2ds's list (22,697) is the base.
- Our generator (`tools/gen`): decoder walks all 22,697 functions (1,418,854 instructions, 107 ARM
  and 39 Thumb instruction ids); translator to C; whole-game output 27 units, 13 untranslated
  instructions (12 user-mode ldm/stm, 1 cdp: privileged forms an application cannot run, so data
  between functions; logged if ever reached).
- Instruction tests (`tools/gen/test_insns.py`) against Unicorn (ARM1176), 751 instruction samples
  x 16 random states: all pass except accesses whose address wraps past 0xFFFFFFFF (Unicorn wraps to
  0; our window does not; games never do this).
- Bugs the tests found and fixed: capstone's update_flags is set for adc/rsc without S (now read
  from bit 20), capstone misses post-indexing for ldrd/strd (now read from the P bit), ARM shift
  aliases with two operands, str pc stores pc + 8.
- One 5 MB unit compiles at -O2 in 45 s on the cloud machine.
- Probe runtime: 4 GiB window (VirtualAlloc reserve, commit on demand), dispatcher for register
  calls/jumps, first 3DS kernel calls (memory, handles, ticks, ports, srv:GetServiceHandle; other
  IPC answered with stand-in success and logged), crash handler with the last 64 functions entered.
  Linux and MinGW-w64 compile checks pass.

## 2026-11-07: kickoff

- Dump: decrypted USA cartridge, `Metroid - Samus Returns (USA) (En,Fr,Es).3ds`, NoCrypto,
  title 00040000001BB200, product CTR-P-A9AE, SHA-1 b8c678dc4ea32c661e020dc264440c4209374ded
  (not checked against a dump database).
- Extracted with TriAevum `ctr_rom.py` and msr2ds `ctr.py`; both give the same code.bin.
  code.bin sha256 669090e6caeef405aaf4d2b884749460f8f0b868ecd158c7f1943ac235c102c6 (6,754,304 bytes),
  exheader.bin sha256 1ebde6cc7304affc99417af4fd9cd748057d0e2ba38e8d32650042801c322fa6,
  romfs.bin sha256 4e1884ae07f531023f75a00e1d5b7c2c57badd2ca18708829dac451fd46a79df (709,132,288 bytes).
- Layout: text 0x00100000 (6,047,816 bytes), rodata 0x006C5000 (238,056), data 0x00700000
  (459,128), bss 384,528. Title name in the exheader: MATADORA. No CRO modules found in the RomFS.
- msr2ds `analyze.py` on our dump: 22,697 functions (21,833 ARM, 864 Thumb), 1,373,701
  instructions, 217,358 VFP instructions, 164 svc sites, 141 jump tables, 1 unresolved indirect
  jump (0x20CAD8). Matches msr2ds's published numbers.
- Renderer direction: deko3d first (TriAevum-Switch's precompiled package plus uber fallback
  solves runtime PICA shaders; render thread CPU 34.3% to 20.5% vs Mesa GL on OoT3D). Vulkan (NVK)
  is the fallback.
- Workflow: PC bring-up for game logic and services, Switch for renderer, speed and controls.
- Blocked: building fearkov/3dsrecomp from the session (safety check on building outside code).
  Mark can run it in PowerShell for the cross-check; not blocking.
