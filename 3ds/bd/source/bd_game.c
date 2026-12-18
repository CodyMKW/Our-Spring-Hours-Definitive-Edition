/* bd_game.c — Blossom Drop (standalone): the jar engine (two instances so a CPU rival plays live next to you), the CPU player,
 * stone attacks, and the match screens. The physics / merge chain / abilities are the ones from the in-VN minigame (blossom.c),
 * refactored so all state lives in a `Game` that `G` points at. Units are "jar units" (the web version's); a jar is drawn at scale JS. */
#include "bd.h"
#include "bd_net.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JW 440.0f
#define JH 600.0f
#define LINE_Y 70.0f
#define FLOOR (JH - 16.0f)
#define MAXO 110
#define GRAV 1700.0f
#define JS 0.35f          /* jar scale on screen */
#define MATCH_SECS 120

const Tier TIERS[NT] = {
    { "Petal", 15, 1, { RGB(255, 227, 234), RGB(255, 179, 198), RGB(232, 124, 156) } },
    { "Bud", 21, 3, { RGB(255, 208, 223), RGB(255, 143, 180), RGB(217, 84, 127) } },
    { "Blossom", 28, 6, { RGB(255, 255, 255), RGB(255, 214, 227), RGB(240, 154, 183) } },
    { "Dango", 36, 10, { RGB(255, 247, 222), RGB(248, 220, 160), RGB(214, 170, 92) } },
    { "Onigiri", 45, 15, { RGB(230, 243, 255), RGB(169, 210, 242), RGB(95, 156, 204) } },
    { "Tomato", 55, 21, { RGB(255, 155, 140), RGB(240, 80, 63), RGB(176, 42, 36) } },
    { "Lantern", 66, 28, { RGB(255, 224, 160), RGB(255, 172, 63), RGB(207, 109, 23) } },
    { "Wish Charm", 78, 36, { RGB(217, 200, 255), RGB(154, 123, 224), RGB(95, 67, 168) } },
    { "Moon", 92, 45, { RGB(255, 251, 226), RGB(255, 229, 143), RGB(217, 178, 74) } },
    { "Cherry Tree", 108, 55, { RGB(255, 230, 239), RGB(255, 159, 192), RGB(201, 86, 127) } },
};
static const int WEIGHTS[5] = { 34, 28, 20, 12, 6 };

/* Unlocks no longer depend on the visual novel: beat Story stages and/or hit a score / orb / combo goal in any mode. */
const Ch CH[NCH] = {
    { "cody", "Cody", "The one who brings everyone together", "Rally", "Instantly merges the two best matching pairs in the jar.", "Okay. Deep breath. Let's go.", "Whoa, look at that one!", "Okay... again?", RGB(139, 127, 192), 0, NK_NONE, 0, "", "courtyard_bloom" },
    { "uraraka", "Uraraka", "Gravity is a suggestion", "Zero Gravity", "Everything floats for about 4.5 seconds, drifting together to merge.", "Let's make it float!", "Look at it go!", "Oh no, it all came down...", RGB(255, 111, 143), 0, NK_NONE, 0, "", "courtyard_sunset" },
    { "joseph", "Joseph", "Chaos, but make it tidy", "Shake It Up", "Jostles every orb to repack the jar and free stuck pairs. Refunds a quarter of the meter.", "Eh, let's see what happens.", "Okay, that's actually cool.", "Called it. Not.", RGB(91, 147, 199), 0, NK_NONE, 0, "", "home_morning" },
    { "falcon", "Falcon", "Subtlety is overrated", "Falcon Punch", "A flaming fist smashes down, shattering orbs up to Lantern.", "I have a plan. You won't like it.", "THAT'S what I'm talking about!", "Rematch. Immediately.", RGB(127, 162, 92), 2, NK_NONE, 0, "Clear Story stage 2", "courtyard_day" },
    { "cementoss", "Cementoss", "Steady. Solid. Reliable.", "Stone Shelf", "Raises a stone shelf across the jar for 10 seconds to catch the pile.", "Patience.", "A fine piece.", "We rebuild.", RGB(176, 113, 63), 3, NK_NONE, 0, "Clear Story stage 3", "rooftop_sunset" },
    { "maki", "Maki", "Burn away what's in the way", "Cleansing Fire", "Burns away every orb of the smallest tier, and every stone, in the jar.", "Secure the perimeter.", "Impressive.", "Regroup. Go again.", RGB(208, 100, 47), 4, NK_NONE, 0, "Clear Story stage 4", "rooftop_garden" },
    { "light", "Light Yagami", "Everything according to plan", "Decree", "Choose your next piece. Passive: you can see the next four.", "I've already calculated this.", "Better than projected.", "...A miscalculation.", RGB(201, 165, 106), 5, NK_TIER, 8, "Clear Story stage 5 and grow a Wish Charm in one game", "hideout" },
    { "shigaraki", "Tomura Shigaraki", "Break it. Then break the pieces", "Decay", "Tap an orb to crumble it; its neighbors shrink one tier.", "...Fine.", "...Not bad.", "Pathetic. Again.", RGB(143, 183, 207), 6, NK_COMBO, 4, "Clear Story stage 6 and land a 4-chain combo", "ruined_dawn" },
    { "allforone", "All For One", "Everything is mine to take", "Absorb", "A longer vortex drags every orb to the middle of the jar.", "Show me what you can do.", "Magnificent.", "Even I lose, sometimes.", RGB(179, 54, 59), 8, NK_NONE, 0, "Clear Story stage 8 (the final match)", "battlegrounds_dusk" },
    { "bigbird", "Big Bird", "Can you count to five with me?", "Count to Five", "Your next five drops are all the same tier as the piece in your hand.", "Hello, friend! Shall we count?", "Look how big it got!", "That's okay. We can try again, friend.", RGB(242, 194, 48), 0, NK_BEST, 4000, "Score 4,000 in one game", "courtyard_day" },
    { "nagant", "Lady Nagant", "One shot. No wasted motion.", "Sniper Shot", "Tap any orb to take it out cleanly for bonus points. Neighbors stay untouched.", "Let's not waste time.", "Good shot.", "...A miss. Reload.", RGB(138, 99, 201), 0, NK_TIER, 7, "Grow a Lantern in one game", "rooftop_night" },
    { "mrtim", "Mr Tim", "Everything is for sale", "Hostile Takeover", "Buys out your smallest orb. Your biggest orb below Cherry Tree grows one tier.", "Let's talk numbers.", "A very healthy quarter.", "Hmph. Market correction.", RGB(209, 167, 60), 0, NK_BEST, 8000, "Score 8,000 in one game", "penthouse" },
    { "minion", "The Hollow", "Quiet. Patient. Not quite gone.", "Echo", "Your next two drops each leave an echo: a second orb of the same tier lands beside them.", "...Again.", "...Remember this one.", "It fades. It always does.", RGB(138, 138, 152), 0, NK_TIER, 9, "Grow a Moon in one game", "corp_lobby" },
    { "aiboss", "CORTEX-9", "Every outcome, pre-calculated", "Optimal Solution", "Solves the jar: every matching pair merges at once, chaining until none are left. Cost: long-lasting stones fill the jar. Passive: sees the next four, charges 60% faster.", "Calculating optimal drop.", "Exceeds projections.", "Error. Recalculating.", RGB(79, 208, 255), 8, NK_BEST, 12000, "Clear Story stage 8 and score 12,000 in one game", "server_core" },
    { "una", "Una", "Two screens. One big idea.", "Stylus Link", "Tap any orb: it flies to its nearest twin and the two merge. Passive: charges 20% faster.", "Pen's ready. Let's play!", "That's a big one!", "Let me redraw that...", RGB(74, 143, 216), 0, NK_NONE, 0, "Wii U exclusive. Other versions can only play against her.", "home_morning", "wiiu" },
    { "aqua", "Aqua", "Depth is all in how you look at it", "Depth Orb", "Your next drop is a wildcard 3D orb: it merges with the first orb it touches, whatever the tier. Passive: sees the next two pieces.", "Slider all the way up!", "Look at the depth on that!", "Closing the lid for now...", RGB(47, 183, 196), 0, NK_NONE, 0, "3DS exclusive. Other versions can only play against her.", "courtyard_lanterns", "3ds" },
};

Stats ST;
void stats_load(void) {
    memset(&ST, 0, sizeof ST); char *d; size_t n;
    if (plat_store_read("bd_save.txt", &d, &n)) {
        int v[11 + NCH] = { 0 }; char *q = d;
        for (int i = 0; i < 11 + NCH; i++) { char *e; long x = strtol(q, &e, 10); if (e == q) break; v[i] = (int)x; q = e; }
        ST.games = v[0]; ST.best = v[1]; ST.maxTier = v[2]; ST.bestCombo = v[3]; ST.merges = v[4]; ST.last = v[5];
        ST.cleared = v[6]; ST.wins = v[7]; ST.losses = v[8]; ST.storyDone = v[9]; ST.sent = v[10];
        for (int i = 0; i < NCH; i++) ST.perBest[i] = v[11 + i];
        free(d);
    }
}
void stats_save(void) {
    char b[400]; int n = snprintf(b, 400, "%d %d %d %d %d %d %d %d %d %d %d", ST.games, ST.best, ST.maxTier, ST.bestCombo, ST.merges, ST.last, ST.cleared, ST.wins, ST.losses, ST.storyDone, ST.sent);
    for (int i = 0; i < NCH; i++) n += snprintf(b + n, 400 - n, " %d", ST.perBest[i]);
    n += snprintf(b + n, 400 - n, "\n"); plat_store_write("bd_save.txt", b, n);
}
bool available(int c) { return !CH[c].plat || !strcmp(CH[c].plat, BD_PLATFORM); }
int available_count(void) { int n = 0; for (int i = 0; i < NCH; i++) n += available(i); return n; }
bool unlocked(int c) {
    if (!available(c)) return false;      /* the other console's exclusive is never playable here, only fightable online */
    if (getenv("BD_UNLOCK_ALL")) return true;   /* desktop test hook (getenv is always NULL on 3DS) */
    const Ch *h = &CH[c]; if (ST.cleared < h->need_stage) return false;
    if (h->need_kind == NK_NONE) return true;
    int v = h->need_kind == NK_BEST ? ST.best : h->need_kind == NK_TIER ? ST.maxTier : ST.bestCombo;
    return v >= h->need_val;
}

