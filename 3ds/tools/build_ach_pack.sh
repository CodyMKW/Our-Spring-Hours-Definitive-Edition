#!/bin/sh
# Builds the 3ds-Achievements pack for the standalone Blossom Drop:
#   build_ach_pack.sh BlossomDrop.elf BlossomDrop.smdh OUT_DIR [nm] [TRACKER_REPO_DIR]
# OUT_DIR/00040000000F7A02/ gets definitions.txt, title.smdh, hero.bin, trophy.bin, icons.bin (copy that
# folder to /achievements/games/ on the SD card) and OUT_DIR/BlossomDrop-achievements.zip holds it.
# hero/trophy/icons are made with the tools of LiamTrader43/3ds-Achievements (cloned if no dir is given).
set -e
ELF=$1; SMDH=$2; OUT=$3; NM=${4:-arm-none-eabi-nm}; TR=$5
T=00040000000F7A02; HERE=$(cd "$(dirname "$0")" && pwd); G=$OUT/$T; ART=$OUT/art
mkdir -p "$G"
python3 "$HERE/gen_ach_defs.py" "$ELF" "$OUT" "$NM"
cp "$SMDH" "$G/title.smdh"
python3 "$HERE/make_ach_art.py" "$ART"
if [ -z "$TR" ]; then TR=$OUT/tracker-src; git clone -q --depth 1 https://github.com/LiamTrader43/3ds-Achievements "$TR"; fi
python3 "$TR/tools/hero_art.py" "$ART/hero.png" $T "$G"
python3 "$TR/tools/trophy_art.py" $T "$ART/trophy.png" "$ART/trophy_locked.png" --out "$G"
python3 "$TR/tools/achievement_icons.py" $T "$ART/icons" --out "$G"
(cd "$OUT" && python3 -c "
import zipfile,os
z=zipfile.ZipFile('BlossomDrop-achievements.zip','w',zipfile.ZIP_DEFLATED)
for f in sorted(os.listdir('$T')): z.write('$T/'+f,'achievements/games/$T/'+f)")
ls -l "$G"
