/* bd_main.c — Blossom Drop (standalone): title screen, Story mode (a ladder of CPU rivals), Versus, Endless, character
 * select / collection, records, options and how-to-play. The jar engine and the match screen live in bd_game.c. */
#include "bd.h"
#include "bd_net.h"
#include "bd_ach.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __3DS__
unsigned int __stacksize__ = 0x40000;
#endif
void bd_music(const char *mood) { plat_music(mood); }

/* ---- settings (bd_cfg.txt: "music sfx") */
void cfg_load(void) {
    char *d; size_t n; cfg.music = 7; cfg.sfx = 8;
    if (plat_store_read("bd_cfg.txt", &d, &n)) { int a, b; if (sscanf(d, "%d %d", &a, &b) == 2) { cfg.music = a < 0 ? 0 : a > 10 ? 10 : a; cfg.sfx = b < 0 ? 0 : b > 10 ? 10 : b; } free(d); }
}
void cfg_save(void) { char b[32]; int n = snprintf(b, 32, "%d %d\n", cfg.music, cfg.sfx); plat_store_write("bd_cfg.txt", b, n); }

/* ---- shared look */
static float fadeA = 1;
static void fade_in(void) { fadeA = 1; }
static void fade_draw(void) { if (fadeA <= 0) return; uint32_t c = RGBA(24, 8, 36, (int)(fadeA * 255)); plat_target(0); plat_rect(0, 0, 400, 240, c); plat_target(1); plat_rect(0, 0, 320, 240, c); fadeA -= 0.07f; }
static float ease_back(float t) { if (t >= 1) return 1; float c1 = 1.70158f, c3 = c1 + 1; t -= 1; return 1 + c3 * t * t * t + c1 * t * t; }
static float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static const Ch *chr(int i) { return &CH[i]; }
static void thumb(int ch, float x, float y, float s, bool locked) {   /* a chibi head, s px square */
    char nm[40]; snprintf(nm, 40, "chs_%s", CH[ch].id); Img *im = img_get(nm);
    if (im) plat_img_draw(im, x, y, s / 56.0f, s / 56.0f, 0, locked ? RGB(60, 60, 70) : RGB(255, 255, 255));
}
static void backdrop_top(float t) {
    plat_rect_grad(0, 0, 400, 240, RGB(255, 233, 150), RGB(255, 176, 130));
    for (int i = 0; i < 14; i++) { float a = t * 0.12f + i * 0.4488f; plat_line(200, 120, 200 + cosf(a) * 440, 120 + sinf(a) * 440, 28, RGBA(255, 255, 255, 40)); }
    plat_circle(200, 120, 150, RGBA(255, 255, 255, 38));
    for (int i = 0; i < 12; i++) { float x = fmodf(i * 67 + t * (8 + i % 4 * 3), 440) - 20, y = 20 + i * 19 + sinf(t * 0.7f + i) * 8; plat_circle(x, y, 5 + i % 4 * 3, RGBA(255, 255, 255, 36)); }
    for (int i = 0; i < 16; i++) { float sp = 14 + (i % 4) * 6, x = fmodf(i * 53 + t * sp * 0.6f + sinf(t + i) * 22, 440) - 20, y = fmodf(i * 41 + t * sp, 270) - 15; ui_petal(x, y, 4 + i % 3, t * 1.1f + i, RGBA(255, 160, 190, 225)); }
}
static void panel_title(float x, float y, float w, const char *s) { ui_card(x, y, w, 22, 11, RGBA(255, 120, 165, 230)); plat_text(x + w / 2, y + 3, 15, RGB(255, 255, 255), T_CENTER | T_SHADOW, s); }
static void stars(float x, float y, int n, int of) { for (int i = 0; i < of; i++) ui_petal(x + i * 15, y, 6, 0.3f, i < n ? RGB(255, 143, 180) : RGBA(255, 255, 255, 60)); }

/* a generic "pictures on top + big buttons below" screen. returns the chosen index (B = -1) */
typedef void (*TopFn)(void *);
static int btn_menu(const char *head, const char **lab, int n, TopFn top, void *ud, int sel) {
    fade_in(); float t0 = ui_time;
    while (ui_frame()) {
        const Input *in = plat_input();
        if (in->down & K_UP) sel = (sel + n - 1) % n; if (in->down & K_DOWN) sel = (sel + 1) % n;
        if (in->down & K_A) { plat_sfx("choice"); return sel; } if (in->down & K_B) return -1;
        float bh = n > 4 ? 30 : 38, y0 = 50 + (n > 4 ? 0 : 6);
        for (int i = 0; i < n; i++) if (ui_hit(24, (int)(y0 + i * (bh + 6)), 272, (int)bh)) { plat_sfx("choice"); return i; }
        plat_target(0); top(ud);
        plat_target(1); ui_bg_bottom(ui_time);
        panel_title(60, 12, 200, head);
        for (int i = 0; i < n; i++) {
            float y = y0 + i * (bh + 6), pop = sinf((ui_time - t0) * 14 - i) * 0; bool f = i == sel; (void)pop;
            if (f) { plat_rrect(23, y - 1, 274, bh + 2, 10, RGB(255, 143, 180)); plat_rrect(24, y, 272, bh, 9, RGB(255, 240, 246)); ui_petal(40 + sinf(ui_time * 5) * 1.5f, y + bh / 2, 7, ui_time * 1.5f, RGB(255, 143, 180)); }
            else ui_card(24, y, 272, bh, 9, RGBA(255, 255, 255, 34));
            plat_text(160, y + (bh - 18) / 2 - 1, 18, f ? RGB(92, 44, 78) : RGB(255, 238, 246), T_CENTER, lab[i]);
        }
        fade_draw();
    }
    return -1;
}

/* ============================================================== character select / collection */
static int char_select(const char *title, bool any, bool view_only) {
    int sel = ST.last < NCH ? ST.last : 0; float shake = 0; fade_in(); char nm[48];
    while (ui_frame()) {
        const Input *in = plat_input(); int pick = -1;
        if ((in->down & K_LEFT) && sel % 4 > 0) sel--; if ((in->down & K_RIGHT) && sel % 4 < 3 && sel + 1 < NCH) sel++;
        if ((in->down & K_UP) && sel >= 4) sel -= 4; if ((in->down & K_DOWN) && sel + 4 < NCH) sel += 4; else if ((in->down & K_DOWN) && sel + 4 >= NCH && sel / 4 < (NCH - 1) / 4) sel = NCH - 1;
        if (in->down & K_B) return -1;
        if (in->down & K_A) pick = sel;
        for (int i = 0; i < NCH; i++) { float x = 10 + (i % 4) * 76, y = 34 + (i / 4) * 50; if (ui_hit((int)x, (int)y, 72, 46)) { if (sel == i) pick = i; sel = i; plat_sfx("click"); } }
        if (in->touch_up && in->ty < 28 && in->tx > 266) return -1;
        if (!view_only && ui_hit(212, 5, 50, 22)) pick = sel;
        if (pick >= 0 && !view_only) { if (any || unlocked(pick)) { plat_sfx("choice"); return pick; } plat_sfx("alert"); shake = 0.4f; }
        shake = fmaxf(0, shake - 1.0f / 60);
        const Ch *h = chr(sel); bool lk = !any && !unlocked(sel);
        plat_target(0); snprintf(nm, 48, "bg_%s", h->bg); Img *bg = img_get(nm); if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, lk ? RGB(120, 120, 130) : RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 120)); ui_fade_edges();
        { char pn[40]; snprintf(pn, 40, "chb_%s", h->id); Img *im = img_get(pn); float bob = sinf(ui_time * 2.2f) * 2; if (im) { plat_img_draw(im, 20 + (lk ? sinf(ui_time * 60) * shake * 12 : 0), 32 + bob, 160 / 192.0f, 160 / 192.0f, 0, lk ? RGB(30, 30, 40) : RGB(255, 255, 255)); } }
        ui_card(196, 14, 192, 44, 12, RGBA(20, 8, 30, 185)); plat_text(206, 16, 20, lk ? RGB(190, 190, 205) : h->color, T_SHADOW, (lk && !h->plat) ? "???" : h->name);
        if (!lk) plat_text(206, 40, 11, RGB(255, 225, 238), 0, h->tag); else plat_text(206, 40, 11, RGB(255, 200, 200), 0, "Locked");
        ui_card(196, 64, 192, 112, 12, RGBA(20, 8, 30, 185));
        if (lk) { plat_text(206, 68, 14, RGB(255, 210, 225), 0, h->plat ? "Platform exclusive" : "How to unlock"); ui_text_box(206, 88, 172, 14, RGB(255, 245, 250), h->need_txt, 4); }
        else { plat_text(206, 68, 15, RGB(255, 210, 225), 0, h->ab_name); ui_text_box(206, 88, 172, 12, RGB(255, 245, 250), h->ab_desc, 5); }
        ui_card(196, 182, 192, 46, 12, RGBA(20, 8, 30, 185)); snprintf(nm, 48, "Best score   %d", ST.perBest[sel]); plat_text(206, 188, 14, RGB(255, 255, 255), 0, nm);
        snprintf(nm, 48, "%d / %d unlocked", ({ int c = 0; for (int i = 0; i < NCH; i++) c += unlocked(i); c; }), available_count()); plat_text(206, 208, 12, RGB(255, 210, 225), 0, nm);
        plat_target(1); ui_bg_bottom(ui_time);
        plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, title);
        plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        if (!view_only) { plat_rrect(212, 5, 50, 21, 10, RGB(255, 143, 180)); plat_text(237, 8, 14, RGB(255, 255, 255), T_CENTER, "OK"); }
        for (int i = 0; i < NCH; i++) {
            float x = 10 + (i % 4) * 76, y = 34 + (i / 4) * 50; bool f = i == sel, u = any || unlocked(i);
            if (f) { plat_rrect(x - 2, y - 2, 76, 50, 10, RGB(255, 143, 180)); plat_rrect(x, y, 72, 46, 9, RGB(255, 240, 246)); } else ui_card(x, y, 72, 46, 9, RGBA(255, 255, 255, 36));
            thumb(i, x + 12, y + 1 + (f ? sinf(ui_time * 6) * 1.2f : 0), 44, !u);
            if (!u) { plat_rrect(x + 28, y + 26, 16, 14, 3, RGB(255, 214, 120)); plat_ring(x + 36, y + 26, 5, 2, RGB(255, 214, 120)); plat_rect(x + 35, y + 31, 2, 4, RGB(120, 80, 20)); }
        }
        fade_draw();
    }
    return -1;
}