/* ---- game state */
typedef struct { float x, y, vx, vy, ang, r, born, over, pop, life; int tier; bool live, wild; } Orb;   /* tier 0 = stone (never merges, crumbles after `life` seconds) */
typedef struct { float x, y, vx, vy, life, max, size; uint32_t col; } Part;
typedef struct { float x, y, life; int n; uint32_t col; char t[12]; } Pop;
typedef struct { float x, y, r0, r1, life; uint32_t col; } Ring;
enum { S_PLAY, S_OVER, S_DECREE, S_DECAY };

typedef struct Game {
    Orb o[MAXO]; Part p[200]; int np; Pop pop[10]; Ring rg[8];
    int ch, state; float t, accum, pointer, dropReady, shake, warn, meter;
    int held, queue[6]; int score, combo, bestCombo, maxTier, merges; float lastMerge;
    int countLeft, golden, stones, longStones; float stoneT; int echo; bool snipe, link, wildNext;
    float zero, vortex, abilT; bool shelf; float shelfLife; bool punch; float px, py;
    char quip[100]; float quipT; float overAt; float air;
    /* versus */
    bool cpu; int diff; struct Game *opp; int inc; float incAt; int sent; bool noatk; int atkAcc;
    float aiWait, aiTarget, aiAb, aiDec; bool aiHas; float bounce;
} Game;
static Game GS[2]; static Game *gp = &GS[0];
static bool g_online; static unsigned g_peer; static char g_label[24];   /* online match: opponent id + name */
#define G (*gp)

static unsigned rs = 12345;
static float frand(void) { rs = rs * 1664525u + 1013904223u; return (rs >> 8) / 16777216.0f; }
static float rr(float a, float b) { return a + frand() * (b - a); }
static int rand_tier(void) { int tot = 0; for (int i = 0; i < 5; i++) tot += WEIGHTS[i]; float r = frand() * tot; for (int i = 0; i < 5; i++) { r -= WEIGHTS[i]; if (r <= 0) return i + 1; } return 1; }
static void say(const char *s) { snprintf(G.quip, 100, "%s", s); G.quipT = 2.6f; }
static void burst(float x, float y, uint32_t c, int n, float speed) {
    for (int i = 0; i < n && G.np < 200; i++) { float a = rr(0, 6.2832f), s = rr(0.25f, 1) * speed; Part *q = &G.p[G.np++]; q->x = x; q->y = y; q->vx = cosf(a) * s; q->vy = sinf(a) * s - speed * 0.25f; q->life = q->max = rr(0.4f, 1.0f); q->size = rr(3, 7); q->col = c; }
}
static void ring(float x, float y, float r, uint32_t c) { for (int i = 0; i < 8; i++) if (G.rg[i].life <= 0) { G.rg[i] = (Ring){ x, y, r * 0.2f, r, 0.5f, c }; return; } }
static void add_score(int n, float x, float y, uint32_t c) {
    G.score += n; for (int i = 0; i < 10; i++) if (G.pop[i].life <= 0) { G.pop[i].x = x; G.pop[i].y = y - 10; G.pop[i].life = 1.0f; G.pop[i].col = c; snprintf(G.pop[i].t, 12, "+%d", n); break; }
}
static Orb *make_orb(int tier, float x, float y, float vx, float vy, float pop) {
    for (int i = 0; i < MAXO; i++) if (!G.o[i].live) { Orb *o = &G.o[i]; memset(o, 0, sizeof *o); o->live = true; o->tier = tier; o->r = tier ? TIERS[tier - 1].r : 26; o->life = 12; o->x = x; o->y = y; o->vx = vx; o->vy = vy; o->born = G.t; o->pop = pop; return o; }
    return NULL;
}
static void reset(int ch, bool cpu, int diff) {
    Game *keep = G.opp; (void)keep; memset(&G, 0, sizeof G); G.ch = ch; G.cpu = cpu; G.diff = diff; G.state = S_PLAY; G.pointer = JW / 2; G.meter = getenv("BD_FULL_METER") ? 100 : 40; G.lastMerge = -99; G.air = 0.006f;
    G.aiWait = 0.6f + (cpu ? 0.8f : 0);
    for (int i = 0; i < 6; i++) G.queue[i] = rand_tier();
    G.held = G.queue[0]; for (int i = 0; i < 5; i++) G.queue[i] = G.queue[i + 1]; G.queue[5] = rand_tier();
    say(CH[ch].start);
}
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void kill(Orb *o) { o->live = false; }

static void sfx(const char *n) { if (!G.cpu) plat_sfx(n); }
static int attack_for(int combo, int nt, bool full) { int n = 0; if (combo >= 2) n += combo - 1 > 4 ? 4 : combo - 1; if (full) n += 6; else if (nt >= 6) n += nt - 5; return n > 8 ? 8 : n; }
static void send_stones(int n) {   /* first cancel what is already coming at us, then pass the rest to the rival */
    while (n > 0 && G.inc > 0) { G.inc--; n--; }
    if (n > 0 && g_online && gp == &GS[0]) { char b[8]; snprintf(b, 8, "%d", n); net_send(g_peer, "at", b); G.sent += n; plat_sfx("hit"); return; }
    if (n > 0 && G.opp) { Game *o = G.opp; if (o->inc == 0) o->incAt = o->t + 1.6f; o->inc += n; if (o->inc > 12) o->inc = 12; G.sent += n; if (!G.cpu) plat_sfx("hit"); }
}
static void attack(int combo, int nt, bool full) { int n = attack_for(combo, nt, full); if (G.noatk) G.atkAcc += n; else send_stones(n); }
static bool can_merge(const Orb *a, const Orb *b) {   /* same tier, or Aqua's wildcard Depth Orb touching anything below the top tier */
    if (!a->tier || !b->tier) return false; if (a->tier == b->tier) return true;
    return (a->wild && b->tier < NT) || (b->wild && a->tier < NT);
}
static void merge(Orb *a, Orb *b) {
    int tier = (a->wild && !b->wild) ? b->tier : a->tier; float mx = (a->x + b->x) / 2, my = (a->y + b->y) / 2, vx = (a->vx + b->vx) / 2, vy = (a->vy + b->vy) / 2;
    kill(a); kill(b);
    G.combo = (G.t - G.lastMerge < 1.15f) ? G.combo + 1 : 1; G.lastMerge = G.t; if (G.combo > G.bestCombo) G.bestCombo = G.combo; G.merges++;
    float mult = 1 + 0.25f * (G.combo - 1);
    if (G.golden > 0) { mult *= 3; G.golden--; ring(mx, my, 150, RGB(255, 210, 90)); burst(mx, my, RGB(255, 210, 90), 10, 180); }
    if (tier >= NT) {
        add_score((int)(120 * mult + 0.5f), mx, my, RGB(255, 209, 227)); burst(mx, my, RGB(255, 159, 192), 40, 360); ring(mx, my, 260, RGB(255, 209, 227));
        G.shake = 14; G.meter = fminf(100, G.meter + 35); sfx("bloom"); say(CH[G.ch].big); attack(G.combo, NT, true); return;
    }
    int nt = tier + 1; float r = TIERS[nt - 1].r;
    make_orb(nt, clampf(mx, r + 2, JW - r - 2), fminf(my, FLOOR - r - 1), vx * 0.4f, vy * 0.4f, 0.45f);
    if (nt > G.maxTier) G.maxTier = nt; if (nt >= 5) G.bounce = 1;
    add_score((int)(TIERS[nt - 1].pts * mult + 0.5f), mx, my, TIERS[nt - 1].c[1]);
    burst(mx, my, TIERS[nt - 1].c[1], 6 + nt * 2, 120 + nt * 22); ring(mx, my, TIERS[tier - 1].r * 2.2f, TIERS[nt - 1].c[1]);
    sfx(nt >= 7 ? "pop_big" : "pop"); if (nt >= 7) G.shake = fmaxf(G.shake, 5 + nt * 0.5f);
    G.meter = fminf(100, G.meter + (2 + nt * 0.9f + (G.combo - 1) * 3) * (CH[G.ch].id[0] == 'a' && !strcmp(CH[G.ch].id, "aiboss") ? 1.6f : !strcmp(CH[G.ch].id, "una") ? 1.2f : 1.0f));
    if (nt >= 7 && nt == G.maxTier) say(CH[G.ch].big);
    attack(G.combo, nt, false);
}

