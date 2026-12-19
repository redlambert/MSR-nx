#!/bin/bash
# MSR-nx: builds msr.nro on your own PC from your own game files. It first brings in what was
# uploaded to the fork on GitHub, then builds the port's own code here too, so after an upload this
# one command is all a new build needs (no repo ZIP, no new kit download).
#
# Run in devkitPro's MSYS2 terminal (Start, devkitPro, MSYS2), from anywhere:
#
#     bash /c/MSR-nx-src/tools/switch/local_build.sh /c/MSR-game /c/MSR-kit
#
#   <game folder>  holds code.bin and exheader.bin (made by extract_3ds.py), and official.nro
#                  (the official release's msr.nro) for its precompiled shaders
#   <kit folder>   an unzipped "msr-kit" download: only its libuam.a (the shader compiler that runs
#                  on the Switch) and analyze.py (msr2ds's function finder) are used; both rarely
#                  change, so any recent kit does
#
# The folder this script is in becomes a copy of github.com/redlambert/MSR-nx (main) each run: files
# the fork has are written over, files it doesn't have (build/local with the translated game code)
# stay. Never edit files here by hand; upload to the fork instead.
#
# Built output: build/local/out/msr.nro, and the same file in a zip in your Downloads folder
# (MSR-nx_<version>.zip, holding switch/msr/msr.nro) to copy onto the SD card.
#
# Needs: devkitPro with switch-dev and uam, git, and Python 3 with capstone
# (py -3 -m pip install capstone). Game files and everything made from them stay in build/local/
# on this PC. Never commit it.
#
# The first build translates and compiles the game's code (about 15 to 60 minutes, depending on
# the PC). After that only what changed is compiled again.

set -e

REPO_URL="https://github.com/redlambert/MSR-nx.git"
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$REPO"

fail() {
    echo
    echo "error: $1"
    exit 1
}
unix_path() {
    if command -v cygpath > /dev/null 2>&1; then cygpath -u "$1"; else echo "$1"; fi
}
win_path() {
    if command -v cygpath > /dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi
}
fmt_time() {
    printf '%d:%02d' $(($1 / 60)) $(($1 % 60))
}
# progress bar: done, total, start time (seconds)
bar() {
    local d=$1 t=$2 s=$3 w=30
    local el=$(( $(date +%s) - s ))
    local f=$w
    [ "$t" -gt 0 ] && f=$(( d * w / t ))
    local left="working it out"
    if [ "$d" -gt 0 ] && [ "$d" -lt "$t" ]; then left="about $(fmt_time $(( el * (t - d) / d ))) left"; fi
    [ "$d" -ge "$t" ] && left="done"
    printf '\r    [%-30s] %d of %d, %s elapsed, %s   ' "$(printf '%*s' "$f" '' | tr ' ' '#')" "$d" "$t" "$(fmt_time "$el")" "$left"
}
# runs a command in the background with its output in a log file and an elapsed-time line, for
# steps with no count to show: with_timer <label> <log file> <command...>
with_timer() {
    local label="$1" log="$2"; shift 2
    local s=$(date +%s)
    "$@" > "$log" 2>&1 &
    local pid=$!
    while kill -0 "$pid" 2> /dev/null; do
        printf '\r    %s, %s elapsed   ' "$label" "$(fmt_time $(( $(date +%s) - s )))"
        sleep 1
    done
    local rc=0
    wait "$pid" || rc=$?
    printf '\r    %s, %s elapsed   \n' "$label" "$(fmt_time $(( $(date +%s) - s )))"
    return $rc
}

[ -n "$1" ] && [ -n "$2" ] || fail "usage: bash /c/MSR-nx-src/tools/switch/local_build.sh /c/MSR-game /c/MSR-kit"
GAME="$(unix_path "$1")"
KIT="$(unix_path "$2")"

export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
B=build/local