/* ============================================================== match flow */
static int stage_opp(int stage, int pch) {
    static const int O[NSTAGE] = { 1, 2, 3, 4, 5, 6, 8, 13 }; static const int FB[3] = { 0, 7, 9 };
    int o = O[stage - 1]; if (o == pch) for (int i = 0; i < 3; i++) if (FB[i] != pch && FB[i] != O[stage - 1]) { o = FB[i]; break; } return o;
}
typedef struct { const MatchCfg *c; const char *label; float t; } IntroCtx;
static void vs_intro(const MatchCfg *c, const char *label) {
    float t = 0; fade_in(); plat_sfx("gong"); bd_music(NULL);
    while (ui_frame()) {
        const Input *in = plat_input(); t += 1.0f / 60; if (t > 3.0f || (t > 0.8f && ((in->down & K_A) || in->touch_down))) break;
        const Ch *a = chr(c->pch), *b = chr(c->och); char nm[48]; snprintf(nm, 48, "bg_%s", b->bg); Img *bg = img_get(nm);
        plat_target(0); if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 130));
        float k = ease_back(clampf_(t * 1.6f, 0, 1));
        plat_line(-20, 200, 420, 40, 70, RGBA(255, 143, 180, 90)); plat_line(-20, 240, 420, 80, 30, RGBA(255, 255, 255, 50));
        { char pn[40]; snprintf(pn, 40, "chb_%s", a->id); Img *im = img_get(pn); if (im) plat_img_draw(im, -170 + 190 * k, 66, 160 / 192.0f, 160 / 192.0f, 0, RGB(255, 255, 255)); snprintf(pn, 40, "chb_%s", b->id); im = img_get(pn); if (im) plat_img_draw(im, 570 - 330 * k, 20, 160 / 192.0f, 160 / 192.0f, 0, RGB(255, 255, 255)); }
        { float s = 40 + 26 * sinf(clampf_(t * 3, 0, 3.14f)); plat_text(202, 100 - s / 2 + 2, s, RGBA(60, 10, 60, 180), T_CENTER, "VS"); plat_text(200, 98 - s / 2, s, RGB(255, 236, 160), T_CENTER, "VS"); }
        ui_card(10, 196, 180, 34, 12, RGBA(20, 8, 30, 190)); plat_text(100, 202, 18, a->color, T_CENTER | T_SHADOW, a->name);
        ui_card(210, 196, 180, 34, 12, RGBA(20, 8, 30, 190)); plat_text(300, 202, 18, b->color, T_CENTER | T_SHADOW, b->name);
        plat_target(1); ui_bg_bottom(ui_time);
        panel_title(60, 24, 200, label); snprintf(nm, 48, "CPU level %d", c->diff); plat_text(160, 62, 16, RGB(255, 225, 238), T_CENTER, nm); stars(124, 92, (c->diff + 1) / 2, 5);
        ui_card(20, 116, 280, 60, 14, RGB(255, 250, 252)); ui_text_box(30, 124, 260, 15, RGB(80, 40, 64), b->start, 2); plat_text(290, 160, 11, b->color, T_RIGHT, b->name);
        plat_text(160, 200, 12, RGBA(255, 255, 255, 140), T_CENTER, "A / touch: skip");
        fade_draw();
    }
}
typedef struct { const MatchCfg *c; MatchResult r; bool timeup; float t; int unlockedNow; } ResCtx;
static void res_top(void *u) {
    ResCtx *x = u; x->t += 1.0f / 60; bool win = x->r.result == R_WIN, solo = x->c->mode == M_ENDLESS; const Ch *h = chr(x->c->pch); char nm[64], pn[40];
    snprintf(nm, 64, "bg_%s", h->bg); Img *bg = img_get(nm); if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 140));
    if (win || solo) for (int i = 0; i < 18; i++) { float xx = fmodf(i * 61 + x->t * 20, 420) - 10, yy = fmodf(i * 37 + x->t * (30 + i % 5 * 8), 260) - 10; ui_petal(xx, yy, 5, x->t * 2 + i, RGBA(255, 190, 210, 220)); }
    snprintf(pn, 40, "chb_%s", h->id); Img *im = img_get(pn); float k = ease_back(clampf_(x->t * 2, 0, 1));
    if (im) plat_img_draw(im, 14, 70 + (win ? -fabsf(sinf(x->t * 5)) * 10 : 6), 150 / 192.0f * k, 150 / 192.0f * k, win ? 0 : 0.12f, win || solo ? RGB(255, 255, 255) : RGB(190, 190, 205));
    const char *head = solo ? "Jar full!" : win ? (x->r.timeup ? "Time up - you win!" : "You win!") : (x->r.timeup ? "Time up" : "Defeated");
    plat_text(204, 14, 32, win || solo ? RGB(255, 236, 160) : RGB(255, 160, 170), T_CENTER | T_SHADOW, head);
    ui_card(176, 60, 208, 128, 14, RGBA(20, 8, 30, 190)); float y = 68;
    snprintf(nm, 64, "Score  %d", x->r.pscore); plat_text(188, y, 18, RGB(255, 255, 255), T_SHADOW, nm); y += 24;
    if (!solo) { snprintf(nm, 64, "%s  %d", chr(x->c->och)->name, x->r.oscore); plat_text(188, y, 14, chr(x->c->och)->color, T_SHADOW, nm); y += 20; }
    snprintf(nm, 64, "Biggest orb  %s", x->r.maxTier ? TIERS[x->r.maxTier - 1].name : "-"); plat_text(188, y, 13, RGB(255, 225, 238), 0, nm); y += 18;
    snprintf(nm, 64, "Best combo  x%d      Merges  %d", x->r.bestCombo, x->r.merges); plat_text(188, y, 12, RGB(255, 225, 238), 0, nm); y += 17;
    if (!solo) { snprintf(nm, 64, "Stones sent  %d", x->r.sent); plat_text(188, y, 12, RGB(255, 225, 238), 0, nm); y += 17; }
    if (x->r.pscore >= ST.best && x->r.pscore > 0) plat_text(188, y + 2, 13, RGB(255, 236, 160), 0, "New best score!");
    ui_fade_edges();
}
static void unlock_top(void *u) {
    int c = *(int *)u; const Ch *h = chr(c); char nm[64]; static float t; t += 1.0f / 60; snprintf(nm, 64, "bg_%s", h->bg); Img *bg = img_get(nm); if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 150));
    for (int i = 0; i < 12; i++) { float a = t * 0.5f + i * 0.5236f; plat_line(120, 124, 120 + cosf(a) * 260, 124 + sinf(a) * 260, 14, RGBA(255, 236, 160, 40)); }
    snprintf(nm, 64, "chb_%s", h->id); Img *im = img_get(nm); float k = ease_back(clampf_(t * 1.5f, 0, 1)); if (im) plat_img_draw(im, 120 - 90 * k, 124 - 90 * k + sinf(t * 3) * 3, 180 / 192.0f * k, 180 / 192.0f * k, 0, RGB(255, 255, 255));
    plat_text(268, 18, 20, RGB(255, 236, 160), T_CENTER | T_SHADOW, "NEW CHARACTER!"); plat_text(268, 50, 26, h->color, T_CENTER | T_SHADOW, h->name);
    ui_card(204, 92, 190, 120, 12, RGBA(20, 8, 30, 190)); plat_text(214, 98, 15, RGB(255, 210, 225), 0, h->ab_name); ui_text_box(214, 118, 170, 12, RGB(255, 245, 250), h->ab_desc, 6);
}
static void check_unlocks(unsigned before) {
    for (int i = 0; i < NCH; i++) if (unlocked(i) && !(before & (1u << i))) { const char *l[1] = { "Awesome!" }; plat_sfx("bloom"); btn_menu("Unlocked!", l, 1, unlock_top, &i, 0); }
}
/* the badge picture of achievement i (64px cell of the ach_icons atlas) drawn size px wide, centred on cx,cy */
static void ach_pic(int i, float cx, float cy, float size, bool locked) {
    Img *a = img_get("ach_icons");
    if (!a) { plat_circle(cx, cy, size / 2, locked ? RGBA(255, 255, 255, 50) : RGB(255, 214, 120)); return; }
    plat_img_draw_part(a, (i % 8) * 64, (i / 8) * 64, 64, 64, cx - size / 2, cy - size / 2, size, size, locked ? RGBA(120, 108, 140, 255) : RGB(255, 255, 255));
}
static void ach_top(void *u) {
    int i = *(int *)u; static float t; t += 1.0f / 60; backdrop_top(ui_time);
    for (int k = 0; k < 12; k++) { float a = t * 0.6f + k * 0.5236f; plat_line(200, 110, 200 + cosf(a) * 260, 110 + sinf(a) * 260, 12, RGBA(255, 236, 160, 36)); }
    ui_card(40, 50, 320, 130, 18, RGBA(20, 8, 30, 205)); plat_text(200, 60, 16, RGB(255, 236, 160), T_CENTER | T_SHADOW, "ACHIEVEMENT UNLOCKED");
    ach_pic(i, 200, 110, 56, false);
    plat_text(200, 142, 20, RGB(255, 245, 250), T_CENTER | T_SHADOW, ACH[i].name); char b[96]; snprintf(b, 96, "%s  (+%d)", ACH[i].desc, ACH[i].pts); plat_text(200, 164, 11, RGB(255, 210, 225), T_CENTER, b);
}
static void show_achievements(void) {   /* popups for anything newly earned */
    int i; while ((i = ach_pop_new()) >= 0) { const char *l[1] = { "Nice!" }; plat_sfx("bloom"); btn_menu("Achievement!", l, 1, ach_top, &i, 0); }
}
static unsigned unlock_mask(void) { unsigned m = 0; for (int i = 0; i < NCH; i++) if (unlocked(i)) m |= 1u << i; return m; }
static void ending_top(void *u) {
    static float t; t += 1.0f / 60; (void)u; plat_rect_grad(0, 0, 400, 240, RGB(255, 226, 236), RGB(255, 170, 200));
    for (int i = 0; i < 14; i++) { float a = t * 0.1f + i * 0.449f; plat_line(200, 120, 200 + cosf(a) * 440, 120 + sinf(a) * 440, 26, RGBA(255, 255, 255, 40)); }
    for (int i = 0; i < 30; i++) { float xx = fmodf(i * 47 + t * 24, 430) - 15, yy = fmodf(i * 31 + t * (36 + i % 6 * 8), 270) - 15; ui_petal(xx, yy, 5 + i % 3, t * 2 + i, RGBA(255, 150, 185, 235)); }
    Img *lg = img_get("bd_logo"); if (lg) plat_img_draw(lg, 84, 4, 1, 1, 0, RGB(255, 255, 255));
}
static void story_ending(int pch) {
    const char *l[1] = { "Back to the title" }; (void)pch; plat_sfx("bloom"); bd_music("hope");
    ST.storyDone++; stats_save(); ach_check(NULL, NULL); btn_menu("Story complete!", l, 1, ending_top, NULL, 0); show_achievements();
}