/* ---- physics */
static int pi_[1400], pj_[1400], npairs;
static void collide_shelf(Orb *o) {
    if (!G.shelf) return;
    float cx = JW / 2, cy = JH * 0.46f, hw = JW * 0.31f, hh = 12;
    float nx = clampf(o->x, cx - hw, cx + hw), ny = clampf(o->y, cy - hh, cy + hh), dx = o->x - nx, dy = o->y - ny, d2 = dx * dx + dy * dy;
    if (d2 >= o->r * o->r) return;
    float d = sqrtf(d2), nxn, nyn, pen;
    if (d > 1e-3f) { nxn = dx / d; nyn = dy / d; pen = o->r - d; } else { nxn = 0; nyn = o->y < cy ? -1 : 1; pen = o->r + hh; }
    o->x += nxn * pen; o->y += nyn * pen;
    float vn = o->vx * nxn + o->vy * nyn; if (vn < 0) { o->vx -= (1.02f) * vn * nxn; o->vy -= 1.02f * vn * nyn; o->vx *= 0.995f; }
}
static void physics(float dt) {
    int live[MAXO], n = 0; for (int i = 0; i < MAXO; i++) if (G.o[i].live) live[n++] = i;
    float g = G.zero > 0 ? 0 : GRAV;
    /* integrate */
    for (int k = 0; k < n; k++) {
        Orb *o = &G.o[live[k]]; o->vy += g * dt;
        if (G.vortex > 0) { float dx = JW / 2 - o->x, dy = JH * 0.68f - o->y, d = fmaxf(30, sqrtf(dx * dx + dy * dy)); float a = GRAV * 12; o->vx += dx / d * a * dt; o->vy += (dy / d * a - GRAV * 0.35f) * dt; }
        float damp = G.zero > 0 ? 0.05f : (G.vortex > 0 ? 0.04f : G.air); float f = powf(1 - damp, dt * 60); o->vx *= f; o->vy *= f;
        o->x += o->vx * dt; o->y += o->vy * dt;
    }
    /* broad phase */
    npairs = 0;
    for (int a = 0; a < n; a++) { Orb *A = &G.o[live[a]]; for (int b = a + 1; b < n && npairs < 1400; b++) { Orb *B = &G.o[live[b]]; float dx = B->x - A->x, dy = B->y - A->y, rs_ = A->r + B->r + 2; if (dx * dx + dy * dy < rs_ * rs_) { pi_[npairs] = live[a]; pj_[npairs] = live[b]; npairs++; } } }
    for (int it = 0; it < 6; it++) {
        for (int k = 0; k < npairs; k++) {
            Orb *A = &G.o[pi_[k]], *B = &G.o[pj_[k]];
            float dx = B->x - A->x, dy = B->y - A->y, d2 = dx * dx + dy * dy, rsum = A->r + B->r;
            if (d2 >= rsum * rsum) continue;
            float d = sqrtf(d2), nx, ny; if (d < 1e-4f) { nx = 0; ny = 1; d = 0; } else { nx = dx / d; ny = dy / d; }
            float pen = rsum - d, ma = A->r * A->r, mb = B->r * B->r, im = 1 / (ma + mb);
            float cor = fmaxf(0, pen - 0.04f) * 0.55f;
            A->x -= nx * cor * mb * im; A->y -= ny * cor * mb * im; B->x += nx * cor * ma * im; B->y += ny * cor * ma * im;
            float rvx = B->vx - A->vx, rvy = B->vy - A->vy, vn = rvx * nx + rvy * ny;
            if (vn < 0) {
                float e = vn < -60 ? 0.1f : 0, j = -(1 + e) * vn / (1 / ma + 1 / mb);
                A->vx -= j * nx / ma; A->vy -= j * ny / ma; B->vx += j * nx / mb; B->vy += j * ny / mb;
                float tx = -ny, ty = nx, vt = rvx * tx + rvy * ty, jt = -vt / (1 / ma + 1 / mb), mx = 0.15f * j; if (jt > mx) jt = mx; if (jt < -mx) jt = -mx;
                A->vx -= jt * tx / ma; A->vy -= jt * ty / ma; B->vx += jt * tx / mb; B->vy += jt * ty / mb;
            }
        }
        for (int k = 0; k < n; k++) {
            Orb *o = &G.o[live[k]];
            if (o->x < o->r) { o->x = o->r; if (o->vx < 0) o->vx = 0; } if (o->x > JW - o->r) { o->x = JW - o->r; if (o->vx > 0) o->vx = 0; }
            if (o->y > FLOOR - o->r) { o->y = FLOOR - o->r; if (o->vy > 0) { o->vy = o->vy > 80 ? -o->vy * 0.08f : 0; o->vx *= 0.97f; } }
            collide_shelf(o);
        }
    }
    for (int k = 0; k < n; k++) { Orb *o = &G.o[live[k]]; o->ang += o->vx / o->r * dt * 0.6f; if (fabsf(o->vx) < 1.5f && fabsf(o->vy) < 3) { o->vx *= 0.9f; if (fabsf(o->vy) < 1.5f) o->vy = 0; } }
}
static void process_merges(void) {
    bool used[MAXO] = { false };
    for (int k = 0; k < npairs; k++) {
        Orb *A = &G.o[pi_[k]], *B = &G.o[pj_[k]]; if (!A->live || !B->live || !can_merge(A, B) || used[pi_[k]] || used[pj_[k]]) continue;
        float dx = B->x - A->x, dy = B->y - A->y, rs_ = A->r + B->r + 1.0f;
        if (dx * dx + dy * dy <= rs_ * rs_) { used[pi_[k]] = used[pj_[k]] = true; merge(A, B); }
    }
}
static void game_over(void) { G.state = S_OVER; G.overAt = G.t; sfx("over"); G.shake = 10; say(CH[G.ch].over); }
static void check_danger(float dt) {
    float worst = 0;
    for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (!o->live) continue; float sp = sqrtf(o->vx * o->vx + o->vy * o->vy);
        if (G.t - o->born > 1.5f && o->y - o->r < LINE_Y && sp < 190) o->over += dt; else o->over = fmaxf(0, o->over - dt * 2);
        if (o->over > worst) worst = o->over; }
    G.warn = clampf(worst / 2.4f, 0, 1); if (worst >= 2.4f) game_over();
}

