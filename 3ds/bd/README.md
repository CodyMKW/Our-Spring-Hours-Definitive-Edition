# Blossom Drop (standalone 3DS game)

A full game of its own, built from the Blossom Drop minigame of *Our Spring Hours — Definitive Edition*. Same jar, same ten-orb
merge chain and the same fourteen characters (now in their chibi art), but with a title screen, a CPU rival you watch playing
live on the top screen, and its own HOME-menu icon / banner / chime. It shares no save data or code path with the visual novel.

Install: download `BlossomDrop.cia` from the **blossom-3ds-latest** release and install it with FBI (or copy `BlossomDrop.3dsx` to `sdmc:/3ds/`).
Saves live in `sdmc:/3ds/BlossomDrop/` (`bd_save.txt`, `bd_cfg.txt`; `boot.log` is rewritten on each start).

## Modes
| Mode | What it is |
|---|---|
| Story Mode | Pick a hero and fight 8 CPU rivals in a row, each tougher (CPU level 1, 2, 3, 4, 5, 6, 8, 10). Winning a stage unlocks the next and saves progress. Rivals: Uraraka, Joseph, Falcon, Cementoss, Maki, Light, All For One, CORTEX-9 (if you are one of them, a stand-in rival takes the slot). |
| Versus CPU | One match against any rival, Easy / Normal / Hard / Insane (CPU level 2 / 5 / 7 / 10). |
| Endless | The classic solo jar — play until it overflows. |
| Characters | Browse every character, their powers and how to unlock them (14 shared + this console's exclusive). |
| Records | Best scores and totals, best score per character. |
| Options | Music / SFX volume, erase save. |
| How to Play | Short illustrated guide. |

## Matches
* Two jars: yours on the bottom screen, the rival's on the top screen. **120 s**; higher score wins when time is up, or the first jar to overflow loses.
* **Stones.** Combos and big merges send grey stones into the rival's jar (x2 combo -> 1 ... capped 4; Tomato+ -> tier-5 stones, a Cherry Tree +6; max 8 per merge). They arrive after a 1.6 s warning (shown on the jar). Merging while stones are incoming **cancels** them first.
* **Power.** Every merge charges the meter; at 100 use the character's power (tap the button / X / Y). The CPU uses powers too.
* Controls: touch the jar to aim and release to drop, or D-pad + A. START pauses.

## Unlocks (no visual novel needed)
Cody, Uraraka, Joseph start unlocked.
| Character | Condition |
|---|---|
| Falcon | Clear Story stage 2 |
| Cementoss | Clear Story stage 3 |
| Maki | Clear Story stage 4 |
| Light Yagami | Clear Story stage 5 and grow a Wish Charm (tier 8) in one game |
| Tomura Shigaraki | Clear Story stage 6 and land a 4-chain combo |
| All For One | Clear Story stage 8 |
| Big Bird | Score 4,000 in one game |
| Lady Nagant | Grow a Lantern (tier 7) in one game |
| Mr Tim | Score 8,000 in one game |
| The Hollow | Grow a Moon (tier 9) in one game |
| CORTEX-9 | Clear Story stage 8 and score 12,000 in one game |

## CPU player (`bd_game.c`, `cpu_ai`)
Each level has: `react` (seconds between pieces), `noise` (score noise when choosing a column), `jitter` (aim error in jar units),
`speed` (how fast it slides), `blunder` (chance of a random drop) and `abdelay` (how long it sits on a full meter before using the power; it fires sooner when its jar is dangerously high).
It scores 26 candidate columns by where the piece would land: lower is better, touching a same-tier orb is a big bonus, landing on a smaller orb or near the line is penalised, big pieces prefer the walls.

## Build
* Assets: `python3 3ds/tools/build_bd_assets.py [OUT]` -> pictures (orbs, chibi busts `chb_<id>` 192 px, thumbs `chs_<id>` 56 px, backgrounds, logo), `banner.png` (logo only, transparent), `banner.wav` (own 2.4 s chime), `icon.png` (48x48 from `assets/blossom/icon.jpg`).
* 3DS: `cd 3ds/bd && make` (devkitARM, after converting the PNGs to `romfs/gfx/*.t3x` with `tex3ds`). CI: `.github/workflows/build-blossom-3ds.yml`. Sources: `3ds/bd/source/{bd_main.c,bd_game.c}` + the shared `3ds/source/{plat_3ds.c,ui.c,common.c,synth.c}`. Title id `0xF7A02`, product code `CTR-H-BLDR`.
* Desktop test harness: `sh 3ds/tools/build_bd_sdl.sh`, then e.g.
  `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy 3ds/build/bd_sdl --romfs 3ds/bd/romfs --gfx 3ds/build/bd/gfx --save /tmp/bdsave --script "w250,a,w20,shot:/tmp/a.png,quit"`
  (`--script` keys: a b x y l r start select up down left right, `wN` wait N frames, `tX:Y` touch, `shot:PATH`.) Test env hooks (desktop only): `BD_SECS=5` shortens matches, `BD_UNLOCK_ALL=1` unlocks everyone.

## Online play (friends)
Title screen -> **Online - play with friends**.
* **How it works:** the game reads your 3DS **friend list** (`frd:u`: friend ids + Mii names) and shows every friend who also has Blossom Drop open, online first. Tap one -> pick a character -> they get a "challenges you" popup -> Accept -> both countdowns start together (the relay's clock is the shared clock). 2:00 match, stones, powers and scoring work as in Versus; each console simulates its own jar and the other jar on the top screen is a live mirror (snapshots ~5-9 times a second, so the rival jar is a little choppy by design). Rematch / leave buttons at the end.
* **Needs a relay** (`relay/`): a small Cloudflare Worker you deploy yourself - see `relay/README.md`. Put its URL in `sdmc:/3ds/BlossomDrop/online.txt`.
* **Pretendo:** not needed. Presence does not come from Nintendo/Pretendo servers; only your *local* friend list is used, so it works whether or not the console is on Nintendo Network or Pretendo. Both friends must be on each other's friend list.
* **No friend list / friend code?** Tap **Room code** and both type the same word (3DS keyboard) - then you can play each other.
* **Info** button: relay URL, connection state, ping, friend count, last error - use it first if something doesn't connect.
* **New files:** `source/bd_net.c/.h` (client + background thread + text protocol), `plat_3ds.c` additions (`plat_friends` via frd:u, `plat_http_post` via httpc with certificate checks off, `plat_kbd` via swkbd), `bd_game.c` (`M_ONLINE`: snapshot encode/apply, mirror jar, attack/over/final messages), `bd_main.c` (`flow_online`, challenge/accept/rematch).
* **Status:** logic verified with two desktop instances through a local relay (challenge, accept, countdown, live mirror, stones, result, rematch screen). **Not yet tried on real 3DS hardware** (HTTPS to workers.dev, the friend service and the keyboard are the parts to watch).

## Achievements

24 achievements (First Bloom, Cherry Tree, Chain Reaction, Garden Master, Insane Challenge, Online Champion, ...). Earned ones pop up after a match; see all of them (and your points) in **Records -> Achievements** (touch the button or press Y). Progress is saved in `bd_ach.txt` next to the other save files; achievements you already earned are granted retroactively from your stats on first launch. "Erase everything" in Options resets them.

### 3ds-Achievements tracker (working, manual install)
Confirmed working on a real 3DS, both in-game (with badge art) and in the [3ds-Achievements](https://github.com/LiamTrader43/3ds-Achievements) app. The pack is an optional extra that you install by hand; it is not part of the upstream project and there are no plans to submit it there.

**How it works.** The game keeps a block of memory (`bd_ach_mem`: magic `ACH1`, then one u32 per achievement, 1 = earned) that the tracker watches. CI runs `3ds/tools/gen_ach_defs.py BlossomDrop.elf OUT_DIR [nm]` (reads the symbol address from the ELF) and attaches the result to the `blossom-3ds-latest` release as `BlossomDrop-achievements.zip`.

**Install (step by step).**
1. Install 3ds-Achievements (needs Luma3DS custom firmware).
2. From the `blossom-3ds-latest` release, download **both** `BlossomDrop.cia` and `BlossomDrop-achievements.zip`.
3. Install the CIA (for example with FBI).
4. Extract the zip to the **root of the SD card**, so you end up with `sd:/achievements/games/000400000F7A0200/` (`000400000F7A0200` is the game's title ID).
5. Launch 3ds-Achievements, then start Blossom Drop. Earned achievements show up in the tracker app.

**What is in the folder.**

| File | Purpose |
|---|---|
| `definitions.txt` | Achievement list plus the memory address to watch |
| `title.smdh` | HOME icon and name shown in the tracker |
| `hero.bin` | Background image |
| `trophy.bin` | Game achievement icons |
| `icons.bin` | One picture per achievement |
| `played.txt`, `progress.txt` | Written by the tracker itself, do not edit |

**Keep them in sync.** The addresses in `definitions.txt` are only valid for the exact CIA build, so re-download the CIA and the zip together after every update, and replace the old folder.

**Rebuilding the pack.** Art is drawn by `3ds/tools/make_ach_art.py` and converted with the tracker's own tools by `3ds/tools/build_ach_pack.sh OUT_DIR`.

## Platform exclusive characters (Una and Aqua)

Two extra characters can only be **picked** on their own console, but every version can **fight** them online (they are just character indexes 14 and 15 in the shared roster, so the relay and the web page show them correctly).

| Index | Id | Name | Playable on | Power |
|---|---|---|---|---|
| 14 | `una` | Una | Wii U only | **Stylus Link** - tap any orb and it merges with its nearest twin (the meter is only spent on a successful link). Passive: charges 20% faster. |
| 15 | `aqua` | Aqua | 3DS only | **Depth Orb** - your next drop is a wildcard: it merges with the first orb it touches, whatever the tier. Passive: sees the next two pieces. |

How it works in code: each `CH[]` row in `bd_game.c` has a trailing `plat` field (`NULL`, `"3ds"` or `"wiiu"`); `available(c)` compares it with `BD_PLATFORM` (defined in `bd.h`, `-DBD_PLATFORM=\"wiiu\"` for the Wii U build), and `unlocked(c)` is always false when the character is not available. The achievement "Full Roster" counts only what the console can play (`available_count()`). The web game marks them with `platform: "una"/"aqua"` in `blossom/js/data.js` and never lets you pick them. The online relay must allow character numbers up to 15 (`hub.js`): redeploy it with `cd 3ds/bd/relay && npx wrangler deploy` after updating.

Power tweaks that shipped with them (all versions): Cody's Rally merges the **two** best pairs; Uraraka's float lasts 4.5 s; Joseph refunds 25% of the meter; Falcon's punch breaks orbs up to Lantern; Cementoss' shelf lasts 10 s; Maki also burns stones; All For One's vortex lasts 2.2 s; The Hollow's echo applies to the next two drops.