static void rep_top(void *u) { (void)u; backdrop_top(ui_time); Img *lg = img_get("bd_logo"); if (lg) plat_img_draw(lg, 84, 4, 1, 1, 0, RGB(255, 255, 255)); }
enum { SR_NEXT, SR_RETRY, SR_MAP, SR_TITLE };
/* runs one match + result screen. returns the player's choice: 0 = primary (next/again), 1 = secondary, -1 = quit */
static int play_and_result(const MatchCfg *c, const char *label, MatchResult *out, const char *l0, const char *l1, const char *l2) {
    unsigned before = unlock_mask(); if (c->mode != M_ENDLESS) vs_intro(c, label);
    MatchResult r = bd_match(c); *out = r; if (r.result == R_QUIT) return -1;
    if (c->mode == M_STORY && r.result == R_WIN && c->stage > ST.cleared) { ST.cleared = c->stage; stats_save(); }
    bd_music(r.result == R_WIN ? "hope" : "sorrow");
    ach_check(c, &r); check_unlocks(before); show_achievements();
    ResCtx x = { c, r, r.timeup, 0, 0 };
    if (c->mode == M_STORY) {   /* returns SR_NEXT / SR_RETRY / SR_MAP / SR_TITLE */
        bool win = r.result == R_WIN; const char *wl[3] = { c->stage >= NSTAGE ? "Finish story" : "Next stage", "Retry stage", "Stage map" }, *ll[3] = { "Retry stage", "Stage map", "Back to title" };
        int p = btn_menu(win ? "Victory" : "Try again", win ? wl : ll, 3, res_top, &x, 0); if (p < 0) return SR_MAP;
        return win ? (p == 0 ? SR_NEXT : p == 1 ? SR_RETRY : SR_MAP) : (p == 0 ? SR_RETRY : p == 1 ? SR_MAP : SR_TITLE);
    }
    const char *lab[3] = { l0, l1, l2 }; int n = l2 ? 3 : 2; if (!l1) n = 1;
    int p = btn_menu(r.result == R_WIN ? "Victory" : r.result == R_LOSE ? "Try again" : "Results", lab, n, res_top, &x, 0);
    return p < 0 ? n - 1 : p;
}
static void flow_endless(void) {
    for (;;) {
        int p = char_select("Choose your player", false, false); if (p < 0 || g_quit) return;
        for (;;) { MatchCfg c = { M_ENDLESS, p, 0, 0, 0 }; MatchResult r; int a = play_and_result(&c, "", &r, "Play again", "Change character", "Back to title"); if (g_quit || a < 0 || a == 2) return; if (a == 1) break; }
    }
}
static void flow_versus(void) {
    for (;;) {
        int p = char_select("Choose your player", false, false); if (p < 0 || g_quit) return;
        int o = char_select("Choose your rival", true, false); if (o < 0 || g_quit) continue;
        const char *dl[4] = { "Easy  (Lv 2)", "Normal  (Lv 5)", "Hard  (Lv 7)", "Insane  (Lv 10)" }; static const int D[4] = { 2, 5, 7, 10 };
        int d = btn_menu("Difficulty", dl, 4, rep_top, NULL, 1); if (d < 0 || g_quit) continue;
        for (;;) { MatchCfg c = { M_VERSUS, p, o, D[d], 0 }; MatchResult r; int a = play_and_result(&c, "Versus", &r, "Rematch", "Change setup", "Back to title"); if (g_quit || a < 0 || a == 2) return; if (a == 1) break; }
    }
}

