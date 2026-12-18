/* bd_ach.c — achievement list, evaluation, saving. See bd_ach.h. */
#include "bd_ach.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"

const AchDef ACH[NACH] = {
    { "First Bloom", "Finish your first match", 10 },
    { "Green Thumb", "Grow an orb of size 5", 10 },
    { "Big Bloom", "Grow an orb of size 8", 20 },
    { "Cherry Tree", "Grow the biggest orb of all", 30 },
    { "Chain Reaction", "Make a combo of 3", 10 },
    { "Blossom Storm", "Make a combo of 5", 20 },
    { "Unstoppable", "Make a combo of 8", 40 },
    { "Warming Up", "Score 2,000 in one match", 10 },
    { "Petal Pusher", "Score 5,000 in one match", 20 },
    { "Garden Master", "Score 10,000 in one match", 40 },
    { "Green Fingers", "Make 100 merges in total", 10 },
    { "Orchard Keeper", "Make 1,000 merges in total", 30 },
    { "Rival Beaten", "Win Story stage 1", 10 },
    { "Halfway There", "Win Story stage 4", 20 },
    { "Story Complete", "Win all 8 Story stages", 50 },
    { "First Victory", "Win a Versus match", 10 },
    { "Rival Slayer", "Win 10 Versus matches", 30 },
    { "Insane Challenge", "Beat the CPU on Insane", 30 },
    { "Stone Thrower", "Send 25 stones to rivals", 10 },
    { "Avalanche", "Send 200 stones to rivals", 30 },
    { "Growing Cast", "Unlock 5 characters", 10 },
    { "Full Roster", "Unlock every character available on this console", 50 },
    { "Friendly Match", "Finish a match against a friend online", 20 },
    { "Online Champion", "Win a match against a friend online", 30 },
};
volatile uint32_t bd_ach_mem[32] __attribute__((used, aligned(4))) = { 0x31484341 /* "ACH1" */ };

static uint32_t have, shown;   /* bit i = earned / popup already shown */
static void save(void) { char b[32]; int n = snprintf(b, 32, "%u\n", (unsigned)have); plat_store_write("bd_ach.txt", b, n); }
static void mirror(void) { bd_ach_mem[0] = 0x31484341; for (int i = 0; i < NACH; i++) bd_ach_mem[1 + i] = (have >> i) & 1; }
bool ach_has(int i) { return i >= 0 && i < NACH && ((have >> i) & 1); }
int ach_count(void) { int n = 0; for (int i = 0; i < NACH; i++) n += ach_has(i); return n; }
int ach_points(void) { int n = 0; for (int i = 0; i < NACH; i++) if (ach_has(i)) n += ACH[i].pts; return n; }
int ach_total_points(void) { int n = 0; for (int i = 0; i < NACH; i++) n += ACH[i].pts; return n; }
int ach_pop_new(void) { for (int i = 0; i < NACH; i++) if (ach_has(i) && !((shown >> i) & 1)) { shown |= 1u << i; return i; } return -1; }

void ach_reset(void) { have = shown = 0; mirror(); save(); }
void ach_load(void) {
    char *d; size_t n; have = 0;
    if (plat_store_read("bd_ach.txt", &d, &n)) { have = (uint32_t)strtoul(d, NULL, 10); free(d); }
    shown = have; mirror();
    ach_check(NULL, NULL); shown = have;   /* retroactive: earn what the saved stats already deserve, without popups */
}
static void earn(int i, uint32_t *now) { if (!((have >> i) & 1)) *now |= 1u << i; }
void ach_check(const MatchCfg *c, const MatchResult *r) {
    uint32_t now = 0; int roster = 0; for (int i = 0; i < NCH; i++) roster += unlocked(i);
    if (ST.games >= 1) earn(0, &now);
    if (ST.maxTier >= 5) earn(1, &now); if (ST.maxTier >= 8) earn(2, &now); if (ST.maxTier >= NT) earn(3, &now);
    if (ST.bestCombo >= 3) earn(4, &now); if (ST.bestCombo >= 5) earn(5, &now); if (ST.bestCombo >= 8) earn(6, &now);
    if (ST.best >= 2000) earn(7, &now); if (ST.best >= 5000) earn(8, &now); if (ST.best >= 10000) earn(9, &now);
    if (ST.merges >= 100) earn(10, &now); if (ST.merges >= 1000) earn(11, &now);
    if (ST.cleared >= 1) earn(12, &now); if (ST.cleared >= 4) earn(13, &now); if (ST.cleared >= NSTAGE) earn(14, &now);
    if (ST.wins >= 1) earn(15, &now); if (ST.wins >= 10) earn(16, &now);
    if (c && r && c->mode == M_VERSUS && c->diff >= 10 && r->result == R_WIN) earn(17, &now);
    if (ST.sent >= 25) earn(18, &now); if (ST.sent >= 200) earn(19, &now);
    if (roster >= 5) earn(20, &now); if (roster >= available_count()) earn(21, &now);
    if (c && r && c->mode == M_ONLINE && (r->result == R_WIN || r->result == R_LOSE)) earn(22, &now);
    if (c && r && c->mode == M_ONLINE && r->result == R_WIN) earn(23, &now);
    if (now) { have |= now; mirror(); save(); }
}