/* ---- abilities */
static bool ability_ready(void) { return G.meter >= 100 && G.state == S_PLAY; }
static void flame(Orb *o) { if (!o->tier) { burst(o->x, o->y, RGB(184, 170, 182), 8, 150); kill(o); return; } add_score((TIERS[o->tier - 1].pts + 1) / 2, o->x, o->y, RGB(255, 176, 103)); burst(o->x, o->y, RGB(255, 138, 61), 12 + o->tier * 2, 260); kill(o); }
static bool use_ability(void) {
    if (!ability_ready()) return false;
    const char *id = CH[G.ch].id;
    if (!strcmp(id, "cody")) {
        Orb *pa[2] = { NULL, NULL }, *pb[2] = { NULL, NULL };
        for (int k = 0; k < 2; k++) {   /* the buff: the two best pairs merge */
            float bs = -1e9f;
            for (int i = 0; i < MAXO; i++) for (int j = i + 1; j < MAXO; j++) { Orb *a = &G.o[i], *b = &G.o[j]; if (!a->live || !b->live || !a->tier || a->tier != b->tier) continue; if (k && (a == pa[0] || a == pb[0] || b == pa[0] || b == pb[0])) continue; float d = hypotf(a->x - b->x, a->y - b->y), sc = a->tier * 1000 - d; if (sc > bs) { bs = sc; pa[k] = a; pb[k] = b; } }
        }
        if (!pa[0]) { say("Nothing to rally yet!"); return false; }
        G.combo = 0; for (int k = 0; k < 2; k++) if (pa[k]) { ring(pa[k]->x, pa[k]->y, 120, RGB(201, 189, 245)); merge(pa[k], pb[k]); }
    } else if (!strcmp(id, "uraraka")) { G.zero = 4.5f; for (int i = 0; i < MAXO; i++) if (G.o[i].live) { G.o[i].vx = G.o[i].vx * 0.3f + rr(-84, 84); G.o[i].vy = -rr(36, 132); } ring(JW / 2, JH / 2, 420, RGB(255, 179, 203)); }
    else if (!strcmp(id, "joseph")) { G.shake = 16; for (int i = 0; i < MAXO; i++) if (G.o[i].live) { G.o[i].vx = rr(-300, 300); G.o[i].vy = -rr(240, 660); } ring(JW / 2, JH - 40, 360, RGB(156, 196, 232)); }
    else if (!strcmp(id, "falcon")) { G.punch = true; G.px = clampf(G.pointer, 40, JW - 40); G.py = -60; sfx("fire"); }
    else if (!strcmp(id, "cementoss")) { G.shelf = true; G.shelfLife = 10; G.shake = 8; burst(JW / 2, JH * 0.46f, RGB(201, 179, 154), 24, 220); }
    else if (!strcmp(id, "maki")) {
        int low = 99; for (int i = 0; i < MAXO; i++) if (G.o[i].live && G.o[i].tier > 0 && G.o[i].tier < low) low = G.o[i].tier; if (low == 99) { say("Nothing to burn yet!"); return false; }
        G.shake = 10; ring(JW / 2, JH / 2, 480, RGB(255, 138, 61)); for (int i = 0; i < MAXO; i++) if (G.o[i].live && (G.o[i].tier == low || G.o[i].tier == 0)) flame(&G.o[i]);   /* the buff: stones burn too */
    } else if (!strcmp(id, "light")) { G.state = S_DECREE; return true; }
    else if (!strcmp(id, "shigaraki")) { bool any = false; for (int i = 0; i < MAXO; i++) any |= G.o[i].live; if (!any) { say("Nothing to crumble yet!"); return false; } G.state = S_DECAY; return true; }
    else if (!strcmp(id, "allforone")) { G.vortex = 2.2f; }
    else if (!strcmp(id, "bigbird")) { G.countLeft = 4; ring(G.pointer, 20, 150, RGB(242, 194, 48)); say("Five of the same, coming up!"); }
    else if (!strcmp(id, "nagant")) { bool any = false; for (int i = 0; i < MAXO; i++) any |= G.o[i].live; if (!any) { say("Nothing to shoot yet!"); return false; } G.snipe = true; G.state = S_DECAY; return true; }
    else if (!strcmp(id, "mrtim")) {
        Orb *big = NULL, *small = NULL;
        for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (!o->live || !o->tier) continue; if (o->tier < NT && (!big || o->tier > big->tier)) big = o; if (!small || o->tier < small->tier) small = o; }
        if (!big || !small || big == small) { say("Nothing to buy out yet!"); return false; }
        ring(small->x, small->y, 90, RGB(209, 167, 60)); burst(small->x, small->y, RGB(255, 229, 143), 14, 200);
        float bx = big->x, by = big->y; int nt = big->tier + 1; kill(small); kill(big);
        make_orb(nt, clampf(bx, TIERS[nt - 1].r + 2, JW - TIERS[nt - 1].r - 2), fminf(by, FLOOR - TIERS[nt - 1].r - 1), 0, 0, 0.6f);
        if (nt > G.maxTier) G.maxTier = nt; add_score(TIERS[nt - 1].pts, bx, by, RGB(255, 229, 143)); ring(bx, by, TIERS[nt - 1].r * 2.4f, RGB(255, 229, 143)); G.shake = 6;
    }
    else if (!strcmp(id, "minion")) { G.echo = 2; ring(G.pointer, 20, 130, RGB(185, 185, 201)); say("Your next two drops will echo"); }
    else if (!strcmp(id, "una")) {   /* Stylus Link: tap an orb and it merges with its nearest twin (the meter is only spent on a successful link) */
        bool any = false; for (int i = 0; i < MAXO && !any; i++) for (int j = i + 1; j < MAXO; j++) if (G.o[i].live && G.o[j].live && G.o[i].tier && G.o[i].tier == G.o[j].tier && G.o[i].tier < NT) { any = true; break; }
        if (!any) { say("Nothing to link yet!"); return false; } G.link = true; G.state = S_DECAY; return true;
    }
    else if (!strcmp(id, "aqua")) { G.wildNext = true; ring(G.pointer, 20, 140, RGB(159, 227, 255)); say("Your next drop is a wildcard Depth Orb"); }
    else if (!strcmp(id, "aiboss")) {
        int n = 0; G.noatk = true; G.atkAcc = 0;
        for (int guard = 0; guard < 60; guard++) {
            Orb *pa = NULL, *pb = NULL;
            for (int i = 0; i < MAXO && !pa; i++) for (int j = i + 1; j < MAXO; j++) { Orb *a = &G.o[i], *b = &G.o[j]; if (a->live && b->live && a->tier == b->tier && a->tier > 0 && a->tier < NT) { pa = a; pb = b; break; } }
            if (!pa) break; G.lastMerge = G.t; merge(pa, pb); n++;
        }
        G.noatk = false; { int a = G.atkAcc > 10 ? 10 : G.atkAcc; G.atkAcc = 0; send_stones(a); }
        if (!n) { say("No pairs to solve yet!"); return false; }
        ring(JW / 2, JH / 2, 420, RGB(79, 208, 255)); G.shake = 10; say("Solved. Stones incoming!");
        { int k = 4 + n / 2; if (k > 9) k = 9; G.stones += k; G.stoneT = G.t + 0.7f; G.longStones += k; }   /* the cost: long-lived stones */
    }
    G.meter = !strcmp(id, "joseph") ? 25 : 0; return true;   /* Joseph: the buff refunds a quarter of the meter */
}
static void decay_at(float lx, float ly) {
    Orb *hit = NULL; for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (o->live && hypotf(o->x - lx, o->y - ly) <= o->r) hit = o; }
    if (!hit) return;
    if (G.link) {
        int t = hit->tier; if (!t || t >= NT) { say("Pick an orb that is not a stone or a Cherry Tree"); return; }
        Orb *twin = NULL; float td = 1e9f; for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (!o->live || o == hit || o->tier != t) continue; float d = hypotf(o->x - hit->x, o->y - hit->y); if (d < td) { td = d; twin = o; } }
        if (!twin) { say("That one has no twin yet"); return; }
        G.link = false; ring(hit->x, hit->y, 110, RGB(127, 214, 255)); ring(twin->x, twin->y, 110, RGB(127, 214, 255)); burst(hit->x, hit->y, RGB(127, 214, 255), 10, 200);
        sfx("pop"); G.combo = 0; merge(hit, twin); G.meter = 0; G.state = S_PLAY; return;
    }
    if (G.snipe) {
        G.snipe = false; add_score(((hit->tier ? TIERS[hit->tier - 1].pts : 4) * 3 + 1) / 2 + 1, hit->x, hit->y, RGB(201, 166, 255)); burst(hit->x, hit->y, RGB(201, 166, 255), 14 + hit->tier * 2, 220);
        ring(hit->x, hit->y, hit->r * 2.2f, RGB(201, 166, 255)); kill(hit); G.shake = 4; G.meter = 0; G.state = S_PLAY; return;
    }
    float px = hit->x, py = hit->y, hr = hit->r; burst(px, py, RGB(143, 183, 207), 20, 240); ring(px, py, hr * 2.6f, RGB(143, 183, 207)); kill(hit);
    for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (!o->live || o->tier <= 1) continue; if (hypotf(o->x - px, o->y - py) < hr + o->r + 14) { float x = o->x, y = o->y, vx = o->vx, vy = o->vy; int nt = o->tier - 1; kill(o); make_orb(nt, x, y, vx, vy - 60, 0.5f); } }
    G.shake = 6; G.meter = 0; G.state = S_PLAY;
}
static void step_abilities(float dt) {
    if (G.inc > 0 && G.state != S_OVER && G.t >= G.incAt) { G.stones += G.inc; G.inc = 0; G.stoneT = G.t; if (!G.cpu) plat_sfx("alert"); }
    if (G.stones > 0 && G.state != S_OVER && G.t >= G.stoneT) {
        Orb *st = make_orb(0, rr(34, JW - 34), -40, rr(-70, 70), 120, 0.3f);
        if (st) { if (G.longStones > 0) { G.longStones--; st->life = 75; } G.shake = fmaxf(G.shake, 4); sfx("drop"); }
        G.stones--; G.stoneT = G.t + 0.28f;
    }
    for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (o->live && !o->tier && G.t - o->born > o->life) { burst(o->x, o->y, RGB(184, 170, 182), 9, 150); kill(o); } }
    if (G.zero > 0) { G.zero -= dt; if (G.zero <= 0) ring(JW / 2, JH / 2, 300, RGB(255, 209, 227)); }
    if (G.vortex > 0) G.vortex -= dt;
    if (G.shelf) { G.shelfLife -= dt; if (G.shelfLife <= 0) { G.shelf = false; burst(JW / 2, JH * 0.46f, RGB(168, 149, 127), 30, 260); } }
    if (G.punch) {
        G.py += 1150 * dt; bool end = G.py > FLOOR - 20;
        for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (!o->live) continue; if (hypotf(o->x - G.px, o->y - G.py) < o->r + 36) { if (o->tier <= 7) { flame(o); G.shake = 9; } else end = true; } }
        if (end) { burst(G.px, fminf(G.py, FLOOR - 20), RGB(255, 138, 61), 26, 340); ring(G.px, G.py, 200, RGB(255, 138, 61)); G.shake = 12; G.punch = false; }
    }
}
static void drop(void) {
    if (G.state != S_PLAY || G.t < G.dropReady) return;
    float r = TIERS[G.held - 1].r; Orb *first = make_orb(G.held, clampf(G.pointer, r + 3, JW - r - 3), -46, 0, 90, 0.35f);
    if (G.wildNext) { G.wildNext = false; if (first) first->wild = true; burst(G.pointer, 0, RGB(159, 227, 255), 14, 160); ring(G.pointer, 10, r * 1.8f, RGB(159, 227, 255)); }
    if (G.echo > 0) { G.echo--; float ex = clampf(clampf(G.pointer, r + 3, JW - r - 3) + (G.pointer < JW / 2 ? 1 : -1) * r * 2.15f, r + 3, JW - r - 3); make_orb(G.held, ex, -46 - r * 0.2f, 0, 90, 0.35f); ring(ex, 20, r * 1.6f, RGB(185, 185, 201)); }
    sfx("drop");
    if (G.countLeft > 0) G.countLeft--;
    else { G.held = G.queue[0]; for (int i = 0; i < 5; i++) G.queue[i] = G.queue[i + 1]; G.queue[5] = rand_tier(); }
    G.dropReady = G.t + 0.5f; G.combo = 0;
}
static void step(float dt) {
    G.t += dt;
    if (G.state != S_OVER) step_abilities(dt);
    physics(dt * 0.5f); physics(dt * 0.5f);
    if (G.state != S_OVER) { process_merges(); check_danger(dt); }
    for (int i = 0; i < MAXO; i++) if (G.o[i].live && G.o[i].pop > 0) G.o[i].pop = fmaxf(0, G.o[i].pop - dt * 3.2f);
    for (int i = 0; i < G.np; ) { Part *q = &G.p[i]; q->life -= dt; q->vy += 500 * dt; q->x += q->vx * dt; q->y += q->vy * dt; if (q->life <= 0) G.p[i] = G.p[--G.np]; else i++; }
    for (int i = 0; i < 10; i++) if (G.pop[i].life > 0) { G.pop[i].life -= dt; G.pop[i].y -= 38 * dt; }
    for (int i = 0; i < 8; i++) if (G.rg[i].life > 0) G.rg[i].life -= dt;
    G.shake = fmaxf(0, G.shake - dt * 30); if (G.quipT > 0) G.quipT -= dt;
}