/* ---- story */
typedef struct { int pch, sel; } MapCtx;
static void map_top(void *u) {
    MapCtx *m = u; int stage = m->sel, o = stage_opp(stage, m->pch); const Ch *h = chr(o); char nm[64]; snprintf(nm, 64, "bg_%s", h->bg); Img *bg = img_get(nm);
    if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(20, 8, 30, 125)); ui_fade_edges();
    snprintf(nm, 64, "chb_%s", h->id); Img *im = img_get(nm); if (im) { plat_img_draw(im, 18, 40 + sinf(ui_time * 2.2f) * 2, 164 / 192.0f, 164 / 192.0f, 0, RGB(255, 255, 255)); }
    ui_card(196, 14, 192, 40, 12, RGBA(255, 120, 165, 230)); snprintf(nm, 64, "STAGE %d", stage); plat_text(292, 20, 22, RGB(255, 255, 255), T_CENTER | T_SHADOW, nm);
    ui_card(196, 62, 192, 166, 12, RGBA(20, 8, 30, 190)); plat_text(206, 66, 20, h->color, T_SHADOW, h->name); plat_text(206, 90, 11, RGB(255, 225, 238), 0, h->tag);
    plat_text(206, 110, 12, RGB(255, 210, 225), 0, "Skill"); stars(262, 117, (diff_for_stage(stage) + 1) / 2, 5);
    plat_text(206, 130, 13, RGB(255, 210, 225), 0, h->ab_name); ui_text_box(206, 148, 172, 11, RGB(255, 245, 250), h->ab_desc, 5);
}
static int story_select(int pch) {
    int sel = ST.cleared + 1 > NSTAGE ? NSTAGE : ST.cleared + 1; MapCtx m = { pch, sel }; fade_in();
    static const float PX[NSTAGE] = { 40, 120, 200, 280, 280, 200, 120, 40 }, PY[NSTAGE] = { 84, 84, 84, 84, 160, 160, 160, 160 };
    while (ui_frame()) {
        const Input *in = plat_input(); bool avail;
        if (in->down & (K_LEFT | K_UP)) sel = sel > 1 ? sel - 1 : sel; if (in->down & (K_RIGHT | K_DOWN)) sel = sel < NSTAGE ? sel + 1 : sel; if (in->down & K_B) return 0;
        int go = 0; if (in->down & K_A) go = sel;
        for (int i = 0; i < NSTAGE; i++) if (ui_hit((int)PX[i] - 26, (int)PY[i] - 26, 52, 52)) { if (sel == i + 1) go = sel; sel = i + 1; plat_sfx("click"); }
        if (ui_hit(106, 200, 108, 30)) go = sel;
        if (in->touch_up && in->ty < 28 && in->tx > 266) return 0;
        avail = sel <= ST.cleared + 1; if (go) { if (avail) { plat_sfx("choice"); return go; } plat_sfx("alert"); }
        m.sel = sel; plat_target(0); map_top(&m);
        plat_target(1); ui_bg_bottom(ui_time);
        plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, "Story Mode"); plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        for (int i = 0; i + 1 < NSTAGE; i++) plat_line(PX[i], PY[i], PX[i + 1], PY[i + 1], 5, i < ST.cleared ? RGB(255, 143, 180) : RGBA(255, 255, 255, 50));
        for (int i = 0; i < NSTAGE; i++) {
            int st = i + 1; bool done = st <= ST.cleared, cur = st == ST.cleared + 1, f = st == sel; float x = PX[i], y = PY[i], r = 24 + (f ? 2 + sinf(ui_time * 6) : 0);
            plat_circle(x, y + 2, r + 3, RGBA(0, 0, 0, 70)); plat_circle(x, y, r + 3, done ? RGB(160, 220, 140) : cur ? RGB(255, 143, 180) : RGB(120, 100, 130)); plat_circle(x, y, r, RGB(255, 246, 250));
            thumb(stage_opp(st, pch), x - 20, y - 20, 40, st > ST.cleared + 1);
            if (cur) plat_ring(x, y, r + 6 + sinf(ui_time * 5) * 2, 2, RGBA(255, 143, 180, 200));
            char b[8]; snprintf(b, 8, "%d", st); plat_circle(x - 18, y - 18, 8, done ? RGB(120, 190, 100) : RGB(255, 120, 165)); plat_text(x - 18, y - 24, 12, RGB(255, 255, 255), T_CENTER, b);
            if (done) { plat_line(x + 6, y + 18, x + 11, y + 23, 3, RGB(255, 255, 255)); plat_line(x + 11, y + 23, x + 20, y + 11, 3, RGB(255, 255, 255)); }
            else if (st > ST.cleared + 1) { plat_rrect(x + 8, y + 10, 16, 13, 3, RGB(255, 214, 120)); plat_ring(x + 16, y + 10, 5, 2, RGB(255, 214, 120)); }
        }
        plat_text(160, 38, 12, RGB(255, 225, 238), T_CENTER, "Beat each rival in turn. Win to move on!");
        plat_rrect(106, 200, 108, 30, 11, avail ? RGB(255, 143, 180) : RGBA(255, 255, 255, 40)); plat_text(160, 205, 18, RGB(255, 255, 255), T_CENTER | T_SHADOW, avail ? "Fight!" : "Locked");
        fade_draw();
    }
    return 0;
}
static void flow_story(void) {
    for (;;) {
        int p = char_select("Choose your hero", false, false); if (p < 0 || g_quit) return;
        for (;;) {
            int st = story_select(p); if (st <= 0 || g_quit) break;
            while (st >= 1 && st <= NSTAGE) {
                MatchCfg c = { M_STORY, p, stage_opp(st, p), diff_for_stage(st), st }; MatchResult r; char lab[24]; snprintf(lab, 24, "Stage %d of %d", st, NSTAGE);
                int a = play_and_result(&c, lab, &r, NULL, NULL, NULL);
                if (g_quit) return;
                if (a < 0 || r.result == R_QUIT) break;                       /* quit from the pause menu -> stage map */
                if (a == SR_TITLE) return;
                if (a == SR_MAP) break;
                if (a == SR_NEXT) { if (st == NSTAGE) { story_ending(p); break; } st++; }
                /* SR_RETRY: same stage again */
            }
        }
    }
}

/* ============================================================== records / options / how to play */

