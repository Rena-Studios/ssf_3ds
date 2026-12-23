#!/usr/bin/env bash
# setup.sh - prepare a working copy from the original's source archive in one
# command, then check it.
#
#   tools/setup.sh SuperSmashFlash-main.zip [options]
#
# Unpacks the source (outside the repository), checks that the exporters give
# back exactly what the repository holds, compiles every source file for the
# 3DS with -Wall -Wextra (no link: headers only), builds the PC bench with
# ASan/UBSan and runs its checks. Prints a summary at the end; exits non-zero
# if any check fails. Steps whose outputs already exist are skipped (--force
# redoes them).
#
# Options:
#   --out DIR          where the source and the 3DS headers go (default: ../ssf_source, outside the repository)
#   --sounds           also run tools/fla/export_sounds.py (needs ffmpeg with libvorbis; not compared:
#                      encoders differ between ffmpeg versions)
#   --font FILE        Calisto MT (.ttf): also run tools/fla/export_hud.py and compare (the font
#                      isn't in the repository)
#   --swf FILE         the published SuperSmash.swf: also run tools/fla/export_screens.py and compare
#                      (it isn't in the source archive)
#   --devkitarm DIR    fetch devkitARM from the official Docker image into DIR (needs Docker)
#                      and build the .3dsx with make
#   --force            redo every step

set -u
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

ZIP=""
OUT="../ssf_source"
SOUNDS=0; FORCE=0; DKP=""; FONT=""; SWF=""
while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT="$2"; shift ;;
        --sounds) SOUNDS=1 ;;
        --swf) SWF="$2"; shift ;;
        --font) FONT="$2"; shift ;;
        --devkitarm) DKP="$2"; shift ;;
        --force) FORCE=1 ;;
        -h|--help) sed -n '2,26p' "$0"; exit 0 ;;
        *) ZIP="$1" ;;
    esac
    shift
done
if [ -z "$ZIP" ] || [ ! -f "$ZIP" ]; then
    echo "usage: tools/setup.sh SuperSmashFlash-main.zip [--out DIR] [--sounds] [--font FILE] [--swf FILE] [--devkitarm DIR] [--force]" >&2
    exit 2
fi
ZIP="$(cd "$(dirname "$ZIP")" && pwd)/$(basename "$ZIP")"

FLA_SHA1=a1e682853efc5c3b2e17bf1cd86394b6a7de0a34   # SuperSmashFlash.fla in SuperSmashFlash-main.zip
SUMMARY=()
FAILED=0
T0=$(date +%s)

ok()   { SUMMARY+=("ok    $1"); echo "  -> ok: $1"; }
fail() { SUMMARY+=("FAIL  $1"); echo "  -> FAIL: $1" >&2; FAILED=1; }
step() { echo; echo "== $1"; }
need() { [ "$FORCE" = 1 ] || [ ! -e "$1" ]; }    # true if the output must be (re)built
run()  { "$@" > "$LOG" 2>&1 || { tail -20 "$LOG" >&2; return 1; }; }

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
LOG="$OUT/setup_last_step.log"

step "Python packages"
if ! python3 -c "import olefile, numpy, PIL, cairo" 2>/dev/null; then
    python3 -m pip install -q olefile numpy pillow pycairo 2>/dev/null ||
        python3 -m pip install -q --break-system-packages olefile numpy pillow pycairo
fi
python3 -c "import olefile, numpy, PIL, cairo" && ok "olefile, numpy, pillow, pycairo" || { fail "python packages"; exit 1; }

step "1. The original's source"
SRC="$OUT/supersmashflash"
if need "$SRC/SuperSmashFlash.fla"; then run unzip -o -q "$ZIP" -d "$OUT" || { fail "unzip"; exit 1; }; fi
FLA="$SRC/SuperSmashFlash.fla"
[ "$(sha1sum "$FLA" | cut -d' ' -f1)" = "$FLA_SHA1" ] && ok "SuperSmashFlash.fla SHA-1" || { fail "SuperSmashFlash.fla SHA-1 is not the supported source"; exit 1; }
if need "$OUT/all_as.txt"; then run python3 tools/fla/extract_as.py "$FLA" "$OUT/all_as.txt" || fail "extract_as"; fi
[ -s "$OUT/all_as.txt" ] && ok "the FLA's scripts in $OUT/all_as.txt ($(wc -l < "$OUT/all_as.txt") lines)"