/* ======================================================================== CPU player */
typedef struct { float react, noise, jitter, speed, blunder, abdelay; } Diff;
static const Diff DF[10] = {   /* level 1 (sleepy) .. 10 (CORTEX-9) */
    { 1.15f, 130, 70, 160, 0.22f, 99 },  { 0.95f, 105, 55, 190, 0.17f, 12 }, { 0.78f, 82, 42, 230, 0.13f, 8 },  { 0.62f, 62, 32, 280, 0.09f, 5.5f }, { 0.48f, 46, 24, 330, 0.07f, 4 },
    { 0.36f, 32, 17, 400, 0.05f, 2.8f }, { 0.27f, 22, 11, 470, 0.03f, 1.8f }, { 0.19f, 13, 7, 560, 0.02f, 1.0f }, { 0.12f, 6, 4, 700, 0.008f, 0.5f }, { 0.06f, 2, 1.5f, 950, 0, 0.15f },
};
static float choose_x(const Diff *d) {
    int h = G.held; float r = TIERS[h - 1].r, best = -1e9f, bx = JW / 2;
    if (frand() < d->blunder) return rr(r + 3, JW - r - 3);
    for (int k = 0; k < 26; k++) {
        float x = r + 3 + (JW - 2 * r - 6) * k / 25.0f, yl = FLOOR - r; const Orb *sup = NULL;
        for (int i = 0; i < MAXO; i++) { const Orb *o = &G.o[i]; if (!o->live) continue; float dx = fabsf(o->x - x), rr_ = o->r + r; if (dx < rr_) { float y = o->y - sqrtf(rr_ * rr_ - dx * dx); if (y < yl) { yl = y; sup = o; } } }
        float s = yl * 0.12f;
        if (yl - r < LINE_Y + 40) s -= 300; else if (yl - r < LINE_Y + 120) s -= 60;
        if (sup) { if (sup->tier == h) s += 140; else if (sup->tier && sup->tier < h) s -= (h - sup->tier) * 22; else if (!sup->tier) s -= 10; }
        for (int i = 0; i < MAXO; i++) { const Orb *o = &G.o[i]; if (!o->live || o->tier != h) continue; float dist = hypotf(o->x - x, o->y - yl) - (o->r + r); if (dist < 30) s += 120 - dist * 2.5f; }
        float wall = fminf(x - r, JW - x - r); if (h >= 6) s += (60 - fminf(60, wall)) * 0.5f;
        s += rr(-1, 1) * d->noise;
        if (s > best) { best = s; bx = x; }
    }
    return clampf(bx + rr(-1, 1) * d->jitter, r + 3, JW - r - 3);
}
static Orb *topmost(void) { Orb *t = NULL; for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (o->live && (!t || o->y - o->r < t->y - t->r)) t = o; } return t; }
static void cpu_ai(float dt) {
    const Diff *d = &DF[(G.diff < 1 ? 1 : G.diff > 10 ? 10 : G.diff) - 1]; if (G.state == S_OVER) return;
    if (G.state == S_DECREE) {
        G.aiDec += dt; if (G.aiDec > 0.6f) { G.aiDec = 0; int best = 2, bt = 0; for (int i = 0; i < MAXO; i++) if (G.o[i].live && G.o[i].tier >= 1 && G.o[i].tier <= 5 && G.o[i].tier > bt) bt = G.o[i].tier; if (bt) best = bt; G.held = best; G.meter = 0; G.state = S_PLAY; } return;
    }
    if (G.state == S_DECAY) {
        G.aiDec += dt; if (G.aiDec > 0.7f) { G.aiDec = 0; Orb *t = topmost();
            if (G.link) {   /* Una as a CPU: link the highest orb that has a twin */
                t = NULL; for (int i = 0; i < MAXO; i++) { Orb *a = &G.o[i]; if (!a->live || !a->tier || a->tier >= NT) continue; for (int j = 0; j < MAXO; j++) if (j != i && G.o[j].live && G.o[j].tier == a->tier) { if (!t || a->tier > t->tier) t = a; break; } }
                if (!t) { G.link = false; G.state = S_PLAY; } else decay_at(t->x, t->y); return;
            }
            if (t) decay_at(t->x, t->y); else { G.snipe = false; G.state = S_PLAY; } } return;
    }
    if (!G.aiHas && G.t >= G.dropReady) { G.aiWait -= dt; if (G.aiWait <= 0) { G.aiTarget = choose_x(d); G.aiHas = true; } }
    if (G.aiHas) {
        float dx = G.aiTarget - G.pointer, st = d->speed * dt;
        if (fabsf(dx) <= st) { G.pointer = G.aiTarget; if (G.t >= G.dropReady) { drop(); G.aiHas = false; G.aiWait = d->react * rr(0.6f, 1.4f); } }
        else G.pointer += dx > 0 ? st : -st;
    }
    if (ability_ready()) {
        G.aiAb += dt; Orb *t = topmost(); bool danger = G.warn > 0.2f || (t && t->y - t->r < LINE_Y + 150);
        if (G.aiAb > d->abdelay || (danger && G.diff >= 3 && G.aiAb > 0.35f)) G.aiAb = use_ability() ? 0 : -3;
    } else G.aiAb = 0;
}

