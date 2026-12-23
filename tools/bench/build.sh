#!/bin/sh
# build.sh: the game and the match benches on the PC (fake 3DS headers), with
# ASan and UBSan, in tools/bench/build/ (run them from there: they write shots/).
set -e
B="$(cd "$(dirname "$0")" && pwd)"
R="$(cd "$B/../.." && pwd)"
S="$R/source"
mkdir -p "$B/build/shots"
cd "$B/build"
F="$XF -g -O1 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=undefined -I$B/fake -I$S -DREPO=\"$R\""
GAME="$S/fighter.c $S/chars.c $S/cpulevels.c $S/stage.c $S/anim.c $S/fighter_gfx.c $S/item.c $S/item_gfx.c $S/level.c $S/levels.c $S/boss.c"
gcc $F -o game "$S/main.c" "$S/draw.c" "$S/hud.c" "$S/screen.c" "$S/screen_gfx.c" "$S/roster.c" "$S/roster_gfx.c" "$S/records.c" "$S/solo.c" "$S/net.c" "$S/upnp.c" $GAME "$B/fakeimpl.c" -lm -Wl,--wrap=matchStep
gcc $F -o camera "$B/camera.c" "$S/draw.c" "$S/hud.c" "$S/screen.c" "$S/screen_gfx.c" $GAME "$B/fakeimpl.c" -lm -Wl,--wrap=matchStep
gcc $F -o net "$B/net.c" "$S/net.c" "$S/upnp.c" $GAME -lm -Wl,--wrap=sendto
gcc $F -o solo "$B/solo.c" "$S/solo.c" "$S/records.c" $GAME -lm
for b in cpuvcpu boxes roster melee; do gcc $F -o $b "$B/$b.c" $GAME -lm; done