static void achievements_screen(void) {
    int sel = 0, top = 0; fade_in();
    while (ui_frame()) {
        const Input *in = plat_input(); if ((in->down & K_B) || (in->touch_up && in->ty < 28 && in->tx > 266)) return;
        if (in->down & K_UP) sel = sel > 0 ? sel - 1 : NACH - 1; if (in->down & K_DOWN) sel = sel + 1 < NACH ? sel + 1 : 0;
        for (int i = 0; i < 6; i++) if (ui_hit(8, 34 + i * 33, 296, 30)) sel = top + i;
        if (ui_hit(300, 34, 20, 96) && top > 0) { top--; sel = top; } if (ui_hit(300, 134, 20, 96) && top + 6 < NACH) { top++; sel = top + 5; }
        if (sel < top) top = sel; if (sel > top + 5) top = sel - 5;
        char b[96]; int got = ach_count();
        plat_target(0); backdrop_top(ui_time); panel_title(90, 8, 220, "Achievements");
        ui_card(30, 40, 340, 62, 14, RGBA(255, 255, 255, 190)); snprintf(b, 96, "%d / %d unlocked", got, NACH); plat_text(46, 46, 20, RGB(92, 44, 78), 0, b);
        snprintf(b, 96, "%d / %d points", ach_points(), ach_total_points()); plat_text(354, 50, 14, RGB(150, 70, 110), T_RIGHT, b);
        plat_rrect(46, 78, 308, 12, 6, RGBA(150, 70, 110, 70)); if (got) plat_rrect(46, 78, 308.0f * got / NACH, 12, 6, RGB(255, 143, 180));
        ui_card(30, 112, 340, 112, 14, RGBA(20, 8, 30, 190)); bool h = ach_has(sel);
        ach_pic(sel, 66, 168, 58, !h);
        plat_text(104, 124, 20, h ? RGB(255, 236, 160) : RGB(220, 205, 230), T_SHADOW, ACH[sel].name); ui_text_box(104, 152, 256, 14, RGB(255, 235, 245), ACH[sel].desc, 3);
        snprintf(b, 96, "%d points  -  %s", ACH[sel].pts, h ? "earned" : "locked"); plat_text(104, 200, 13, h ? RGB(190, 255, 210) : RGB(255, 190, 200), 0, b);
        plat_target(1); ui_bg_bottom(ui_time); plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, "All achievements");
        plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        for (int i = 0; i < 6 && top + i < NACH; i++) {
            int k = top + i; float y = 34 + i * 33; bool e = ach_has(k), s = k == sel;
            if (s) plat_rrect(7, y - 1, 298, 32, 10, RGB(255, 143, 180)); ui_card(8, y, 296, 30, 9, e ? RGBA(255, 244, 214, 235) : RGBA(255, 255, 255, 34));
            ach_pic(k, 26, y + 15, 24, !e);
            plat_text(44, y + 7, 14, e ? RGB(92, 44, 78) : RGB(190, 175, 205), 0, e || s ? ACH[k].name : "? ? ?");
            snprintf(b, 96, "%d", ACH[k].pts); plat_text(296, y + 8, 13, e ? RGB(160, 90, 30) : RGB(170, 150, 180), T_RIGHT, b);
        }
        plat_text(310, 70, 14, RGB(255, 238, 246), T_CENTER, "^"); plat_text(310, 170, 14, RGB(255, 238, 246), T_CENTER, "v");
        fade_draw();
    }
}
static void records(void) {
    fade_in(); char b[64];
    while (ui_frame()) {
        const Input *in = plat_input(); if (in->down & K_B) return; if (in->touch_up && in->ty < 28 && in->tx > 266) return;
        if ((in->down & K_Y) || ui_hit(156, 4, 104, 24)) { achievements_screen(); fade_in(); continue; }
        plat_target(0); backdrop_top(ui_time); panel_title(100, 8, 200, "Records");
        static const char *lbl[8] = { "Games played", "Best score", "Biggest orb", "Best combo", "Story stages", "Versus wins", "Versus losses", "Stones sent" };
        int val[8] = { ST.games, ST.best, ST.maxTier, ST.bestCombo, ST.cleared, ST.wins, ST.losses, ST.sent };
        for (int i = 0; i < 8; i++) {
            float x = 14 + (i % 2) * 192, y = 40 + (i / 2) * 48; ui_card(x, y, 180, 42, 12, RGBA(255, 255, 255, 190)); plat_text(x + 10, y + 3, 11, RGB(150, 70, 110), 0, lbl[i]);
            if (i == 2) snprintf(b, 64, "%s", val[i] ? TIERS[val[i] - 1].name : "-"); else if (i == 4) snprintf(b, 64, "%d / %d", val[i], NSTAGE); else snprintf(b, 64, "%d", val[i]);
            plat_text(x + 10, y + 16, 22, RGB(92, 44, 78), 0, b);
        }
        plat_text(200, 232, 11, RGB(150, 70, 110), T_CENTER, ST.storyDone ? "Story cleared!" : "Clear all 8 story stages to finish the story");
        plat_target(1); ui_bg_bottom(ui_time); plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 15, RGB(255, 214, 228), T_SHADOW, "Best per character");
        plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        plat_rrect(156, 5, 104, 21, 10, RGB(255, 143, 180)); plat_text(208, 8, 13, RGB(255, 255, 255), T_CENTER, "Achievements");
        for (int i = 0; i < NCH; i++) {
            float x = 8 + (i / 7) * 156, y = 34 + (i % 7) * 29; bool u = unlocked(i); ui_card(x, y, 150, 26, 9, RGBA(255, 255, 255, 34));
            thumb(i, x + 2, y + 1, 24, !u); plat_text(x + 30, y + 5, 13, u ? RGB(255, 238, 246) : RGB(170, 150, 180), 0, u ? CH[i].name : "???");
            snprintf(b, 64, "%d", ST.perBest[i]); if (u) plat_text(x + 144, y + 6, 12, RGB(255, 210, 225), T_RIGHT, b);
        }
        fade_draw();
    }
}
static void options(void) {
    int row = 0; fade_in(); char b[32];
    while (ui_frame()) {
        const Input *in = plat_input(); bool ch = false;
        if (in->down & K_B) { cfg_save(); return; } if (in->touch_up && in->ty < 28 && in->tx > 266) { cfg_save(); return; }
        if (in->down & K_UP) row = (row + 2) % 3; if (in->down & K_DOWN) row = (row + 1) % 3;
        int *v[2] = { &cfg.music, &cfg.sfx };
        if (row < 2) { if ((in->down & K_LEFT) && *v[row] > 0) { (*v[row])--; ch = true; } if ((in->down & K_RIGHT) && *v[row] < 10) { (*v[row])++; ch = true; } }
        for (int i = 0; i < 2; i++) { if (ui_hit(20, 50 + i * 54, 40, 40) && *v[i] > 0) { (*v[i])--; ch = true; row = i; } if (ui_hit(260, 50 + i * 54, 40, 40) && *v[i] < 10) { (*v[i])++; ch = true; row = i; } if (ui_hit(60, 50 + i * 54, 200, 40)) { *v[i] = (in->tx - 66) * 10 / 188; if (*v[i] < 0) *v[i] = 0; if (*v[i] > 10) *v[i] = 10; ch = true; row = i; } }
        if (ch) { plat_set_volume(cfg.music / 10.0f, cfg.sfx / 10.0f); plat_sfx("pop"); }
        if (row == 2 && (in->down & K_A)) { const char *l[2] = { "Keep my progress", "Erase everything" }; int q = btn_menu("Erase all progress?", l, 2, rep_top, NULL, 0); if (q == 1) { memset(&ST, 0, sizeof ST); stats_save(); ach_reset(); plat_sfx("over"); } }
        if (ui_hit(40, 170, 240, 36)) { row = 2; const char *l[2] = { "Keep my progress", "Erase everything" }; int q = btn_menu("Erase all progress?", l, 2, rep_top, NULL, 0); if (q == 1) { memset(&ST, 0, sizeof ST); stats_save(); ach_reset(); plat_sfx("over"); } }
        plat_target(0); backdrop_top(ui_time); Img *lg = img_get("bd_logo"); if (lg) plat_img_draw(lg, 84, 4, 1, 1, 0, RGB(255, 255, 255));
        plat_target(1); ui_bg_bottom(ui_time); plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, "Options"); plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        static const char *nm[2] = { "Music", "Sound effects" };
        for (int i = 0; i < 2; i++) {
            float y = 50 + i * 54; bool f = row == i; if (f) plat_rrect(14, y - 4, 292, 48, 12, RGB(255, 143, 180)); ui_card(16, y - 2, 288, 44, 11, f ? RGB(255, 240, 246) : RGBA(255, 255, 255, 34));
            plat_text(160, y, 13, f ? RGB(92, 44, 78) : RGB(255, 225, 238), T_CENTER, nm[i]); plat_text(40, y + 14, 22, f ? RGB(255, 100, 150) : RGB(255, 200, 220), T_CENTER, "<"); plat_text(280, y + 14, 22, f ? RGB(255, 100, 150) : RGB(255, 200, 220), T_CENTER, ">");
            for (int k = 0; k < 10; k++) plat_rrect(70 + k * 18.5f, y + 20, 15, 14, 4, k < *v[i] ? RGB(255, 120, 165) : (f ? RGB(230, 210, 220) : RGBA(255, 255, 255, 50)));
        }
        plat_rrect(40, 170, 240, 36, 12, row == 2 ? RGB(255, 143, 180) : RGBA(255, 255, 255, 40)); plat_text(160, 178, 17, row == 2 ? RGB(255, 255, 255) : RGB(255, 225, 238), T_CENTER, "Erase all progress...");
        snprintf(b, 32, "Blossom Drop v1.0"); plat_text(160, 216, 11, RGBA(255, 255, 255, 120), T_CENTER, b);
        fade_draw();
    }
}
static void how_to(void) {
    static const char *T[4] = { "Drop & merge", "Versus & stones", "Your power", "Controls" };
    static const char *B[4] = { "Aim the orb in your hand and let it fall. When two orbs of the same kind touch they merge into the next kind up. Climb all the way from Petal to the Cherry Tree!\nKeep the pile below the dotted line, or the jar overflows.",
        "In Story and Versus a rival plays in a jar of their own, shown on the top screen. Big merges and combos send stones into THEIR jar - and theirs into yours. Merge to cancel stones that are already on their way to you.\nWhen the clock hits zero, the higher score wins.",
        "Every merge charges your power meter. When it is full, tap the power button (or press X) to use your character's special move. Each of the fourteen characters plays a little differently - unlock them all!",
        "Touch the jar to aim, release to drop.\nD-pad: aim     A: drop     X / Y: power     START: pause.\nThe order is the one in the picture on the top screen." };
    int pg = 0; fade_in();
    while (ui_frame()) {
        const Input *in = plat_input(); if (in->down & K_B) return; if (in->touch_up && in->ty < 28 && in->tx > 266) return;
        if ((in->down & (K_RIGHT | K_A)) || ui_hit(240, 196, 70, 34)) { if (pg < 3) pg++; else return; plat_sfx("click"); } if (((in->down & K_LEFT) || ui_hit(10, 196, 70, 34)) && pg > 0) { pg--; plat_sfx("click"); }
        plat_target(0); backdrop_top(ui_time); panel_title(90, 8, 220, T[pg]);
        ui_card(20, 40, 360, 180, 16, RGBA(255, 255, 255, 190));
        if (pg == 0) { for (int i = 0; i < NT; i++) { float x = 40 + i * 35, r = 7 + i * 1.5f; bd_draw_orb(x, 100 - r * 0.2f + sinf(ui_time * 3 + i) * 3, r, i + 1, 0, 0); plat_text(x, 150 + (i % 2) * 14, 9, RGB(120, 60, 100), T_CENTER, TIERS[i].name); } plat_text(200, 190, 13, RGB(150, 70, 110), T_CENTER, "match two of a kind to grow them"); }
        else if (pg == 1) { for (int i = 0; i < 5; i++) bd_draw_orb(80 + i * 22, 120 - (i % 2) * 8, 16, 0, 0, 0); plat_text(80, 70, 14, RGB(150, 70, 110), 0, "Stones"); bd_draw_orb(250, 100, 30, 6, 0, 0); bd_draw_orb(310, 100, 30, 6, 0, 0); plat_text(280, 150, 13, RGB(120, 60, 100), T_CENTER, "big merge = stones for them!"); }
        else if (pg == 2) { ui_card(60, 80, 280, 60, 14, RGB(255, 236, 242)); plat_text(200, 88, 18, RGB(110, 40, 80), T_CENTER, "Power"); ui_card(76, 116, 248, 12, 6, RGBA(0, 0, 0, 80)); ui_card(76, 116, 180 + sinf(ui_time * 2) * 30, 12, 6, RGB(255, 120, 165)); for (int i = 0; i < NCH && i < 7; i++) thumb(i, 40 + i * 46, 160, 40, false); }
        else { plat_text(200, 90, 15, RGB(120, 60, 100), T_CENTER, "Touch: aim + drop"); plat_text(200, 116, 15, RGB(120, 60, 100), T_CENTER, "D-pad / A: aim + drop"); plat_text(200, 142, 15, RGB(120, 60, 100), T_CENTER, "X / Y: use power"); plat_text(200, 168, 15, RGB(120, 60, 100), T_CENTER, "START: pause"); }
        plat_target(1); ui_bg_bottom(ui_time); plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, "How to play"); plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        ui_card(10, 38, 300, 150, 14, RGBA(255, 255, 255, 36)); ui_text_box(22, 46, 276, 14, RGB(255, 245, 250), B[pg], 8);
        if (pg > 0) { plat_rrect(10, 196, 70, 34, 12, RGBA(255, 255, 255, 50)); plat_text(45, 203, 18, RGB(255, 235, 245), T_CENTER, "<"); }
        plat_rrect(240, 196, 70, 34, 12, RGB(255, 143, 180)); plat_text(275, 203, 18, RGB(255, 255, 255), T_CENTER, pg < 3 ? ">" : "Done");
        for (int i = 0; i < 4; i++) plat_circle(135 + i * 17, 213, i == pg ? 5 : 3, i == pg ? RGB(255, 143, 180) : RGBA(255, 255, 255, 80));
        fade_draw();
    }
}