/* ======================================================================== drawing */
static float JX = 10, JY = 26;
static float sx(float x) { return JX + x * JS; }
static float sy(float y) { return JY + y * JS; }
void bd_draw_orb(float x, float y, float r, int tier, float ang, float pop) {
    float d = 2 * r * (1 + pop * 0.25f);
    if (!tier) { r = d / 2; plat_circle(x, y + 2, r, RGBA(60, 25, 40, 70)); plat_circle(x, y, r, RGB(110, 100, 118)); plat_circle(x, y - r * 0.05f, r * 0.88f, RGB(170, 158, 170)); plat_circle(x - r * 0.28f, y - r * 0.3f, r * 0.26f, RGBA(255, 255, 255, 150)); return; }
    int px = d <= 36 ? 32 : d <= 72 ? 64 : 128; char nm[24]; snprintf(nm, 24, "orb%d_%d", px, tier);
    Img *im = img_get(nm);
    if (im) { float sc = d / px; plat_img_draw(im, x - d / 2, y - d / 2, sc, sc, ang * 0.35f, RGB(255, 255, 255)); return; }
    const uint32_t *c = TIERS[tier - 1].c; r = d / 2;
    plat_circle(x, y, r, c[2]); plat_circle(x, y - r * 0.04f, r * 0.9f, c[1]); plat_circle(x - r * 0.28f, y - r * 0.32f, r * 0.28f, col_alpha(c[0], 0.9f));
}
#define draw_orb bd_draw_orb
static void draw_jar(void) {
    float ox = G.shake > 0 ? sinf(G.t * 90) * G.shake * 0.12f : 0; bool hot = G.inc > 0 && ((int)(G.t * 6) & 1);
    ui_card(JX - 5 + ox, JY - 4, JW * JS + 10, JH * JS + 10, 8, hot ? RGB(214, 60, 84) : RGB(196, 138, 150));
    ui_card(JX - 3 + ox, JY - 2, JW * JS + 6, JH * JS + 6, 6, hot ? RGB(255, 170, 180) : RGB(236, 188, 198));
    plat_rect_grad(JX + ox, JY, JW * JS, JH * JS, RGB(255, 246, 244), RGB(255, 220, 228));
    plat_rect(JX + 3 + ox, JY, 2, JH * JS, RGBA(255, 255, 255, 120));
    float ly = sy(LINE_Y), wa = G.warn;
    for (int x = 0; x < (int)(JW * JS); x += 8) plat_rect(JX + x + ox, ly, 4, 1, wa > 0.1f ? RGBA(230, 60, 80, 200) : RGBA(200, 120, 140, 130));
    if (G.shelf) plat_rrect(sx(JW * 0.19f) + ox, sy(JH * 0.46f - 12), JW * 0.62f * JS, 24 * JS, 2, RGB(130, 112, 96));
    for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (o->live) { draw_orb(sx(o->x) + ox, sy(o->y), o->r * JS, o->tier, o->ang, o->pop); if (o->wild) { float hh = fmodf(ui_time * 240, 360) / 60.0f; int k = (int)hh % 6; static const uint32_t RB[6] = { RGB(255, 120, 150), RGB(255, 190, 100), RGB(255, 240, 120), RGB(130, 240, 160), RGB(120, 200, 255), RGB(190, 150, 255) }; plat_ring(sx(o->x) + ox, sy(o->y), o->r * JS * 0.9f, 3, RB[k]); } } }
    for (int i = 0; i < 8; i++) if (G.rg[i].life > 0) { float f = 1 - G.rg[i].life / 0.5f; plat_ring(sx(G.rg[i].x), sy(G.rg[i].y), (G.rg[i].r0 + (G.rg[i].r1 - G.rg[i].r0) * f) * JS, 1.5f, col_alpha(G.rg[i].col, 1 - f)); }
    for (int i = 0; i < G.np; i++) { Part *q = &G.p[i]; plat_rect(sx(q->x) - 1, sy(q->y) - 1, 2, 2, col_alpha(q->col, q->life / q->max)); }
    if (G.punch) { plat_circle(sx(G.px), sy(G.py), 36 * JS, RGB(255, 176, 60)); plat_circle(sx(G.px), sy(G.py), 22 * JS, RGB(255, 235, 150)); }
    if (G.vortex > 0) plat_ring(sx(JW / 2), sy(JH * 0.68f), 18 + 8 * sinf(G.t * 8), 2, RGBA(150, 40, 60, 160));
    for (int i = 0; i < 10; i++) if (G.pop[i].life > 0) plat_text(sx(G.pop[i].x), sy(G.pop[i].y) - 6, 13, col_alpha(RGB(255, 255, 255), fminf(1, G.pop[i].life * 2)), T_CENTER | T_SHADOW, G.pop[i].t);
    if (G.state == S_PLAY || G.state == S_DECAY) {
        float r = TIERS[G.held - 1].r, x = clampf(G.pointer, r + 3, JW - r - 3);
        plat_line(sx(x), sy(-30) + 4, sx(x), sy(JH - 20), 1, RGBA(120, 70, 90, 70));
        if (G.t >= G.dropReady) draw_orb(sx(x), JY - 8 + 2, r * JS * 0.9f, G.held, 0, 0);
    }
    if (G.warn > 0.15f) plat_rect(JX, JY, JW * JS, 2, RGBA(230, 60, 80, (int)(200 * G.warn)));
    if (G.inc > 0) {   /* stones on their way */
        float f = 1 - (G.incAt - G.t) / 1.6f; if (f < 0) f = 0; if (f > 1) f = 1;
        plat_rrect(JX + 4 + ox, JY + 4, 14 + (G.inc > 6 ? 6 : G.inc) * 11 + 24, 18, 9, RGBA(60, 20, 40, 190));
        for (int i = 0; i < G.inc && i < 6; i++) plat_circle(JX + 16 + ox + i * 11, JY + 13, 4.2f, RGB(190, 178, 190));
        char b[8]; snprintf(b, 8, "x%d", G.inc); plat_text(JX + 16 + ox + (G.inc > 6 ? 6 : G.inc) * 11, JY + 5, 12, RGB(255, 200, 210), 0, b);
        plat_rect(JX + 6 + ox, JY + 20, (JW * JS - 12) * f, 2, RGBA(255, 90, 110, 220));
    }
}
static void time_str(char *b, int secs) { if (secs < 0) secs = 0; snprintf(b, 16, "%d:%02d", secs / 60, secs % 60); }
static int g_dsel;   /* decree picker cursor */
static void draw_panel(bool vs, int secs) {
    const Ch *h = &CH[G.ch]; float x0 = 178, w = 136;
    ui_card(x0, 8, w, 46, 12, RGBA(255, 255, 255, 46));
    plat_text(x0 + 8, 10, 12, RGB(255, 210, 225), 0, "Score"); char b[40]; snprintf(b, 40, "%d", G.score); plat_text(x0 + 8, 24, 22, RGB(255, 255, 255), T_SHADOW, b);
    plat_text(x0 + w - 6, 12, 12, RGB(255, 210, 225), T_RIGHT, G.combo > 1 ? (snprintf(b, 40, "x%d combo", G.combo), b) : "");
    ui_card(x0, 60, w, 52, 12, RGBA(255, 255, 255, 46)); plat_text(x0 + 8, 62, 12, RGB(255, 210, 225), 0, "Next");
    int nshow = (!strcmp(h->id, "light") || !strcmp(h->id, "aiboss")) ? 4 : !strcmp(h->id, "aqua") ? 2 : 1;
    for (int i = 0; i < nshow; i++) { int tr = G.queue[i]; float r = TIERS[tr - 1].r * 0.34f; draw_orb(x0 + 22 + i * 32, 92, r > 17 ? 17 : r, tr, 0, 0); }
    float by = 118; bool ready = ability_ready();
    ui_card(x0, by, w, 52, 12, ready ? RGB(255, 236, 242) : RGBA(255, 255, 255, 40));
    if (ready) plat_rrect_line(x0 - 1, by - 1, w + 2, 54, 12, RGBA(255, 120, 165, 120 + (int)(100 * sinf(G.t * 8))));
    plat_text(x0 + w / 2, by + 3, 14, ready ? RGB(110, 40, 80) : RGB(255, 235, 245), T_CENTER, h->ab_name);
    ui_card(x0 + 8, by + 24, w - 16, 8, 4, RGBA(0, 0, 0, 80)); if (G.meter > 3) ui_card(x0 + 8, by + 24, (w - 16) * G.meter / 100, 8, 4, ready ? RGB(255, 120, 165) : RGB(190, 140, 220));
    plat_text(x0 + w / 2, by + 34, 12, ready ? RGB(110, 40, 80) : RGB(255, 225, 238), T_CENTER, ready ? "TAP or press X!" : "charging...");
    ui_button(x0, 178, 64, 26, "Pause", false, RGB(255, 247, 250), 14);
    if (vs) { time_str(b, secs); ui_card(x0 + 70, 178, 66, 26, 10, secs <= 10 ? RGB(255, 120, 130) : RGBA(255, 255, 255, 60)); plat_text(x0 + 103, 180, 20, RGB(255, 255, 255), T_CENTER | T_SHADOW, b); }
    else { plat_text(x0 + 70, 182, 11, RGBA(255, 255, 255, 170), 0, "touch jar: aim,"); plat_text(x0 + 70, 193, 11, RGBA(255, 255, 255, 170), 0, "release: drop"); }
    plat_text(x0 + w / 2, 212, 11, RGBA(255, 255, 255, 150), T_CENTER, "D-pad aim  A drop  X power");
}
static void draw_bg_top(const Ch *h) {
    char nm[60]; snprintf(nm, 60, "bg_%s", h->bg); Img *bg = img_get(nm);
    if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); else plat_rect_grad(0, 0, 400, 240, RGB(120, 70, 120), RGB(40, 20, 60));
    plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 105)); ui_fade_edges();
}
static void portrait(const Ch *h, float x, float y, float size, float bounce) {
    char nm[40]; snprintf(nm, 40, "chb_%s", h->id); Img *im = img_get(nm); if (!im) return;
    float sc = size / 192.0f, bob = sinf(ui_time * 2.2f) * 1.5f - bounce * 10;
    plat_img_draw(im, x, y + bob, sc, sc, 0, RGB(255, 255, 255));
}
static void draw_quip(float x, float y, float w) {
    if (G.quipT <= 0) return; ui_card(x, y, w, 40, 14, RGB(255, 250, 252)); ui_text_box(x + 8, y + 4, w - 16, 13, RGB(80, 40, 64), G.quip, 2);
}
static void draw_top_solo(void) {
    const Ch *h = &CH[G.ch]; draw_bg_top(h); portrait(h, 8, 96, 136, G.bounce);
    ui_card(196, 8, 196, 70, 12, RGBA(20, 8, 30, 175));
    plat_text(206, 12, 18, h->color, T_SHADOW, h->name);
    char b[80]; snprintf(b, 80, "Score %d", G.score); plat_text(206, 36, 18, RGB(255, 255, 255), T_SHADOW, b);
    snprintf(b, 80, "Best %d", ST.best > G.score ? ST.best : G.score); plat_text(206, 58, 13, RGB(255, 220, 232), 0, b);
    draw_quip(196, 88, 196);
    ui_card(150, 150, 244, 80, 12, RGBA(20, 8, 30, 175)); plat_text(158, 152, 11, RGB(255, 210, 225), 0, "Merge chain  (match two to grow)");
    for (int i = 0; i < NT; i++) { float x = 166 + i * 23, y = 188, r = 4 + i * 0.95f; draw_orb(x, y, r, i + 1, 0, 0); if (i == G.maxTier - 1) plat_rect(x - 2, y + 15, 4, 3, RGB(255, 230, 140)); }
    plat_text(272, 206, 11, RGBA(255, 255, 255, 190), T_CENTER, "Petal > Bud > Blossom > ... > Cherry Tree");
    plat_text(272, 217, 11, RGBA(255, 255, 255, 140), T_CENTER, G.maxTier ? TIERS[G.maxTier - 1].name : "");
}
/* versus: the rival's jar, live. `me` = the player's score for the little scoreboard */
static void draw_top_vs(int myscore, int secs, int level) {
    const Ch *h = &CH[G.ch]; draw_bg_top(h);
    JX = 236; JY = 14; draw_jar();
    portrait(h, 6, 92, 138, G.bounce);
    ui_card(8, 8, 214, 52, 12, RGBA(20, 8, 30, 185));
    plat_text(18, 10, 18, h->color, T_SHADOW, h->name);
    char b[48]; if (g_label[0]) snprintf(b, 48, "%s", g_label); else snprintf(b, 48, "CPU Lv.%d", level); plat_text(212, 13, 12, RGB(255, 210, 225), T_RIGHT, b);
    plat_text(18, 31, 11, RGB(255, 225, 238), 0, h->ab_name);
    ui_card(100, 35, 112, 8, 4, RGBA(0, 0, 0, 100)); if (G.meter > 3) ui_card(100, 35, 112 * G.meter / 100, 8, 4, G.meter >= 100 ? RGB(255, 120, 165) : RGB(190, 140, 220));
    if (G.quipT > 0) draw_quip(10, 62, 206);
    ui_card(146, 106, 76, 122, 12, RGBA(20, 8, 30, 185));
    time_str(b, secs); plat_text(184, 110, 11, RGB(255, 210, 225), T_CENTER, "TIME"); plat_text(184, 122, 24, secs <= 10 ? RGB(255, 130, 140) : RGB(255, 255, 255), T_CENTER | T_SHADOW, b);
    plat_text(184, 154, 11, RGB(255, 210, 225), T_CENTER, "RIVAL"); snprintf(b, 48, "%d", G.score); plat_text(184, 165, 17, h->color, T_CENTER | T_SHADOW, b);
    plat_text(184, 188, 11, RGB(200, 255, 225), T_CENTER, "YOU"); snprintf(b, 48, "%d", myscore); plat_text(184, 199, 17, RGB(255, 255, 255), T_CENTER | T_SHADOW, b);
}

