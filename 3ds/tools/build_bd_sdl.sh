#!/bin/sh
# Desktop test harness for the standalone Blossom Drop (needs SDL2 + SDL2_ttf dev packages). Output: 3ds/build/bd_sdl
# run:  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy 3ds/build/bd_sdl --romfs 3ds/bd/romfs --gfx 3ds/build/bd/gfx --save /tmp/bdsave --script "w30,down,a,shot:/tmp/a.png,quit"
set -e
cd "$(dirname "$0")/.."
mkdir -p build
cc -O1 -g -Wall -Wno-unused -Wno-misleading-indentation -D_GNU_SOURCE -Isource -Ibd/source -Ithird_party/stb -Isource_sdl $(sdl2-config --cflags) \
  bd/source/bd_main.c bd/source/bd_game.c bd/source/bd_net.c bd/source/bd_ach.c source/synth.c source/ui.c source/common.c source_sdl/plat_sdl.c -o build/bd_sdl $(sdl2-config --libs) -lSDL2_ttf -lm -lpthread -lpthread
echo built build/bd_sdl