step "2. Exporters"
if run python3 tools/fla/export_fighters.py "$FLA" && run python3 tools/fla/export_stage.py "$FLA" && run python3 tools/fla/export_items.py "$FLA"; then
    if [ -z "$(git status --porcelain -- gfx source)" ]; then ok "export_fighters.py, export_stage.py and export_items.py give back the repository's gfx/ and source/"
    else git status --short -- gfx source | head >&2; fail "the exporters changed gfx/ or source/ (see git status)"; fi
else fail "export_fighters.py or export_stage.py"; fi
if run python3 tools/fla/make_roster.py && [ -z "$(git status --porcelain -- gfx source)" ]; then
    ok "make_roster.py gives back gfx/roster.t3s and source/roster_gfx.c"
else git status --short -- gfx source | head >&2; fail "make_roster.py"; fi
if [ -n "$FONT" ]; then
    if run python3 tools/fla/export_hud.py "$FLA" "$FONT" && [ -z "$(git status --porcelain -- gfx source)" ]; then
        ok "export_hud.py gives back the repository's gfx/hud and source/hud.c"
    else git status --short -- gfx source | head >&2; fail "export_hud.py"; fi
fi
if [ -n "$SWF" ]; then
    if run python3 tools/fla/export_screens.py "$SWF" && [ -z "$(git status --porcelain -- gfx source)" ]; then
        ok "export_screens.py gives back the repository's screens and source/screen_gfx.c"
    else git status --short -- gfx source | head >&2; fail "export_screens.py"; fi
    if run python3 tools/fla/export_levels.py "$SWF" && [ -z "$(git status --porcelain -- gfx source)" ]; then
        ok "export_levels.py gives back the single player modes' levels and source/levels.c"
    else git status --short -- gfx source | head >&2; fail "export_levels.py"; fi
fi
if [ "$SOUNDS" = 1 ]; then
    run python3 tools/fla/export_sounds.py "$FLA" && ok "export_sounds.py ($(grep -c . "$LOG") sounds)" || fail "export_sounds.py"
fi

step "3. 3DS compile check (-Wall -Wextra, no link)"
if ! command -v arm-none-eabi-gcc > /dev/null; then
    run apt-get update || run sudo apt-get update
    run apt-get install -y gcc-arm-none-eabi libnewlib-arm-none-eabi ||
        run sudo apt-get install -y gcc-arm-none-eabi libnewlib-arm-none-eabi || fail "arm-none-eabi-gcc (apt)"
fi
H="$OUT/3ds-headers"
mkdir -p "$H"
for r in libctru citro3d citro2d; do
    if need "$H/$r"; then run git clone -q --depth 1 "https://github.com/devkitPro/$r" "$H/$r" || fail "clone $r"; fi