/* ======================================================================== online: snapshots of our jar, and the mirror of theirs */
static void snap_encode(const Game *g, char *b, int cap) {   /* "score meter state inc pointer held warn|idx:tier:x:y:ang10 ..." */
    int n = snprintf(b, cap, "%d %d %d %d %d %d %d|", g->score, (int)g->meter, g->state, g->inc, (int)g->pointer, g->held, (int)(g->warn * 100));
    for (int i = 0; i < MAXO && n < cap - 40; i++) { const Orb *o = &g->o[i]; if (o->live) n += snprintf(b + n, cap - n, "%d:%d:%d:%d:%d ", i, o->tier, (int)o->x, (int)o->y, (int)(o->ang * 10)); }
}
static void snap_apply(Game *m, const char *s) {
    char *e; long v[7]; for (int i = 0; i < 7; i++) { v[i] = strtol(s, &e, 10); if (e == s) return; s = e; }
    if (*s != '|') return; s++;
    m->score = (int)v[0]; m->meter = (float)v[1]; m->state = (int)v[2] == S_DECREE || (int)v[2] == S_DECAY || (int)v[2] == S_PLAY ? (int)v[2] : S_PLAY;
    int inc = (int)v[3]; if (inc > 0 && m->inc == 0) m->incAt = m->t + 1.6f; m->inc = inc < 0 ? 0 : inc > 12 ? 12 : inc;
    m->aiTarget = (float)v[4]; m->held = (int)v[5] < 1 || (int)v[5] > NT ? 1 : (int)v[5]; m->warn = (float)v[6] / 100;
    bool seen[MAXO]; memset(seen, 0, sizeof seen);
    for (;;) {
        long idx = strtol(s, &e, 10); if (e == s) break; s = e; if (*s++ != ':') break;
        long tier = strtol(s, &e, 10); s = e; if (*s++ != ':') break;
        long x = strtol(s, &e, 10); s = e; if (*s++ != ':') break;
        long y = strtol(s, &e, 10); s = e; if (*s++ != ':') break;
        long a = strtol(s, &e, 10); s = e;
        if (idx < 0 || idx >= MAXO || tier < 0 || tier > NT) continue;
        Orb *o = &m->o[idx]; seen[idx] = true;
        if (!o->live || o->tier != (int)tier) { bool fresh = !o->live; o->live = true; o->r = tier ? TIERS[tier - 1].r : 26; if (fresh) { o->x = (float)x; o->y = (float)y; } o->pop = fresh ? 0 : 0.6f; o->tier = (int)tier; }
        o->vx = (float)x; o->vy = (float)y; o->over = a / 10.0f;
    }
    for (int i = 0; i < MAXO; i++) if (!seen[i]) m->o[i].live = false;
}
static void mirror_step(Game *m, float dt) {
    m->t += dt; float k = dt * 14; if (k > 1) k = 1;
    for (int i = 0; i < MAXO; i++) { Orb *o = &m->o[i]; if (!o->live) continue; o->x += (o->vx - o->x) * k; o->y += (o->vy - o->y) * k; o->ang += (o->over - o->ang) * k; if (o->pop > 0) o->pop = fmaxf(0, o->pop - dt * 3.2f); }
    m->pointer += (m->aiTarget - m->pointer) * k; m->shake = fmaxf(0, m->shake - dt * 30); m->dropReady = 0;
}

