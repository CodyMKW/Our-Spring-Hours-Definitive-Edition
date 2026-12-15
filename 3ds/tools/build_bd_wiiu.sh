#!/bin/sh
# Builds the Wii U port of the standalone Blossom Drop into a .wuhb (Aroma).  Needs devkitPPC + wut + wiiu-sdl2 + wiiu-sdl2_ttf
# (dkp-pacman -S wiiu-dev wiiu-sdl2 wiiu-sdl2_ttf) and Python 3 with Pillow.   Usage: build_bd_wiiu.sh OUT_DIR
# Output: OUT_DIR/BlossomDrop.wuhb (dual-screen, default) and OUT_DIR/BlossomDrop-mirror.wuhb (fallback)  (copy to sd:/wiiu/apps/)
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/wiiu}; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}; export PATH=$DEVKITPRO/devkitPPC/bin:$DEVKITPRO/tools/bin:$PATH
python3 tools/build_bd_assets.py "$OUT/assets"            # gfx/*.png (the same pictures the 3DS build uses), banner, icon
python3 tools/make_wiiu_art.py "$OUT/art"
mkdir -p "$OUT/content/gfx"; cp "$OUT"/assets/gfx/*.png "$OUT/content/gfx/"; cp bd/wiiu/font.ttf "$OUT/content/font.ttf"
PKG=$DEVKITPRO/portlibs/wiiu/bin/powerpc-eabi-pkg-config
export PKG_CONFIG_PATH=$DEVKITPRO/portlibs/wiiu/lib/pkgconfig:$DEVKITPRO/portlibs/ppc/lib/pkgconfig
build_one() {   # $1 = output name, $2 = extra compiler flags
NAME=$1; EXTRA=$2; TITLE=$3
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -mhard-float -DESPRESSO -D__WIIU__ $EXTRA -DBD_PLATFORM=\"wiiu\" -D__WUT__ -D_GNU_SOURCE -ffunction-sections -fdata-sections \
  -Isource -Ibd/source -Ithird_party/stb -Isource_sdl -I$DEVKITPRO/wut/include -I$DEVKITPRO/portlibs/wiiu/include -I$DEVKITPRO/portlibs/wiiu/include/SDL2 -I$DEVKITPRO/portlibs/ppc/include \
  bd/source/bd_main.c bd/source/bd_game.c bd/source/bd_net.c bd/source/bd_ach.c source/synth.c source/ui.c source/common.c source_sdl/plat_sdl.c \
  -specs=$DEVKITPRO/wut/share/wut.specs -Wl,--gc-sections -L$DEVKITPRO/wut/lib -L$DEVKITPRO/portlibs/wiiu/lib -L$DEVKITPRO/portlibs/ppc/lib \
  $($PKG --libs --static SDL2_ttf 2>/dev/null || echo "-lSDL2_ttf -lharfbuzz -lfreetype -lbz2 -lpng -lz") $($PKG --libs --static sdl2 2>/dev/null || echo "-lSDL2") $($PKG --libs --static libcurl 2>/dev/null || echo "-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz") -lwut -lm -o "$OUT/$NAME.elf"
elf2rpl "$OUT/$NAME.elf" "$OUT/$NAME.rpx"
wuhbtool "$OUT/$NAME.rpx" "$OUT/$NAME.wuhb" --content="$OUT/content" --name="$TITLE" --short-name="$TITLE" --author="CodyMKW" \
  --icon="$OUT/art/icon.png" --tv-image="$OUT/art/tv.png" --drc-image="$OUT/art/drc.png"
ls -l "$OUT/$NAME.wuhb"
}
build_one BlossomDrop "" "Blossom Drop"                          # TV = top screen, GamePad = touch screen (default)
build_one BlossomDrop-mirror "-DBD_WIIU_MIRROR" "Blossom Drop (mirror)"   # fallback: one SDL window, both screens on the TV, GamePad mirrors it