done
warn=0
for f in source/*.c; do
    arm-none-eabi-gcc -c -o /dev/null -std=gnu11 -O2 -Wall -Wextra -march=armv6k+fp -mfloat-abi=hard -mtp=soft \
        -D__3DS__ -DAPP_VERSION='"check"' -DBUILD_COMMIT='"check"' -I"$H/libctru/libctru/include" -I"$H/citro3d/include" \
        -I"$H/citro2d/include" -Isource -Iinclude "$f" >> "$LOG.arm" 2>&1 || warn=1
done
n=$(grep -c "warning:\|error:" "$LOG.arm" 2>/dev/null); n=${n:-0}; rm -f "$LOG.arm"
[ "$warn" = 0 ] && [ "$n" = 0 ] && ok "every source/*.c compiles for the 3DS without a warning" || fail "3DS compile check: $n warnings or errors"

step "4. PC bench (tools/bench, ASan/UBSan)"
B=tools/bench/build
if run tools/bench/build.sh; then ok "game, camera, cpuvcpu, boxes, roster, melee, solo and net build"; else fail "bench build"; fi
res=$(cd "$B" && ./cpuvcpu 5 20000 2 2>&1 | grep '^winner')
[ "$res" = "winner p0 at t1026" ] && ok "CPU against CPU (level 5, seed 2): $res" || fail "cpuvcpu 5 20000 2: '$res' (expected 'winner p0 at t1026')"
res=$(cd "$B" && ./boxes shoot 0 1 0 130 2>&1 | grep -m1 -v 'health 0 ')
[ "$res" = "t6 p2 health 4 hurt 1" ] && ok "Mario's fireball hits Pikachu (4%, frame 6)" || fail "fireball: '$res'"
res=$(cd "$B" && ./boxes shoot 1 0 1 25 2>&1 | grep -m1 -v 'health 0 ')
[ "$res" = "t18 p2 health 9 hurt 1" ] && ok "Pikachu's lightning hits Mario (9%, frame 18)" || fail "lightning: '$res'"
res=$(cd "$B" && ./boxes fwd 1 0 | sed -n 2p)
case "$res" in *"speed-20.00"*) ok "Pikachu's Skull Bash starts at -20" ;; *) fail "Skull Bash: '$res'" ;; esac
res=$(cd "$B" && ./roster 2>&1 | tail -1)
case "$res" in "roster: 30 characters, 0 unfinished, 0 problems") ok "every character: $res" ;; *) fail "roster: '$res'" ;; esac
res=$(cd "$B" && ./melee 2>&1 | tail -1)
[ "$res" = "melee: 384 matches on 8 stages, 0 problems" ] && ok "three and four players: $res" || fail "melee: '$res'"
res=$(cd "$B" && ./solo 2>&1 | grep '^solo')
[ "$res" = "solo: 2172 fights, 1559 ended on their own, 414 continues, 6 unlocks, 37 of 37 pages, 0 problems" ] &&
    ok "the single player modes: $res" || fail "solo: '$res'"
res=$(cd "$B" && ./net 2 10 60 2>/dev/null | grep '^net')
[ "$res" = "net: 8 matches of 2 to 4 players, 0 problems" ] && ok "consoles together, 10% of the messages lost: $res" || fail "net: '$res'"
res=$(cd "$B" && ./camera 2>&1 | grep '^camera')
case "$res" in *" 0 differences") ok "the original's camera: $res" ;; *) fail "camera: '$res'" ;; esac
python3 -c "
t=lambda k,n=15:[k]+['']*n
L=['']*30+t('a')+t('a')+t('a')+t('d')+t('a',30)+t('a')+t('a')+t('a')+t('a')+t('a')+['']*200+['l']*6000+['']*400
open('$OUT/walkoff.txt','w').write('\n'.join(L)+'\n')"
if (cd "$B" && rm -rf sdmc && SFXLOG=1 MUSICLOG=1 ./game < "$OUT/walkoff.txt" > "$LOG" 2>&1); then
    deaths=$(grep -c '^sfx 14$' "$LOG"); stops=$(grep -c '^music stop' "$LOG")
    [ "$deaths" = 3 ] && [ "$stops" = 1 ] && ok "a whole match in the game (player 1 walks off 3 times, the music stops at Game)" ||
        fail "whole match: $deaths deaths, $stops music stops (expected 3 and 1)"
else tail -20 "$LOG" >&2; fail "the game on the PC (ASan or UBSan?)"; fi

# the save of that match
[ -s "$B/sdmc/save.bin" ] && ok "the match is in the save" || fail "no save written"

if [ -n "$DKP" ]; then
    step "devkitARM (official Docker image devkitpro/devkitarm)"
    if [ -x "$DKP/devkitARM/bin/arm-none-eabi-gcc" ] && [ "$FORCE" = 0 ]; then
        ok "devkitARM already in $DKP"
    else
        started=0
        if ! docker info > /dev/null 2>&1; then (dockerd > "$OUT/dockerd.log" 2>&1 &); started=1; sleep 8; fi
        if run docker pull devkitpro/devkitarm:latest && docker create --name ssf_dkp devkitpro/devkitarm:latest true > /dev/null &&
           mkdir -p "$(dirname "$DKP")" && docker cp ssf_dkp:/opt/devkitpro "$DKP" > /dev/null; then
            ok "devkitARM copied to $DKP"
        else
            fail "devkitARM from Docker (Docker Hub reachable? registry-1.docker.io, auth.docker.io, production.cloudfront.docker.com)"
        fi
        docker rm ssf_dkp > /dev/null 2>&1
        [ "$started" = 1 ] && pkill -x dockerd
    fi
    export DEVKITPRO="$(cd "$DKP" && pwd)" DEVKITARM="$(cd "$DKP" && pwd)/devkitARM"
    export PATH="$DEVKITPRO/tools/bin:$PATH"
    step "make"
    if run make -j"$(nproc)"; then ok "ssf_3ds.3dsx"; else fail "make"; fi
fi

echo
echo "== Summary ($(( $(date +%s) - T0 )) s, source in $OUT)"
printf '  %s\n' "${SUMMARY[@]}"
[ "$FAILED" = 0 ] && echo "All checks passed." || echo "Some steps failed: see above and $LOG."
exit "$FAILED"