/* ======================================================================== the match */
int diff_for_stage(int stage) { static const int D[NSTAGE] = { 1, 2, 3, 4, 5, 6, 8, 10 }; return D[(stage < 1 ? 1 : stage > NSTAGE ? NSTAGE : stage) - 1]; }
#define R_RESTART 99
static void big_text(float cx, float cy, float size, uint32_t col, const char *s, float k) {
    float sz = size * (1 + 0.35f * (1 - k) * (1 - k)); plat_text(cx + 2, cy - sz / 2 + 3, sz, RGBA(40, 10, 50, 170), T_CENTER, s); plat_text(cx, cy - sz / 2, sz, col, T_CENTER, s);
}
static MatchResult play_once(const MatchCfg *c) {
    bool vs = c->mode != M_ENDLESS, onl = c->mode == M_ONLINE; MatchResult R; memset(&R, 0, sizeof R);
    g_online = onl; g_peer = c->peer; g_label[0] = 0; if (onl) snprintf(g_label, sizeof g_label, "%s", c->oname);
    bool oppOver = false, oppLeft = false, finSent = false; int oppFinal = -1; float finWait = 0, quiet = 0; int snapT = 0;
    Game *P = &GS[0], *O = &GS[1]; rs ^= (unsigned)plat_time_ms() * 2654435761u;
    gp = P; reset(c->pch, false, 0); P->opp = NULL;
    memset(O, 0, sizeof *O);
    if (vs) { gp = O; reset(c->och, true, c->diff); O->opp = P; P->opp = O; }
    if (onl) { O->dropReady = 0; O->aiTarget = JW / 2; }
    gp = P;
    bd_music(vs ? (c->diff >= 8 ? "battle" : "festival") : "spring");
    float countdown = onl ? 99.0f : vs ? 3.2f : 0.0f, clock = getenv("BD_SECS") ? (float)atoi(getenv("BD_SECS")) : (float)MATCH_SECS, endT = -1; int endKind = 0; bool touching = false; g_dsel = 0; int lastcd = 4; const float clockLen = clock;
    while (ui_frame()) {
        const Input *in = plat_input(); gp = P;
        if (onl) {   /* relay messages from the opponent + the shared clock */
            NetMsg m; while (net_pop(&m)) {
                if (m.from != c->peer) { if (!strcmp(m.type, "ch")) net_send(m.from, "no", "busy"); continue; }
                quiet = 0;
                if (!strcmp(m.type, "sn")) snap_apply(O, m.data);
                else if (!strcmp(m.type, "at")) { int n = atoi(m.data); if (n > 0 && endT < 0) { if (n > 8) n = 8; if (P->inc == 0) P->incAt = P->t + 1.6f; P->inc += n; if (P->inc > 12) P->inc = 12; } }
                else if (!strcmp(m.type, "ov")) oppOver = true;
                else if (!strcmp(m.type, "fn")) oppFinal = atoi(m.data);
                else if (!strcmp(m.type, "lv")) oppLeft = true;
            }
            quiet += 1.0f / 60;
            if (countdown > 0) { float cd = (float)(c->goAt - net_srv_ms()) / 1000.0f; countdown = cd > 8 ? 8 : cd < 0 ? 0 : cd; if (countdown <= 0) countdown = 0; }
            else if (endT < 0) clock = clockLen - (float)(net_srv_ms() - c->goAt) / 1000.0f;
        }
        bool live = endT < 0 && countdown <= 0;
        if (live) {
            if (in->held & K_LEFT) G.pointer -= 330 * (1.0f / 60); if (in->held & K_RIGHT) G.pointer += 330 * (1.0f / 60);
            G.pointer = clampf(G.pointer, 0, JW);
            if (in->touch_held && in->tx >= 10 - 6 && in->tx <= 10 + JW * JS + 6 && G.state != S_DECREE) { G.pointer = (in->tx - 10) / JS; touching = true; if (G.state == S_DECAY && in->touch_down) decay_at((in->tx - 10) / JS, (in->ty - 26) / JS); }
            if (in->touch_up && touching && G.state == S_PLAY) drop(); touching = in->touch_held;
            if (in->down & K_A && G.state == S_PLAY) drop();
            if (G.state == S_PLAY && ((in->down & (K_X | K_Y)) || ui_hit(178, 118, 136, 52))) use_ability();
            if (G.state == S_DECAY && (in->down & K_B)) G.state = S_PLAY;
            if (G.state == S_DECAY && (in->down & K_A)) { Orb *best = NULL; for (int i = 0; i < MAXO; i++) { Orb *o = &G.o[i]; if (o->live && fabsf(o->x - G.pointer) < o->r && (!best || o->tier > best->tier)) best = o; } if (best) decay_at(best->x, best->y); }
            if (G.state == S_DECREE) {
                if (in->down & K_UP) g_dsel = (g_dsel + 4) % 5; if (in->down & K_DOWN) g_dsel = (g_dsel + 1) % 5;
                int pick = -1; if (in->down & K_A) pick = g_dsel;
                for (int i = 0; i < 5; i++) if (ui_hit(16, 44 + i * 34, 148, 30)) pick = i;
                if (in->down & K_B) { G.state = S_PLAY; } else if (pick >= 0) { G.held = pick + 1; G.meter = 0; G.state = S_PLAY; plat_sfx("choice"); }
            }
        }
        if (live || endT >= 0) {   /* the world keeps turning (also during the result banner) */
            G.accum += 1.0f / 60; int guard = 0; while (G.accum >= 1.0f / 60 && guard++ < 3) { G.accum -= 1.0f / 60; step(1.0f / 60); }
            if (onl) mirror_step(O, 1.0f / 60);
            else if (vs) { gp = O; if (live) cpu_ai(1.0f / 60); O->accum += 1.0f / 60; guard = 0; while (O->accum >= 1.0f / 60 && guard++ < 3) { O->accum -= 1.0f / 60; step(1.0f / 60); } gp = P; }
            if (live && vs && !onl) { clock -= 1.0f / 60; }
        } else if (countdown > 0) {
            if (!onl) countdown -= 1.0f / 60; int cd = (int)ceilf(countdown); if (cd < lastcd && cd >= 1) plat_sfx("click"); if (cd < lastcd) lastcd = cd; if (countdown <= 0) plat_sfx("chapter");
        }
        P->bounce = fmaxf(0, P->bounce - 0.03f); O->bounce = fmaxf(0, O->bounce - 0.03f);
        if (live) {   /* end conditions */
            if (onl) {
                if (P->state == S_OVER) { endKind = 2; net_send(c->peer, "ov", ""); }
                else if (oppOver) endKind = 1;
                else if (oppLeft) { endKind = 1; R.why = 1; }
                else if (quiet > 10) { endKind = 4; R.why = 2; }
                else if (clock <= 0) {
                    if (!finSent) { finSent = true; char b[16]; snprintf(b, 16, "%d", P->score); net_send(c->peer, "fn", b); }
                    finWait += 1.0f / 60; int os = oppFinal >= 0 ? oppFinal : O->score;
                    if (oppFinal >= 0 || finWait > 5) { endKind = (P->score > os || (P->score == os && c->host)) ? 1 : 2; R.timeup = true; R.oscore = os; }
                }
            } else if (P->state == S_OVER) { endKind = 2; } else if (vs && O->state == S_OVER) { endKind = 1; } else if (vs && clock <= 0) { endKind = P->score >= O->score ? 1 : 2; R.timeup = true; }
            if (endKind) { endT = 0; plat_sfx(endKind == 1 ? "bloom" : "over"); if (endKind == 1 && !vs) endKind = 3; }
            if (!vs && endKind == 2) endKind = 3;
            if (onl && !endKind && clock <= 0 && finSent) { /* waiting for their final score */ }
        }
        if (endT >= 0) { endT += 1.0f / 60; if (endT > 2.6f || (endT > 1.0f && ((in->down & K_A) || in->touch_down))) break; }
        if (live && ((in->down & K_START) || ui_hit(178, 178, 64, 26))) {
            const char *it[3] = { "Resume", vs ? "Restart match" : "New game", "Quit to menu" }; if (onl) { it[1] = "Forfeit match"; } int p = onl ? ui_menu("Menu (the match goes on!)", NULL, it, NULL, 2, 0) : ui_menu("Paused", NULL, it, NULL, 3, 0); if (g_quit) { R.result = R_QUIT; goto out; }
            if (onl) { if (p == 1) { R.result = R_QUIT; goto out; } } else if (p == 1) { R.result = R_RESTART; return R; } else if (p == 2) { R.result = R_QUIT; goto out; }
        }
        if (onl && live && ++snapT >= 6) { snapT = 0; char b[2200]; snap_encode(P, b, sizeof b); net_send(c->peer, "sn", b); }
        int secs = (int)ceilf(clock);
        plat_target(0); if (vs) { gp = O; draw_top_vs(P->score, secs, c->diff); gp = P; } else draw_top_solo();
        plat_target(1); ui_bg_bottom(P->t); JX = 10; JY = 26; draw_jar(); draw_panel(vs, secs);
        if (G.state == S_DECAY) { plat_rect(10, 26 + JH * JS - 18, JW * JS, 16, RGBA(20, 8, 30, 190)); plat_text(10 + JW * JS / 2, 26 + JH * JS - 17, 12, RGB(255, 255, 255), T_CENTER, G.snipe ? "Tap an orb to take the shot" : G.link ? "Tap an orb to link it with its twin" : "Tap an orb to crumble it"); }
        if (G.state == S_DECREE) {
            plat_rrect(8, 26, JW * JS + 4, JH * JS, 8, RGBA(30, 10, 44, 225)); plat_text(86, 30, 14, RGB(255, 225, 238), T_CENTER, "Decree: pick your next piece");
            for (int i = 0; i < 5; i++) { float y = 44 + i * 34; bool f = i == g_dsel; plat_rrect(16, y, 148, 30, 9, f ? RGB(255, 240, 246) : RGBA(255, 255, 255, 40)); draw_orb(36, y + 15, 12, i + 1, 0, 0); plat_text(56, y + 6, 15, f ? RGB(92, 44, 78) : RGB(255, 238, 246), 0, TIERS[i].name); }
        }
        /* overlays: countdown / end banner (both screens) */
        if (countdown > 0) {
            int cd = (int)ceilf(countdown); float k = 1 - (countdown - floorf(countdown)); char t[8]; snprintf(t, 8, "%d", cd > 3 ? 3 : cd);
            plat_target(0); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 90)); big_text(200, 120, 96, RGB(255, 236, 160), t, k);
            plat_target(1); plat_rect(0, 0, 320, 240, RGBA(20, 8, 30, 110)); big_text(160, 120, 80, RGB(255, 236, 160), t, k); plat_text(160, 180, 14, RGB(255, 225, 238), T_CENTER, vs ? "Get ready!" : "");
        } else if (live && P->t < countdown + 99 && vs && clock > MATCH_SECS - 0.8f) { plat_target(0); big_text(200, 120, 70, RGB(255, 255, 255), "DROP!", 0.5f); }
        if (endT >= 0) {
            const char *msg = endKind == 4 ? "CONNECTION LOST" : R.why == 1 ? "OPPONENT LEFT - YOU WIN" : endKind == 1 ? (R.timeup ? "TIME UP - YOU WIN!" : "YOU WIN!") : endKind == 2 ? (R.timeup ? "TIME UP" : "K.O.") : "JAR FULL"; uint32_t col = endKind == 1 ? RGB(255, 236, 160) : RGB(255, 150, 160);
            float k = fminf(1, endT * 3); plat_target(0); plat_rect(0, 90, 400, 60, RGBA(20, 8, 30, (int)(170 * k))); big_text(200, 120, 38, col, msg, k);
            plat_target(1); plat_rect(0, 90, 320, 60, RGBA(20, 8, 30, (int)(170 * k))); big_text(160, 120, 30, col, msg, k);
        }
    }
    if (g_quit) { R.result = R_QUIT; goto out; }
    R.result = endKind == 1 ? R_WIN : endKind == 2 ? R_LOSE : R_OVER;
    if (onl && R.timeup) R.oscore = R.oscore;
out:
    if (onl && R.result == R_QUIT) net_send(c->peer, "lv", "");
    R.pscore = P->score; if (!(onl && R.timeup)) R.oscore = vs ? O->score : 0; R.maxTier = P->maxTier; R.bestCombo = P->bestCombo; R.merges = P->merges; R.sent = P->sent; R.secs = (int)(MATCH_SECS - clock);
    gp = P; g_online = false;
    if (R.result != R_QUIT && (P->score > 0 || P->merges)) {
        ST.games++; ST.merges += P->merges; ST.sent += P->sent; if (P->score > ST.best) ST.best = P->score; if (P->maxTier > ST.maxTier) ST.maxTier = P->maxTier; if (P->bestCombo > ST.bestCombo) ST.bestCombo = P->bestCombo;
        if (P->score > ST.perBest[c->pch]) ST.perBest[c->pch] = P->score; ST.last = c->pch;
        if (vs && !onl) { if (R.result == R_WIN) ST.wins++; else if (R.result == R_LOSE) ST.losses++; }
        stats_save();
    }
    return R;
}
MatchResult bd_match(const MatchCfg *c) { for (;;) { MatchResult r = play_once(c); if (r.result != R_RESTART) return r; } }