/* ============================================================== title */

/* ============================================================== online (friends, challenges, match)
 * See relay/README.md. net_* (bd_net.c) talks to the relay on a background thread; everything here just reads its queues. */
typedef int (*PollFn)(void *);
/* a "waiting..." screen: calls fn each frame (>0 = finished, returns that value); B / Cancel = -1; timeout = -2 */
static int wait_loop(const char *title, const char *sub, float timeout, PollFn fn, void *ud) {
    float t = 0; fade_in();
    while (ui_frame()) {
        const Input *in = plat_input(); t += 1.0f / 60;
        int r = fn ? fn(ud) : 0; if (r > 0) return r;
        if ((in->down & K_B) || ui_hit(60, 176, 200, 42)) return -1;
        if (timeout > 0 && t > timeout) return -2;
        plat_target(0); backdrop_top(ui_time); ui_card(30, 70, 340, 100, 16, RGBA(20, 8, 30, 190));
        plat_text(200, 84, 22, RGB(255, 236, 160), T_CENTER | T_SHADOW, title); ui_text_box(46, 118, 308, 14, RGB(255, 230, 240), sub, 3);
        plat_target(1); ui_bg_bottom(ui_time);
        for (int i = 0; i < 3; i++) { float k = fmodf(ui_time * 1.2f + i * 0.33f, 1); ui_petal(100 + i * 60, 110 + sinf(ui_time * 3 + i) * 8, 9, ui_time * 2 + i, RGBA(255, 160, 190, (int)(255 * (1 - k * 0.4f)))); }
        ui_card(60, 176, 200, 42, 12, RGBA(255, 255, 255, 60)); plat_text(160, 186, 18, RGB(255, 238, 246), T_CENTER, "Cancel");
        fade_draw();
    }
    return -1;
}
static void note(const char *title, const char *sub) { const char *it[1] = { "OK" }; ui_menu(title, sub, it, NULL, 1, 0); }
static const char *pname(unsigned pid, const char *fallback) { static NetFriend l[NET_MAXFR + 16]; int n = net_list(l, NET_MAXFR + 16); static char b[24]; for (int i = 0; i < n; i++) if (l[i].pid == pid) { snprintf(b, 24, "%s", l[i].name); return b; } snprintf(b, 24, "%s", fallback); return b; }

