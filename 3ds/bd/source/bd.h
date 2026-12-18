/* bd.h — Blossom Drop (standalone). Shared between bd_game.c (engine, CPU, match screen) and bd_main.c (title, story, menus). */
#ifndef BD_H
#define BD_H
#include "game.h"
#define NCH 16     /* 14 shared characters + the two platform exclusives (indexes 14 = Una / Wii U, 15 = Aqua / 3DS; keep them last, the relay and web cross-play send indexes) */
#ifndef BD_PLATFORM
#define BD_PLATFORM "3ds"     /* what the relay shows next to our name: 3ds, wiiu (web clients say web) */
#endif
#define NT 10
#define NSTAGE 8
typedef struct { const char *id, *name, *tag, *ab_name, *ab_desc, *start, *big, *over; uint32_t color;
                 int need_stage, need_kind, need_val; const char *need_txt; const char *bg; const char *plat; } Ch;   /* plat: NULL = everyone, else the only platform that can pick this character */
enum { NK_NONE, NK_BEST, NK_TIER, NK_COMBO };
typedef struct { const char *name; float r; int pts; uint32_t c[3]; } Tier;
extern const Ch CH[NCH];
extern const Tier TIERS[NT];

typedef struct { int games, best, maxTier, bestCombo, merges, last; int perBest[NCH];
                 int cleared, wins, losses, storyDone, sent; } Stats;      /* cleared = story stages beaten (0..NSTAGE) */
extern Stats ST;
void stats_load(void); void stats_save(void);
bool unlocked(int c);
bool available(int c);    /* can this platform ever play this character? (false for the other console's exclusive) */
int available_count(void);

enum { M_ENDLESS, M_VERSUS, M_STORY, M_ONLINE };
typedef struct { int mode, pch, och, diff, stage; unsigned peer; int64_t goAt; bool host; char oname[24]; } MatchCfg;   /* peer/goAt/host/oname: online only (goAt = relay-clock ms of the first drop) */
enum { R_QUIT, R_WIN, R_LOSE, R_OVER };              /* R_OVER = endless run finished */
typedef struct { int result; bool timeup; int pscore, oscore, maxTier, bestCombo, merges, sent, secs, why; } MatchResult;   /* why (online): 1 = opponent left, 2 = connection lost */
MatchResult bd_match(const MatchCfg *c);
int diff_for_stage(int stage);                        /* story stage 1..8 -> CPU level 1..10 */
void bd_draw_orb(float x, float y, float r, int tier, float ang, float pop);

/* bd_main.c helpers used by the match screen */
void bd_music(const char *mood);
#endif