# ---- the fork's latest files -----------------------------------------------------------------
echo "[1/8] Bringing in the fork's latest files from GitHub"
command -v git > /dev/null || fail "git not found. In this terminal run: pacman -S --needed git"
if [ ! -d .git ]; then
    echo "    first run: making this folder a copy of $REPO_URL (build/local is kept)"
    git init -q
    git remote add origin "$REPO_URL"
fi
git config core.autocrlf false
BEFORE="$(git rev-parse -q --verify HEAD 2> /dev/null || echo none)"
git fetch -q --depth 1 origin main || fail "could not reach GitHub (the message above says why)"
git reset -q --hard FETCH_HEAD
AFTER="$(git rev-parse HEAD)"
echo "    commit ${AFTER:0:7}: $(git log -1 --format=%s)"
# an update may have changed this script while bash was running the old copy: start the new one
if [ "$AFTER" != "$BEFORE" ] && [ -z "$MSR_BUILD_RESTARTED" ]; then
    echo "    updated: starting the new build script"
    export MSR_BUILD_RESTARTED=1
    exec bash "$REPO/tools/switch/local_build.sh" "$@"
fi
VERSION="$(sed -n 's/^#define MSR_VERSION "\([^ "]*\).*/\1/p' runtime/switch/main_nx.c)"
[ -n "$VERSION" ] || VERSION="local"
echo "    MSR-nx $VERSION"

# ---- tools -----------------------------------------------------------------------------------
echo "[2/8] Checking tools"
command -v aarch64-none-elf-gcc > /dev/null || fail "devkitA64 not found. In this terminal run: pacman -S --needed switch-dev"
command -v nacptool > /dev/null || fail "nacptool not found. In this terminal run: pacman -S --needed switch-dev"
command -v elf2nro > /dev/null || fail "elf2nro not found. In this terminal run: pacman -S --needed switch-dev"
[ -f "$DEVKITPRO/libnx/lib/libdeko3d.a" ] || fail "deko3d not found. In this terminal run: pacman -S --needed switch-dev"
UAM_BIN=""
for u in "$DEVKITPRO/tools/bin/uam.exe" "$DEVKITPRO/tools/bin/uam"; do
    if [ -f "$u" ]; then UAM_BIN="$u"; break; fi
done
[ -n "$UAM_BIN" ] || fail "uam (deko3d's shader compiler) not found. In this terminal run: pacman -S --needed switch-dev uam"
export UAM="$(win_path "$UAM_BIN")"

PY=""
for p in py /c/Windows/py.exe python3 python; do
    if command -v "$p" > /dev/null 2>&1 && "$p" -c "import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)" > /dev/null 2>&1; then
        PY="$p"
        break
    fi
done
[ -n "$PY" ] || fail "Python 3 not found. Install it from python.org (tick 'Add python.exe to PATH'), then reopen this terminal"
# The Windows launcher (py) follows a script's first line ("#!/usr/bin/env python3"), which in MSYS2
# finds MSYS2's own Python instead of the one with capstone; -3 makes it take Windows Python 3.
PYA=""
case "$(basename "$PY")" in py|py.exe) PYA="-3" ;; esac
pyrun() { "$PY" $PYA "$@"; }
pyrun -c "import capstone" > /dev/null 2>&1 || fail "capstone not installed. In PowerShell run: py -3 -m pip install capstone"

# ---- inputs ----------------------------------------------------------------------------------
echo "[3/8] Checking the game files and the kit"
[ -f "$GAME/code.bin" ] || fail "no code.bin in $GAME"
[ -f "$GAME/exheader.bin" ] || fail "no exheader.bin in $GAME"
[ -f "$KIT/libuam.a" ] || fail "no libuam.a in $KIT (unzip an msr-kit download there)"
[ -f "$KIT/analyze.py" ] || fail "no analyze.py in $KIT (unzip an msr-kit download there)"

mkdir -p "$B/extract" "$B/gen" "$B/nxobj" "$B/nxrt" "$B/out"
cp "$GAME/code.bin" "$GAME/exheader.bin" "$B/extract/"
cp "$KIT/analyze.py" "$B/analyze.py"

pyrun - "$B/extract" <<'PY'
import hashlib
import importlib.util
import json
import struct
import sys

d = sys.argv[1]
spec = importlib.util.spec_from_file_location('x', 'tools/extract_3ds.py')
x = importlib.util.module_from_spec(spec)
spec.loader.exec_module(x)
for name in ('code.bin', 'exheader.bin'):
    got = hashlib.sha256(open(d + '/' + name, 'rb').read()).hexdigest()
    if got != x.EXPECTED[name]:
        sys.exit('error: ' + name + ' is not from the supported game version (USA)')

exh = open(d + '/exheader.bin', 'rb').read()
code = open(d + '/code.bin', 'rb').read()


def segment(offset):
    address, pages, size = struct.unpack_from('<III', exh, offset)
    return {'address': address, 'pages': pages, 'size': size}


layout = {
    'title': exh[:8].rstrip(b'\0').decode('ascii', 'replace'),
    'program_id': '00040000001BB200',
    'text': segment(0x10),
    'rodata': segment(0x20),
    'data': segment(0x30),
    'bss_size': struct.unpack_from('<I', exh, 0x3C)[0],
    'code_size': len(code),
}
open(d + '/layout.json', 'w').write(json.dumps(layout, indent=2))
print('    game files OK')
PY

# ---- translate (only when the generator or the CPU headers changed) --------------------------
# extra_entries.txt in the game folder (optional): functions the receipt said ran on the interpreter,
# one "0xADDRESS" per line (odd = Thumb), translated like the rest from the next build on
EXTRA=""
if [ -f "$GAME/extra_entries.txt" ]; then EXTRA="$GAME/extra_entries.txt"; fi
STAMP=$(cat tools/gen/*.py runtime/cpu/*.h runtime/os/*.h "$KIT/analyze.py" $EXTRA | sha256sum | cut -c1-16)
if [ -f "$B/gen/table.c" ] && [ "$(cat "$B/stamp" 2>/dev/null)" = "$STAMP" ]; then
    echo "[4/8] Game code already translated: skipping"
else
    echo "[4/8] Translating the game code to C (a few minutes)"
    rm -rf "$B/gen" "$B/nxobj"
    mkdir -p "$B/gen" "$B/nxobj"
    with_timer "finding the game's functions" "$B/analyze.log" pyrun "$B/analyze.py" "$B/extract" || fail "analyze.py failed (see $B/analyze.log)"
    EXTRA_W=""
    [ -z "$EXTRA" ] || EXTRA_W="$(win_path "$EXTRA")"
    with_timer "writing the C code" "$B/generate.log" pyrun tools/gen/generate.py "$B/extract" "$B/extract/functions.csv" "$B/gen" $EXTRA_W || fail "generate.py failed (see $B/generate.log)"
    echo "$STAMP" > "$B/stamp"
fi

# ---- compile the game code (only units not yet compiled) -------------------------------------
echo "[5/8] Compiling the game code (the first time is the long part)"
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
FLAGS="-O2 $ARCH -ffunction-sections -fdata-sections -w -fno-strict-aliasing -ffp-contract=off -D__SWITCH__ -Iruntime/cpu -Iruntime/os -I$B/gen"
export FLAGS B
JOBS=$(nproc)
for f in "$B"/gen/unit_*.c "$B/gen/table.c"; do
    o="$B/nxobj/$(basename "$f" .c).o"
    if [ ! -f "$o" ] || [ "$f" -nt "$o" ]; then
        echo "$f"
    fi
done > "$B/todo.txt"
todo=$(wc -l < "$B/todo.txt")
total=$(ls "$B"/gen/unit_*.c "$B/gen/table.c" | wc -l)
echo "    $todo of $total units to compile, $JOBS at a time"
rm -f "$B/failed.txt" "$B/done.txt"
touch "$B/done.txt"
if [ "$todo" -gt 0 ]; then
    T0=$(date +%s)
    xargs -a "$B/todo.txt" -P "$JOBS" -I{} sh -c '
        f="{}"
        b=$(basename "$f" .c)
        if aarch64-none-elf-gcc $FLAGS -c "$f" -o "$B/nxobj/$b.o.tmp" 2> "$B/nxobj/$b.err"; then
            mv "$B/nxobj/$b.o.tmp" "$B/nxobj/$b.o"
            rm -f "$B/nxobj/$b.err"
        else
            echo "$b" >> "$B/failed.txt"
        fi
        echo "$b" >> "$B/done.txt"' &
    XP=$!
    while kill -0 "$XP" 2> /dev/null; do
        bar "$(wc -l < "$B/done.txt")" "$todo" "$T0"
        sleep 1
    done
    wait "$XP" || true
    bar "$(wc -l < "$B/done.txt")" "$todo" "$T0"
    echo
fi
if [ -f "$B/failed.txt" ]; then
    for b in $(cat "$B/failed.txt"); do cat "$B/nxobj/$b.err" 2> /dev/null | head -20; done
    fail "these units did not compile: $(tr '\n' ' ' < "$B/failed.txt")"
fi

# ---- the port's own code and shaders (what the msr-kit download used to hold) ----------------
echo "[6/8] Building the port's own code"
with_timer "the renderer's shaders" "$B/mkshaders.log" pyrun tools/switch/mkshaders.py "$(win_path "$REPO/runtime")" "$(win_path "$REPO/$B")" || { cat "$B/mkshaders.log"; fail "the renderer's shaders did not compile (see above)"; }
# the same files and flags as tools/switch/nxbuild.sh (the GitHub kit), read from it so the two match
RT="$(sed -n 's/^for f in \(.*\); do$/\1/p' tools/switch/nxbuild.sh)"
[ -n "$RT" ] || fail "could not read the runtime's file list from tools/switch/nxbuild.sh"
CFLAGS="-O2 $ARCH -ffunction-sections -fdata-sections -fno-strict-aliasing -ffp-contract=off -Wall -Wno-unused -Wno-format-truncation -D__SWITCH__ -I$DEVKITPRO/libnx/include -Iruntime/cpu -Iruntime/os -Iruntime/gpu -I$B/nxout"
export CFLAGS
rm -rf "$B/nxrt"
mkdir -p "$B/nxrt"
{
    for f in $RT; do echo "gcc runtime/$f $(basename "$f" .c).o"; done
    echo "gxx runtime/gpu/dk/vram_ref.cpp vram_ref.o -fno-exceptions -fno-rtti -Iruntime/gpu/dk"
    echo "gcc runtime/os/music_decoders.c music_decoders.o -w"
    echo "gxx runtime/os/music_mods.cpp music_mods.o -std=gnu++17"
} > "$B/rt_todo.txt"
rt_total=$(wc -l < "$B/rt_todo.txt")
rm -f "$B/rt_failed.txt" "$B/rt_done.txt"
touch "$B/rt_done.txt"
T0=$(date +%s)
xargs -a "$B/rt_todo.txt" -P "$JOBS" -L 1 sh -c '
    cc=aarch64-none-elf-gcc
    [ "$0" = gxx ] && cc=aarch64-none-elf-g++
    src="$1"; obj="$2"; shift 2
    if ! $cc $CFLAGS "$@" -c "$src" -o "$B/nxrt/$obj" 2> "$B/nxrt/$obj.err"; then
        echo "$src" >> "$B/rt_failed.txt"
    fi
    echo "$src" >> "$B/rt_done.txt"' &
XP=$!
while kill -0 "$XP" 2> /dev/null; do
    bar "$(wc -l < "$B/rt_done.txt")" "$rt_total" "$T0"
    sleep 1
done
wait "$XP" || true
bar "$(wc -l < "$B/rt_done.txt")" "$rt_total" "$T0"
echo
if [ -f "$B/rt_failed.txt" ]; then
    cat "$B"/nxrt/*.err 2> /dev/null | grep -v "^ *$" | head -40
    fail "these runtime files did not compile: $(tr '\n' ' ' < "$B/rt_failed.txt")"
fi

# ---- the shader pack, from the official msr.nro --------------------------------------------------
echo "[7/8] Shader pack"
PACKOBJ=""
rm -f "$B/shaders.pack"
if [ -f "$GAME/official.nro" ]; then
    pyrun - "$(win_path "$GAME/official.nro")" "$(win_path "$REPO/$B/shaders.pack")" <<'PY'
import struct
import sys

nro = open(sys.argv[1], 'rb').read()
found = None
start = 0
while True:
    i = nro.find(b'MSRVSPK1', start)
    if i < 0:
        break
    start = i + 1
    if i % 256:
        continue
    count = struct.unpack_from('<I', nro, i + 8)[0]
    if not 0 < count < 100000:
        continue
    end = 0
    ok = True
    last_key = -1
    for k in range(count):
        key, pos, size = struct.unpack_from('<QII', nro, i + 16 + 16 * k)
        if key <= last_key or pos % 256 or size == 0 or i + pos + size > len(nro) or nro[i + pos:i + pos + 4] != b'DKSH':
            ok = False
            break
        last_key = key
        end = max(end, pos + size)
    if ok:
        found = (i, end, count)
        break
if not found:
    print('    no shader pack found in official.nro: building without one')
    sys.exit(0)
i, end, count = found
end = (end + 255) & ~255
open(sys.argv[2], "wb").write(nro[i:i + end])
print('    shader pack copied from official.nro: %d shaders' % count)
PY
fi
if [ -f "$B/shaders.pack" ]; then
    printf '.section .rodata.msr_pack,"a"\n.global msr_pack_data\n.global msr_pack_end\n.balign 256\nmsr_pack_data:\n.incbin "%s"\nmsr_pack_end:\n' "$B/shaders.pack" > "$B/out/pack_blob.S"
    aarch64-none-elf-gcc $ARCH -c "$B/out/pack_blob.S" -o "$B/out/pack_blob.o"
    PACKOBJ="$B/out/pack_blob.o"
else
    echo "    no shader pack (put the official msr.nro in the game folder as official.nro to add one)"
fi
echo "[8/8] Linking msr.nro"
aarch64-none-elf-gcc -specs=$DEVKITPRO/libnx/switch.specs $ARCH -Wl,--gc-sections \
    -o "$B/out/msr.elf" \
    "$B"/nxrt/*.o \
    "$B"/nxobj/*.o \
    $PACKOBJ \
    "$KIT/libuam.a" \
    -L$DEVKITPRO/libnx/lib -ldeko3d -lnx -lm -lstdc++
nacptool --create "MSR-nx" "FurryLilManChild" "$VERSION-local" "$B/out/msr.nacp"
elf2nro "$B/out/msr.elf" "$B/out/msr.nro" --nacp="$B/out/msr.nacp" --icon=runtime/switch/res/icon.jpg > /dev/null

# ---- the SD card zip in Downloads --------------------------------------------------------------
DL="$(unix_path "${USERPROFILE:-$HOME}")/Downloads"
mkdir -p "$DL"
ZIP="$DL/MSR-nx_$VERSION.zip"
rm -f "$ZIP"
pyrun - "$(win_path "$REPO/$B/out/msr.nro")" "$(win_path "$ZIP")" <<'PY'
import sys
import zipfile
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as z:
    z.write(sys.argv[1], 'switch/msr/msr.nro')
PY

echo
echo "Done: MSR-nx $VERSION"
echo "    $(win_path "$REPO/$B/out/msr.nro")"
echo "    $(win_path "$ZIP") (holds switch/msr/msr.nro)"
echo
echo "On the Switch, replace sdmc:/switch/msr/msr.nro with it."