typedef struct { unsigned peer; int64_t goAt; int theirCh; int kind; } WaitCtx;
static int w_ok(void *u) {   /* challenger: wait for ok/no */
    WaitCtx *w = u; NetMsg m; static unsigned long last; unsigned long now = (unsigned long)plat_time_ms();
    if (now - last > 2500 || last > now) { last = now; char b[8]; snprintf(b, 8, "%d", w->kind); net_send(w->peer, "ch", b); }
    while (net_pop(&m)) { if (m.from != w->peer) { if (!strcmp(m.type, "ch")) net_send(m.from, "no", "busy"); continue; } if (!strcmp(m.type, "ok")) { w->theirCh = atoi(m.data); return 1; } if (!strcmp(m.type, "no")) return 2; }
    return 0;
}
static int w_go(void *u) {   /* guest: wait for go */
    WaitCtx *w = u; NetMsg m;
    while (net_pop(&m)) { if (m.from != w->peer) continue; if (!strcmp(m.type, "go")) { w->goAt = atoll(m.data); const char *b = strchr(m.data, '|'); if (b) w->theirCh = atoi(b + 1); return 1; } if (!strcmp(m.type, "lv") || !strcmp(m.type, "no")) return 2; }
    return 0;
}
static int w_rm(void *u) {   /* host: wait for the rematch request. guest: wait for the new go */
    WaitCtx *w = u; NetMsg m; if (w->kind == 0) return w_go(u);
    while (net_pop(&m)) { if (m.from != w->peer) continue; if (!strcmp(m.type, "rm")) return 1; if (!strcmp(m.type, "lv")) return 2; }
    return 0;
}
/* one friend against another: loops through rematches. host = the one who challenged. */
static void online_session(unsigned peer, const char *name, int myCh, int theirCh, bool host, int64_t goAt) {
    char nm[24]; snprintf(nm, 24, "%s", name);
    for (;;) {
        if (host) { goAt = net_srv_ms() + 4500; char b[32]; snprintf(b, 32, "%lld|%d", (long long)goAt, myCh); net_send(peer, "go", b); }
        net_set_self(myCh, 1);
        MatchCfg c; memset(&c, 0, sizeof c); c.mode = M_ONLINE; c.pch = myCh; c.och = theirCh; c.peer = peer; c.goAt = goAt; c.host = host; snprintf(c.oname, 24, "%s", nm);
        MatchResult r = bd_match(&c); net_set_self(myCh, 0); if (!g_quit && r.result != R_QUIT) { ach_check(&c, &r); show_achievements(); }
        if (g_quit || r.result == R_QUIT) return;
        if (r.why == 1) { note("Your friend left", "They left the match. You win!"); return; }
        if (r.why == 2) { note("Connection lost", "The connection to your friend dropped. Check Wi-Fi and try again."); return; }
        char t[40], s[64], more[24] = ""; snprintf(t, 40, "%s", r.result == R_WIN ? "You win!" : "You lose"); snprintf(s, 64, "You %d  -  %d %s", r.pscore, r.oscore, nm); (void)more;
        const char *it[2] = { "Rematch", "Back to friends" }; int p = ui_menu(t, s, it, NULL, 2, 0);
        if (g_quit || p != 0) { net_send(peer, "lv", ""); return; }
        net_send(peer, "rm", ""); WaitCtx w; memset(&w, 0, sizeof w); w.peer = peer; w.kind = host ? 1 : 0;
        int rr = wait_loop("Rematch?", "Waiting for your friend to say yes...", 30, w_rm, &w);
        if (rr != 1) { if (rr != 2) net_send(peer, "lv", ""); if (rr == 2) note("No rematch", "Your friend left."); return; }
        if (!host) goAt = w.goAt; if (!host) theirCh = w.theirCh;
    }
}
static void challenge(unsigned peer, const char *name) {
    int p = char_select("Choose your player", false, false); if (p < 0 || g_quit) return;
    WaitCtx w; memset(&w, 0, sizeof w); w.peer = peer; w.kind = p; char sub[80]; snprintf(sub, 80, "Waiting for %s to accept...", name);
    int r = wait_loop("Challenge sent", sub, 25, w_ok, &w);
    if (r == 1) { online_session(peer, name, p, w.theirCh, true, 0); return; }
    net_send(peer, "cx", "");
    if (r == 2) { snprintf(sub, 80, "%s can't play right now.", name); note("Declined", sub); } else if (r == -2) note("No answer", "They didn't answer. Is Blossom Drop open on their 3DS?");
}
static void incoming(unsigned peer, const char *name, int theirCh) {
    char t[64], s[64]; snprintf(t, 64, "%s challenges you!", name); snprintf(s, 64, "They picked %s. Fancy a match?", CH[theirCh < 0 || theirCh >= NCH ? 0 : theirCh].name);
    const char *it[2] = { "Accept", "Decline" }; int a = ui_menu(t, s, it, NULL, 2, 0);
    if (g_quit) return; if (a != 0) { net_send(peer, "no", ""); return; }
    int p = char_select("Choose your player", false, false); if (p < 0 || g_quit) { net_send(peer, "no", ""); return; }
    char b[8]; snprintf(b, 8, "%d", p); net_send(peer, "ok", b);
    WaitCtx w; memset(&w, 0, sizeof w); w.peer = peer;
    int r = wait_loop("Get ready", "Waiting for the match to start...", 15, w_go, &w);
    if (r == 1) online_session(peer, name, p, w.theirCh, false, w.goAt); else if (r == -2 || r == 2) note("Match cancelled", "The challenge didn't go through.");
}
static void info_screen(void) {
    while (ui_frame()) {
        const Input *in = plat_input(); if ((in->down & (K_B | K_A)) || ui_hit(100, 196, 120, 34)) return;
        static const char *SN[4] = { "off", "connecting", "connected", "ERROR" }; char b[200];
        plat_target(0); backdrop_top(ui_time); ui_card(20, 20, 360, 200, 16, RGBA(20, 8, 30, 195)); plat_text(200, 28, 22, RGB(255, 236, 160), T_CENTER | T_SHADOW, "Online info");
        snprintf(b, 200, "Relay: %s", net_url()); ui_text_box(34, 62, 332, 12, RGB(255, 230, 240), b, 3);
        snprintf(b, 200, "State: %s   |   ping %d ms   |   polls %d", SN[net_state()], net_rtt(), net_polls()); ui_text_box(34, 112, 332, 12, RGB(255, 230, 240), b, 2);
        if (net_friend_count() >= 0) snprintf(b, 200, "3DS friend list: %d friends   |   you are %s (id %u)", net_friend_count(), net_my_name(), net_my_pid()); else snprintf(b, 200, "3DS friend list: unavailable   |   guest id %u", net_my_pid());
        ui_text_box(34, 142, 332, 12, RGB(255, 230, 240), b, 2);
        snprintf(b, 200, "Last message: %s", net_err()[0] ? net_err() : "none"); ui_text_box(34, 168, 332, 12, net_err()[0] ? RGB(255, 170, 170) : RGB(190, 255, 210), b, 2);
        snprintf(b, 200, "HTTP %d, %d bytes: %s", plat_http_code, net_last_len() > 0 ? net_last_len() : 0, net_last_reply()[0] ? net_last_reply() : "-"); ui_text_box(34, 192, 332, 11, RGB(200, 190, 230), b, 2); ui_text_box(34, 206, 332, 11, RGB(200, 190, 230), plat_http_dbg, 1);
        plat_target(1); ui_bg_bottom(ui_time);
        ui_text_box(20, 20, 280, 13, RGB(255, 238, 246), "Friends only see you when you are both on each other's 3DS friend list and both have Blossom Drop open here. Set a different relay in sdmc:/3ds/BlossomDrop/online.txt (one line: the URL).", 8);
        ui_card(100, 196, 120, 34, 12, RGBA(255, 255, 255, 60)); plat_text(160, 203, 16, RGB(255, 238, 246), T_CENTER, "Back");
    }
}
static void flow_online(void) {
    if (!net_start()) { note("Can't go online", net_err()); return; }
    int mych = ST.last >= 0 && ST.last < NCH ? ST.last : 0; net_set_self(mych, 0);
    int sel = 0, top = 0; static NetFriend L[NET_MAXFR + 16]; fade_in();
    bool canname = net_friend_count() < 0;   /* no friend profile on this console (Wii U): let the player pick a name */
    if (canname && !net_name_saved()) { char nb[24] = ""; if (plat_kbd("Your name (shown to other players)", nb, 20)) net_set_name(nb); }
    while (ui_frame() && !g_quit) {
        const Input *in = plat_input(); int n = net_list(L, NET_MAXFR + 16); if (sel >= n) sel = n ? n - 1 : 0;
        NetMsg m; while (net_pop(&m)) { if (!strcmp(m.type, "ch")) { incoming(m.from, pname(m.from, "A friend"), atoi(m.data)); net_set_self(mych, 0); } }
        if (g_quit) break;
        if (in->down & K_UP) sel = sel > 0 ? sel - 1 : sel; if (in->down & K_DOWN) sel = sel + 1 < n ? sel + 1 : sel;
        if (sel < top) top = sel; if (sel > top + 4) top = sel - 4;
        int go = -1; if (in->down & K_A) go = sel;
        for (int i = 0; i < 5 && top + i < n; i++) if (ui_hit(10, 30 + i * 32, 262, 30)) { sel = top + i; go = sel; }
        if (ui_hit(284, 30, 28, 70) && top > 0) top--; if (ui_hit(284, 110, 28, 70) && top + 5 < n) top++;
        if (in->down & K_B) break;
        if (go >= 0 && go < n) { if (!L[go].online) { /* offline: nothing to do */ } else if (L[go].st) { note("Busy", "They are in a match right now."); } else { char nmx[24]; snprintf(nmx, 24, "%s", L[go].name); unsigned pid = L[go].pid; challenge(pid, nmx); net_set_self(mych, 0); if (g_quit) break; } }
        { int bw = canname ? 70 : 96, bx0 = canname ? 10 : 12, bs = canname ? 75 : 100, k = 0;
          if (ui_hit(bx0 + bs * k++, 196, bw, 34)) { char b[10]; if (plat_kbd("Room code (same on both consoles)", b, 9)) net_set_room(b); else if (net_room()[0]) net_set_room(""); }
          if (canname && ui_hit(bx0 + bs * k++, 196, bw, 34)) { char nb[24]; snprintf(nb, sizeof nb, "%s", net_my_name()); if (plat_kbd("Your name (shown to other players)", nb, 20)) net_set_name(nb); }
          if (ui_hit(bx0 + bs * k++, 196, bw, 34)) info_screen();
          if (ui_hit(bx0 + bs * k++, 196, bw, 34)) break; }
        char b[120]; int on = 0; for (int i = 0; i < n; i++) on += L[i].online;
        plat_target(0); backdrop_top(ui_time);
        ui_card(14, 14, 372, 212, 18, RGBA(20, 8, 30, 175)); plat_text(200, 20, 26, RGB(255, 236, 160), T_CENTER | T_SHADOW, "Play with friends");
        snprintf(b, 120, "You: %s", net_my_name()); plat_text(200, 56, 15, RGB(255, 225, 238), T_CENTER, b);
        if (net_state() == NS_OK) snprintf(b, 120, "Connected  -  %d friend%s online", on, on == 1 ? "" : "s"); else if (net_state() == NS_CONNECTING) snprintf(b, 120, "Connecting to the relay..."); else snprintf(b, 120, "Offline: %s", net_err());
        ui_text_box(30, 80, 340, 14, net_state() == NS_OK ? RGB(190, 255, 210) : net_state() == NS_ERROR ? RGB(255, 170, 170) : RGB(255, 236, 160), b, 2);
        if (net_room()[0]) { snprintf(b, 120, "Room code: %s  (anyone with this code can join you)", net_room()); ui_text_box(30, 118, 340, 12, RGB(255, 225, 238), b, 2); }
        else if (net_friend_count() < 0) ui_text_box(30, 118, 340, 12, RGB(255, 225, 238), "No friend list on this console - tap 'Room code' and use the same code as your friend.", 3);
        else if (net_friend_count() == 0) ui_text_box(30, 118, 340, 12, RGB(255, 225, 238), "Your 3DS friend list is empty. Add friends in the Friend List app, or use a room code.", 3);
        else ui_text_box(30, 118, 340, 12, RGB(255, 225, 238), "Friends who have Blossom Drop open show up on the bottom screen. Tap one to challenge them.", 3);
        ui_text_box(30, 176, 340, 11, RGBA(255, 255, 255, 150), "Online play needs the relay - see relay/README.md in the project.", 2);
        plat_target(1); ui_bg_bottom(ui_time);
        if (!n) ui_text_box(24, 70, 250, 14, RGB(255, 238, 246), "No friends to show yet.", 2);
        for (int i = 0; i < 5 && top + i < n; i++) {
            NetFriend *f = &L[top + i]; float y = 30 + i * 32; bool s = top + i == sel;
            if (s) { plat_rrect(9, y - 1, 264, 32, 10, RGB(255, 143, 180)); plat_rrect(10, y, 262, 30, 9, RGB(255, 240, 246)); } else ui_card(10, y, 262, 30, 9, RGBA(255, 255, 255, f->online ? 40 : 18));
            uint32_t tc = s ? RGB(92, 44, 78) : f->online ? RGB(255, 238, 246) : RGBA(255, 255, 255, 120);
            if (f->online) thumb(f->ch >= 0 && f->ch < NCH ? f->ch : 0, 14, y + 1, 28, false); else plat_circle(28, y + 15, 7, RGBA(255, 255, 255, 40));
            plat_text(48, y + 6, 17, tc, 0, f->name[0] ? f->name : "Friend");
            plat_text(266, y + 8, 12, f->online ? (f->st ? RGB(255, 200, 120) : s ? RGB(40, 150, 90) : RGB(190, 255, 210)) : tc, T_RIGHT, f->online ? (f->st ? "in a match" : "online") : "offline");
        }
        if (n > 5) { plat_text(298, 52, 16, RGB(255, 238, 246), T_CENTER, "^"); plat_text(298, 134, 16, RGB(255, 238, 246), T_CENTER, "v"); }
        plat_text(160, 8, 13, RGBA(255, 255, 255, 190), T_CENTER, "Friends");
        { int bw = canname ? 70 : 96, bx0 = canname ? 10 : 12, bs = canname ? 75 : 100, k = 0; const char *lab[4]; int nl = 0;
          lab[nl++] = net_room()[0] ? "Room: off" : "Room code"; if (canname) lab[nl++] = "Name"; lab[nl++] = "Info"; lab[nl++] = "Back";
          for (; k < nl; k++) { ui_card(bx0 + bs * k, 196, bw, 34, 12, RGBA(255, 255, 255, 50)); plat_text(bx0 + bs * k + bw / 2, 204, canname ? 13 : 15, RGB(255, 238, 246), T_CENTER, lab[k]); } }
        fade_draw();
    }
    net_stop();
}

