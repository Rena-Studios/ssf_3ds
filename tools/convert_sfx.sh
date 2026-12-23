#!/bin/sh
# convert_sfx.sh <SuperSmashFlash source folder>
# The demo's sounds, from the source's Audio folder, to raw 16-bit mono 22050 Hz
# PCM in romfs/sfx (what source/sfx.c loads).
set -e
SRC="${1:?usage: convert_sfx.sh <source folder>}/Audio/Finished Sounds"
OUT="$(dirname "$0")/../romfs/sfx"
mkdir -p "$OUT"
conv() { ffmpeg -loglevel error -y -i "$SRC/$1" -ac 1 -ar 22050 -f s16le "$OUT/$2.pcm"; }
conv Others/punch1.wav punch1
conv Others/punch4.wav punch4
conv Narrator/Narrator_ready.mp3 narrator_ready
conv Narrator/Narrator_go.mp3 narrator_go
conv Narrator/Narrator_game.mp3 narrator_game
conv Narrator/select_mario.mp3 select_mario
conv Narrator/select_pikachu.mp3 select_pikachu
conv Others/selectmenu.mp3 selectmenu
conv Others/highlightmenu.mp3 highlightmenu
conv Others/backmenu.mp3 backmenu
conv Others/death.mp3 death
conv Others/pausegame.wav pausegame
conv Others/wingame1.mp3 wingame1