typedef struct { float x, y, vx, vy; int tier; } Bouncer;
static int title_screen(int *sel_io) {
    static Bouncer bo[10]; static bool init; if (!init) { init = true; for (int i = 0; i < 10; i++) { bo[i].x = 20 + i * 38; bo[i].y = -40 - i * 25; bo[i].vx = (i % 2 ? 1 : -1) * (20 + i * 3); bo[i].vy = 0; bo[i].tier = 1 + (i * 3) % 7; } }
    static const char *LB[8] = { "Story Mode", "Versus CPU", "Endless", "Characters", "Records", "Options", "How to Play", "Online - play with friends" };
    static const char *HINT[8] = { "Fight your way through eight CPU rivals", "A single match against any rival you choose", "Classic solo play - go for a high score", "Browse all fourteen characters and their powers", "Your best scores and stats", "Volume and save data", "A quick guide to merging, stones and powers", "Challenge friends from your 3DS friend list" };
    static const float BX[8] = { 12, 12, 164, 12, 164, 12, 164, 12 }, BY[8] = { 22, 70, 70, 108, 108, 146, 146, 184 }, BW[8] = { 296, 144, 144, 144, 144, 144, 144, 296 }, BH[8] = { 44, 34, 34, 34, 34, 34, 34, 36 };
    static const int ORD[7] = { 0, 1, 2, 3, 4, 5, 6 }; (void)ORD;
    int sel = *sel_io; float t0 = ui_time; fade_in(); bd_music("spring");
    while (ui_frame()) {
        const Input *in = plat_input(); float tt = ui_time - t0;
        if (in->down & K_UP) { sel = sel == 7 ? 5 : sel == 0 ? 0 : sel <= 2 ? 0 : sel - 2; plat_sfx("click"); } if (in->down & K_DOWN) { sel = sel == 7 ? 7 : sel == 0 ? 1 : sel >= 5 ? 7 : sel + 2; plat_sfx("click"); }
        if ((in->down & K_LEFT) && sel > 0 && sel % 2 == 0) { sel--; plat_sfx("click"); } if ((in->down & K_RIGHT) && sel > 0 && sel % 2 == 1) { sel++; plat_sfx("click"); }
        int go = -1; if (in->down & (K_A | K_START)) go = sel;
        for (int i = 0; i < 8; i++) if (ui_hit((int)BX[i], (int)BY[i], (int)BW[i], (int)BH[i])) { if (sel == i) go = i; else { sel = i; go = i; } }
        if (go >= 0) { *sel_io = go; plat_sfx("choice"); return go; }
        for (int i = 0; i < 10; i++) { Bouncer *b = &bo[i]; float r = 8 + b->tier * 2.4f; b->vy += 900.0f / 60; b->x += b->vx / 60; b->y += b->vy / 60; if (b->x < r || b->x > 400 - r) { b->vx = -b->vx; b->x = clampf_(b->x, r, 400 - r); } if (b->y > 234 - r) { b->y = 234 - r; b->vy = -b->vy * 0.8f; if (fabsf(b->vy) < 90) b->vy = -(380 + (i * 37) % 220); } }
        plat_target(0); backdrop_top(ui_time);
        for (int i = 0; i < 10; i++) { Bouncer *b = &bo[i]; bd_draw_orb(b->x, b->y, 8 + b->tier * 2.4f, b->tier, ui_time * (i % 2 ? 1 : -1), 0); }
        { Img *lg = img_get("bd_logo"); float k = ease_back(clampf_(tt * 1.4f, 0, 1)), s = k * (1 + 0.012f * sinf(ui_time * 2.4f)); if (lg) plat_img_draw(lg, 84 + 116 * (1 - s), 4 + 116 * (1 - s) + sinf(ui_time * 1.6f) * 2, s, s, 0, RGB(255, 255, 255)); }
        plat_target(1); ui_bg_bottom(ui_time);
        plat_text(160, 4, 12, RGBA(255, 255, 255, 190), T_CENTER, HINT[sel]);
        for (int i = 0; i < 8; i++) {
            bool f = i == sel; float x = BX[i], y = BY[i], w = BW[i], h = BH[i], k = ease_back(clampf_((tt - 0.1f - i * 0.06f) * 4, 0, 1)); float yy = y + (1 - k) * 30;
            if (i == 0) { plat_rrect(x - 2, yy - 2, w + 4, h + 4, 14, f ? RGB(255, 236, 160) : RGB(255, 143, 180)); plat_rrect(x, yy, w, h, 12, f ? RGB(255, 246, 250) : RGB(255, 120, 165)); plat_rect_grad(x + 4, yy + 3, w - 8, h / 2 - 2, RGBA(255, 255, 255, f ? 0 : 70), RGBA(255, 255, 255, 0)); for (int j = 0; j < 3; j++) ui_petal(x + 28 + j * 0 + (j - 1) * 0, yy + h / 2, 0, 0, 0);
                ui_petal(x + 30 + (f ? sinf(ui_time * 6) * 2 : 0), yy + h / 2, 11, ui_time * 1.2f, f ? RGB(255, 143, 180) : RGB(255, 236, 242)); plat_text(x + w / 2 + 6, yy + 7, 26, f ? RGB(150, 40, 90) : RGB(255, 255, 255), T_CENTER | T_SHADOW, LB[i]); }
            else { if (f) { plat_rrect(x - 1, yy - 1, w + 2, h + 2, 11, RGB(255, 143, 180)); plat_rrect(x, yy, w, h, 10, RGB(255, 240, 246)); } else ui_card(x, yy, w, h, 10, RGBA(255, 255, 255, 38)); plat_text(x + w / 2, yy + (h > 35 ? 8 : 7), 18, f ? RGB(92, 44, 78) : RGB(255, 238, 246), T_CENTER, LB[i]); }
        }
        if (ST.cleared > 0) { char b[64]; snprintf(b, 64, "Story %d/%d  -  Best %d  -  made by CodyMKW", ST.cleared, NSTAGE, ST.best); plat_text(160, 225, 11, RGBA(255, 255, 255, 150), T_CENTER, b); }
        else plat_text(160, 225, 11, RGBA(255, 255, 255, 110), T_CENTER, "Blossom Drop  -  made by CodyMKW");
        fade_draw();
    }
    return -1;
}

int main(int argc, char **argv) {
    if (!plat_init(argc, argv)) return 1;
    cfg_load(); plat_set_volume(cfg.music / 10.0f, cfg.sfx / 10.0f); stats_load(); ach_load();
    /* splash */
    { float t = 0; plat_sfx("chime"); while (ui_frame() && t < 2.2f) { const Input *in = plat_input(); t += 1.0f / 60; if (t > 0.5f && ((in->down & K_A) || in->touch_down)) break; float a = t < 0.5f ? t * 2 : t > 1.8f ? (2.2f - t) / 0.4f : 1; if (a < 0) a = 0;
        plat_target(0); plat_rect(0, 0, 400, 240, RGB(26, 10, 40)); plat_text(200, 216, 14, RGBA(255, 214, 228, (int)(255 * a)), T_CENTER, "CodyMKW presents"); Img *lg = img_get("bd_logo"); if (lg) plat_img_draw(lg, 84, 4, 1, 1, 0, RGBA(255, 255, 255, (int)(255 * a))); 
        plat_target(1); plat_rect(0, 0, 320, 240, RGB(26, 10, 40)); } }
    int sel = 0;
    while (!g_quit) {
        int c = title_screen(&sel); if (c < 0 || g_quit) break;
        switch (c) { case 0: flow_story(); break; case 1: flow_versus(); break; case 2: flow_endless(); break; case 3: char_select("Characters", true, true); break; case 4: records(); break; case 5: options(); break; case 6: how_to(); break; case 7: flow_online(); break; }
        stats_load(); ach_load();
    }
    plat_exit(); return 0;
}
