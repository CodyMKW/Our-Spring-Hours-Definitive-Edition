/* title.c — title menu, chapter select, memories (endings list) and credits */
#include "game.h"
#include "js.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const char *key_prefixed(const char *k) { static char b[64]; snprintf(b, 64, "bg_%s", k); return b; }
static void start_game(const char *expr) { js_run(expr); vn_play(); }

static void chapter_select(char **parts, int np) {
    const char *it[4]; char nm[4][100]; int ids[4], n = 0;
    for (int i = 0; i < np; i++) {
        char *f[5]; char tmp[600]; snprintf(tmp, 600, "%s", parts[i]); int nf = split(tmp, '\x1f', f, 5); if (nf < 4) continue;
        snprintf(nm[n], 100, "Part %s: %s%s", f[0], f[1], f[2][0] == '1' ? "" : "  (locked)"); it[n] = nm[n]; ids[n] = i; n++;
    }
    it[n] = "Back"; int p = ui_menu("Chapter Select", "Jump to a part", it, NULL, n + 1, 0);
    if (p < 0 || p >= n) return;
    char *f[5]; char tmp[900]; snprintf(tmp, 900, "%s", parts[ids[p]]); split(tmp, '\x1f', f, 5);
    int part = atoi(f[0]);
    if (f[2][0] != '1') return;
    const char *v[10]; char vn[10][140]; char ex[10][96]; int m = 0;
    snprintf(vn[m], 140, "Start from the beginning"); snprintf(ex[m], 96, "Rt.newGame(%d)", part); v[m] = vn[m]; m++;
    if (part > 1 && f[3][0] == '1') { snprintf(vn[m], 140, "Carry over your Part %d ending", part - 1); snprintf(ex[m], 96, "Rt.newGame(%d,'carry')", part); v[m] = vn[m]; m++; }
    char *pr[8]; int npr = split(f[4], '\x1d', pr, 8);
    for (int i = 0; i < npr && m < 9; i++) { char *q[2]; int k = split(pr[i], '\x1c', q, 2); if (k < 2) continue; snprintf(vn[m], 140, "%s", q[1]); snprintf(ex[m], 96, "Rt.newGame(%d,'%s')", part, q[0]); v[m] = vn[m]; m++; }
    v[m] = "Back";
    char sub[60]; snprintf(sub, 60, "Part %d", part);
    int q = ui_menu("How should it begin?", sub, v, NULL, m + 1, 0);
    if (q >= 0 && q < m) start_game(ex[q]);
}

static void endings_list(void) {
    char *all = js_str("Flat.endings()"); char *recs[40]; int n = split(all, '\x1e', recs, 40);
    static char nm[40][130], det[40][260]; const char *it[40], *de[40]; int c = 0;
    for (int i = 0; i < n; i++) {
        char *f[6]; int k = split(recs[i], '\x1f', f, 6); if (k < 6) continue;
        bool got = f[5][0] == '1';
        snprintf(nm[c], 130, "Part %s  -  %s", f[2], got ? f[1] : "???");
        snprintf(det[c], 260, got ? "%s" : "Not found yet.", f[4]);
        it[c] = nm[c]; de[c] = det[c]; c++;
    }
    ui_menu("Memories", "Endings you've found", it, de, c ? c : 1, 0);
    free(all);
}

/* ---------------------------------------------------------------- picture gallery */
#define GCOLS 4
#define GROWS 3
#define GPAGE (GCOLS * GROWS)
static void picture_gallery(void) {
    char *all = js_str("Flat.gallery()"); char *recs[96]; int n = split(all, '\x1e', recs, 96);
    static char key[96][40], name[96][64]; static bool seen[96]; int c = 0, nseen = 0;
    for (int i = 0; i < n; i++) {
        char *f[3]; if (split(recs[i], '\x1f', f, 3) < 3) continue;
        snprintf(key[c], 40, "%s", f[0]); snprintf(name[c], 64, "%s", f[1]); seen[c] = f[2][0] == '1'; if (seen[c]) nseen++; c++;
    }
    free(all);
    if (!c) return;
    int sel = 0;
    while (ui_frame()) {
        const Input *in = plat_input();
        if (in->down & K_B) break;
        if (in->down & K_LEFT) sel = (sel + c - 1) % c;
        if (in->down & K_RIGHT) sel = (sel + 1) % c;
        if (in->down & K_UP) { sel -= GCOLS; if (sel < 0) sel = 0; }
        if (in->down & K_DOWN) { sel += GCOLS; if (sel >= c) sel = c - 1; }
        if (in->down & K_L) { sel -= GPAGE; if (sel < 0) sel = 0; }
        if (in->down & K_R) { sel += GPAGE; if (sel >= c) sel = c - 1; }
        int page = sel / GPAGE, first = page * GPAGE, pages = (c + GPAGE - 1) / GPAGE;
        const int CW = 74, CH = 46, GX = 3, GY = 38, GAP = 6;
        if (in->touch_down) {
            if (in->tx > 266 && in->ty < 30) break;
            for (int k = 0; k < GPAGE && first + k < c; k++) {
                int x = GX + (k % GCOLS) * (CW + GAP), y = GY + (k / GCOLS) * (CH + GAP);
                if (ui_hit(x, y, CW, CH)) { sel = first + k; plat_sfx("choice"); }
            }
        }
        /* top: the picture */
        plat_target(0);
        Img *big = seen[sel] ? img_get(key_prefixed(key[sel])) : NULL;
        if (big) { plat_img_draw(big, 0, 0, 400.0f / plat_img_w(big), 240.0f / plat_img_h(big), 0, RGB(255, 255, 255)); }
        else { plat_rect_grad(0, 0, 400, 240, RGB(46, 34, 66), RGB(22, 14, 36)); plat_text(200, 84, 60, RGBA(255, 255, 255, 70), T_CENTER, "?"); plat_text(200, 150, 16, RGBA(255, 255, 255, 120), T_CENTER, "You haven't seen this place yet."); }
        plat_rect_grad(0, 196, 400, 44, RGBA(10, 4, 20, 0), RGBA(10, 4, 20, 190));
        plat_text(14, 206, 22, RGB(255, 255, 255), T_SHADOW, seen[sel] ? name[sel] : "???");
        char cnt[40]; snprintf(cnt, 40, "%d / %d", sel + 1, c); plat_text(388, 212, 14, RGB(255, 225, 238), T_RIGHT | T_SHADOW, cnt);
        /* bottom: thumbnails */
        plat_target(1); ui_bg_bottom(ui_time);
        plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18));
        char hd[60]; snprintf(hd, 60, "Picture Gallery  %d/%d seen", nseen, c); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, hd);
        plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        for (int k = 0; k < GPAGE && first + k < c; k++) {
            int i = first + k; float x = GX + (k % GCOLS) * (CW + GAP), y = GY + (k / GCOLS) * (CH + GAP);
            plat_rrect(x - 1, y - 1, CW + 2, CH + 2, 5, i == sel ? RGB(255, 143, 180) : RGBA(255, 255, 255, 40));
            Img *t = seen[i] ? img_get(key_prefixed(key[i])) : NULL;
            if (t) plat_img_draw(t, x, y, (float)CW / plat_img_w(t), (float)CH / plat_img_h(t), 0, RGB(255, 255, 255));
            else { plat_rrect(x, y, CW, CH, 4, RGB(38, 26, 56)); plat_text(x + CW / 2, y + 12, 22, RGBA(255, 255, 255, 80), T_CENTER, "?"); }
            if (i == sel) plat_rrect_line(x - 1, y - 1, CW + 2, CH + 2, 5, RGB(255, 255, 255));
        }
        char pg[40]; snprintf(pg, 40, "Page %d / %d", page + 1, pages); plat_text(160, 196, 14, RGB(255, 225, 238), T_CENTER, pg);
        plat_text(160, 220, 12, RGBA(255, 255, 255, 150), T_CENTER, "D-pad: browse   L/R: page   B: back");
    }
}

/* ---------------------------------------------------------------- keepsake cards */
typedef struct { uint32_t a, b, c; const char *name; bool holo; } Rarity;
static Rarity rarity_of(const char *kind) {
    if (!strcmp(kind, "true"))    return (Rarity){ RGB(255, 232, 163), RGB(224, 169, 59), RGB(122, 74, 18), "HOLOGRAPHIC", true };
    if (!strcmp(kind, "neutral")) return (Rarity){ RGB(240, 201, 160), RGB(185, 122, 69), RGB(83, 48, 26), "BRONZE", false };
    if (!strcmp(kind, "bad"))     return (Rarity){ RGB(189, 183, 181), RGB(107, 100, 98), RGB(38, 34, 34), "ASHEN", false };
    return (Rarity){ RGB(241, 244, 248), RGB(169, 180, 194), RGB(61, 70, 84), "SILVER", false };
}
static uint32_t hue_col(float h, int a) {
    h -= floorf(h); float r = fabsf(h * 6 - 3) - 1, g = 2 - fabsf(h * 6 - 2), b = 2 - fabsf(h * 6 - 4);
    r = r < 0 ? 0 : r > 1 ? 1 : r; g = g < 0 ? 0 : g > 1 ? 1 : g; b = b < 0 ? 0 : b > 1 ? 1 : b;
    return RGBA((int)(r * 255), (int)(g * 255), (int)(b * 255), a);
}
static const char *PNAME[6] = { "", "PART I", "PART II", "PART III", "BONUS", "BONUS II" };

static void draw_stat(float y, const char *label, float v, float cap, uint32_t col) {
    plat_text(14, y, 13, RGB(230, 224, 240), 0, label);
    plat_rrect(104, y + 2, 160, 11, 5, RGBA(255, 255, 255, 30));
    float p = v / cap; if (p > 1) p = 1;
    if (p > 0) plat_rrect(104, y + 2, 160 * p < 11 ? 11 : 160 * p, 11, 5, col);
    char b[16]; snprintf(b, 16, "%g", v); plat_text(306, y, 13, RGB(255, 255, 255), T_RIGHT, b);
}

/* f = fields of Flat.cards() record, part = 1..5 */
static void card_view_one(char **f, int part) {
    Rarity R = rarity_of(f[3]);
    float st[5] = { (float)atof(f[6]), (float)atof(f[7]), (float)atof(f[8]), (float)atof(f[9]), (float)atof(f[10]) }; int aloof = atoi(f[11]);
    char title[100], summary[300], dead[200], mates[100]; snprintf(title, 100, "%s", f[2]); snprintf(summary, 300, "\"%s\"", f[5]); snprintf(dead, 200, "%s", f[12]); snprintf(mates, 100, "%s", f[13]);
    int ndead = 0; if (dead[0]) { ndead = 1; for (char *q = dead; *q; q++) if (*q == ',') ndead++; }
    char bgn[60]; snprintf(bgn, 60, "bg_%s", f[4]);
    char hd[80]; snprintf(hd, 80, "%s  -  %s", PNAME[part], f[1]); for (char *q = hd; *q; q++) if (*q >= 'a' && *q <= 'z') *q -= 32;
    int got = atoi(f[14]), tot = atoi(f[15]);
    char *mt[6]; int nm = split(mates, ',', mt, 6);
    static const struct { const char *id, *label; uint32_t col; } SN[5] = { {"ura", "Uraraka", 0}, {"fri", "Friendship", 0}, {"fal", "Falcon", 0}, {"maki", "Maki", 0}, {"light", "Light", 0} };
    (void)SN;
    float cap = part == 1 ? 14 : part == 2 ? 16 : 18;
    while (ui_frame()) {
        const Input *in = plat_input();
        if ((in->down & K_B) || (in->touch_down && in->tx > 266 && in->ty < 30)) break;
        /* top: the card */
        plat_target(0);
        plat_rrect(0, 0, 400, 240, 16, R.b); plat_rect_grad(4, 4, 392, 232, R.a, R.c);
        plat_rrect(8, 8, 384, 224, 11, RGB(23, 20, 31));
        plat_text(20, 12, 12, R.a, 0, hd); plat_text(380, 12, 12, R.b, T_RIGHT, R.name);
        float sz = 24; while (plat_text_w(sz, title) > 360 && sz > 14) sz -= 2; plat_text(20, 26, sz, RGB(255, 255, 255), T_SHADOW, title);
        const float ax = 20, ay = 56, aw = 360, ah = 128;
        Img *bg = img_get(bgn);
        if (bg) { float iw = plat_img_w(bg), ih = plat_img_h(bg), sh = ih * (aw / ah) > iw ? ih : iw * (ah / aw), sw = sh * (aw / ah); plat_img_draw_part(bg, (int)((iw - sw) / 2), (int)((ih - sh) / 2), (int)sw, (int)sh, ax, ay, aw, ah, RGB(255, 255, 255)); }
        else plat_rect(ax, ay, aw, ah, RGB(42, 37, 64));
        plat_rect_grad(ax, ay + 60, aw, 68, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 150));
        static const float FX[4] = { .2f, .8f, .07f, .93f }, FH[4] = { 84, 84, 62, 62 };
        for (int i = nm > 4 ? 3 : nm - 1; i >= 0; i--) {
            if (!mt[i][0]) continue; char sn[40]; snprintf(sn, 40, "ch_%s", mt[i]); Img *im = img_get(sn); if (!im) continue;
            bool gone = part >= 3 && strstr(dead, mt[i]); float sc = FH[i] / plat_img_h(im);
            plat_img_draw(im, ax + aw * FX[i] - plat_img_w(im) * sc / 2, ay + ah - FH[i] - 2, sc, sc, 0, gone ? RGB(80, 80, 90) : RGB(255, 255, 255));
        }
        { Img *im = img_get("ch_cody"); if (im) { float sc = 96.0f / plat_img_h(im); plat_img_draw(im, ax + aw / 2 - plat_img_w(im) * sc / 2, ay + ah - 98, sc, sc, 0, RGB(255, 255, 255)); } }
        if (R.holo) for (int i = 0; i < 30; i++) { float h = ui_time * 0.12f + i / 30.0f * 0.9f; plat_rect(ax + i * (aw / 30), ay, aw / 30 + 1, ah, hue_col(h, 30)); }
        plat_rrect_line(ax, ay, aw, ah, 4, R.b);
        ui_text_box(20, 188, 360, 12, R.a, summary, 2);
        plat_text(20, 226, 9, R.b, 0, ndead ? "Some friends were lost." : (part >= 3 ? "Everyone came home." : ""));
        plat_text(380, 226, 9, R.b, T_RIGHT, "OUR SPRING HOURS - DEFINITIVE EDITION");
        /* bottom: the numbers */
        plat_target(1); ui_bg_bottom(ui_time);
        plat_rect(0, 0, 320, 30, RGBA(255, 255, 255, 18)); plat_text(14, 6, 17, RGB(255, 214, 228), T_SHADOW, "Keepsake Card");
        plat_rrect(266, 5, 46, 21, 10, RGBA(255, 255, 255, 46)); plat_text(289, 8, 14, RGB(255, 235, 245), T_CENTER, "Back");
        float y = 40;
        draw_stat(y, "Uraraka", st[0], cap, RGB(255, 111, 143)); y += 23;
        draw_stat(y, "Friendship", st[1], cap, RGB(91, 147, 199)); y += 23;
        draw_stat(y, "Falcon", st[2], cap, RGB(127, 162, 92)); y += 23;
        if (part >= 2) { draw_stat(y, "Maki", st[3], cap, RGB(208, 100, 47)); y += 23; draw_stat(y, "Light", st[4], cap, RGB(201, 165, 106)); y += 23; }
        draw_stat(y, "Distance kept", (float)aloof, 8, RGB(138, 132, 163)); y += 30;
        const char *bestn = "Nobody, yet"; float bv = 0; uint32_t bc = RGB(255, 255, 255);
        struct { const char *n; float v; uint32_t c; int mn; } B[5] = { {"Uraraka", st[0], RGB(255, 111, 143), 1}, {"Friendship", st[1], RGB(91, 147, 199), 1}, {"Falcon", st[2], RGB(127, 162, 92), 1}, {"Maki", st[3], RGB(208, 100, 47), 2}, {"Light", st[4], RGB(201, 165, 106), 2} };
        for (int i = 0; i < 5; i++) if (part >= B[i].mn && B[i].v > bv) { bv = B[i].v; bestn = B[i].n; bc = B[i].c; }
        plat_rect(14, y - 6, 292, 1, RGBA(255, 255, 255, 36));
        plat_text(14, y + 2, 11, RGB(154, 148, 179), 0, "CLOSEST BOND"); plat_text(14, y + 14, 20, bc, T_SHADOW, bestn);
        char eb[24]; snprintf(eb, 24, "%d / %d", got, tot);
        plat_text(306, y + 2, 11, RGB(154, 148, 179), T_RIGHT, "ENDINGS FOUND"); plat_text(306, y + 14, 20, R.a, T_RIGHT | T_SHADOW, eb);
        plat_text(160, 222, 12, RGBA(255, 255, 255, 150), T_CENTER, "B: back");
    }
}

static void keepsake_cards(void) {
    char *all = js_str("Flat.cards()"); char *recs[6]; int n = split(all, '\x1e', recs, 6);
    static char nm[5][120], det[5][200], store[5][900]; const char *it[6], *de[6]; int pnum[5], c = 0;
    static const char *PN[6] = { "", "Our Spring Hours", "Ashfall", "Last Light", "The Hundredth Petal", "Hostile Takeover" };
    for (int i = 0; i < n && c < 5; i++) {
        snprintf(store[c], 900, "%s", recs[i]); static char t0[900]; snprintf(t0, 900, "%s", recs[i]); char *f[16]; int k = split(t0, '\x1f', f, 16); int p = atoi(f[0]); pnum[c] = p;
        if (k < 16) { snprintf(nm[c], 120, "%s: %s  -  not finished", PNAME[p], PN[p]); snprintf(det[c], 200, "Finish this part to earn its card."); }
        else { snprintf(nm[c], 120, "%s: %s", PNAME[p], PN[p]); snprintf(det[c], 200, "%s card  -  \"%s\"", rarity_of(f[3]).name, f[2]); }
        it[c] = nm[c]; de[c] = det[c]; c++;
    }
    free(all);
    int sel = 0;
    for (;;) {
        int p = ui_menu("Keepsake Cards", "Collectible card per part", it, de, c, sel); if (p < 0) break; sel = p;
        static char tmp[900]; snprintf(tmp, 900, "%s", store[p]); char *f[16]; if (split(tmp, '\x1f', f, 16) < 16) continue;
        card_view_one(f, pnum[p]);
    }
}

void gallery_play(void) {
    const char *it[3] = { "Picture Gallery", "Keepsake Cards", "Endings" };
    const char *de[3] = { "Every place you've seen in the story.", "A collectible card for each part you've finished.", "The endings you've found so far." };
    int sel = 0;
    for (;;) {
        int p = ui_menu("Memories", "Gallery & keepsakes", it, de, 3, sel); if (p < 0 || g_quit) break; sel = p;
        if (p == 0) picture_gallery(); else if (p == 1) keepsake_cards(); else endings_list();
    }
}

void credits_play(void) {
    static const char *L[] = { "Our Spring Hours", "Definitive Edition", "", "A visual novel in three parts", "and a bonus chapter", "", "Story & world", "CodyMKW and friends", "", "Original draft", "Gemini", "", "Definitive Edition rebuild", "Claude", "", "Blossom Drop", "inspired by the Suika Game", "", "3DS homebrew port", "devkitPro / libctru / citro2d", "QuickJS by Fabrice Bellard", "stb_image by Sean Barrett", "", "Thank you for playing.", NULL };
    int n = 0; while (L[n]) n++;
    float y = 250; Img *bg = img_get("bg_night_sky");
    while (ui_frame()) {
        const Input *in = plat_input(); y -= (in->held & K_A) || in->touch_held ? 1.6f : 0.45f;
        if (in->down & (K_B | K_START)) break; if (y < -n * 24 - 20) break;
        plat_target(0); if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(10, 4, 20, 120)); ui_backdrop_draw(0); 
        if (bg) plat_img_draw(bg, 0, 0, 1, 1, 0, RGB(255, 255, 255)); plat_rect(0, 0, 400, 240, RGBA(10, 4, 20, 140));
        for (int i = 0; i < n; i++) { float yy = y + i * 24; if (yy > -20 && yy < 240) plat_text(200, yy, (i == 0) ? 28 : 16, (L[i][0] && (i == 0 || i == 1)) ? RGB(255, 200, 220) : RGB(255, 245, 250), T_CENTER | T_SHADOW, L[i]); }
        plat_target(1); plat_rect_grad(0, 0, 320, 240, RGB(62, 34, 74), RGB(34, 18, 48));
        plat_text(160, 108, 16, RGB(255, 210, 225), T_CENTER, "Hold A to speed up   B: skip");
    }
}

void title_loop(void) {
    ui_art = img_get("bg_courtyard_bloom");
    while (!g_quit) {
        char *info = js_str("Flat.title()"); char *sep = strchr(info, '\x1b'); if (sep) *sep++ = 0; else sep = (char *)"";
        char *h[8]; int nh = split(info, '\x1f', h, 8); for (int k = nh; k < 8; k++) h[k] = (char *)"";
        char *parts[4]; int np = split(sep, '\x1e', parts, 4);
        bool hasLatest = h[0][0] != 0, bonus = h[4][0] == '1';
        const char *it[10]; int act[10], n = 0; char cont[200], prog[80];
        if (hasLatest) { snprintf(cont, 200, "Continue  -  Part %s, %s", h[1], h[2]); it[n] = cont; act[n++] = 0; }
        it[n] = "New Game"; act[n++] = 1; it[n] = "Chapter Select"; act[n++] = 2; it[n] = "Load Game"; act[n++] = 3;
        if (bonus) { it[n] = "Bonus: The Hundredth Petal"; act[n++] = 4; it[n] = "Bonus II: Hostile Takeover"; act[n++] = 9; }
        it[n] = "Blossom Drop"; act[n++] = 5; it[n] = "Memories"; act[n++] = 6; it[n] = "Options"; act[n++] = 7; it[n] = "Credits"; act[n++] = 8;
        snprintf(prog, 80, "Endings found: %s / %s", h[5], h[6]);
        static char slotbuf[16]; snprintf(slotbuf, 16, "%s", h[0]);
        int p = ui_menu("Our Spring Hours", prog, it, NULL, n, 0); ui_art = img_get("bg_courtyard_bloom");
        if (g_quit) { free(info); break; }
        if (p < 0) { free(info); continue; }
        char ex[64];
        switch (act[p]) {
            case 0: snprintf(ex, 64, "Rt.loadSlot('%s')", slotbuf); start_game(ex); break;
            case 1: start_game("Rt.newGame(1)"); break;
            case 2: chapter_select(parts, np); break;
            case 3: { js_run("1"); /* reuse the in-game loader through a tiny helper below */
                extern int load_menu_start(void); if (load_menu_start()) vn_play(); } break;
            case 4: start_game("Rt.newGame(4,'carry')"); break;
            case 9: start_game("Rt.newGame(5,'carry')"); break;
            case 5: blossom_play(); break;
            case 6: gallery_play(); break;
            case 7: vn_options(); break;
            case 8: credits_play(); break;
        }
        ui_art = img_get("bg_courtyard_bloom");
        free(info);
    }
}

/* title-screen Load Game: pick a slot, load it, return true if something loaded */
int load_menu_start(void) {
    char *all = js_str("Flat.slots()"); char *recs[16]; int nr = split(all, '\x1e', recs, 16);
    static char names[16][64], dets[16][260]; const char *it[16], *de[16]; char key[16][8]; int n = 0;
    for (int r = 0; r < nr; r++) {
        char *f[5]; int nf = split(recs[r], '\x1f', f, 5); for (int k = nf; k < 5; k++) f[k] = (char *)"";
        bool empty = f[1][0] == '1', isauto = !strcmp(f[0], "auto");
        snprintf(names[n], 64, "%s  -  %s", isauto ? "Autosave" : (snprintf(key[n], 8, "%s", f[0]), "Slot"), empty ? "empty" : (*f[3] ? f[3] : "Saved"));
        if (!isauto) snprintf(names[n], 64, "Slot %s  -  %s", f[0], empty ? "empty" : (*f[3] ? f[3] : "Saved"));
        snprintf(key[n], 8, "%s", f[0]);
        if (empty) snprintf(dets[n], 260, "No save here yet."); else snprintf(dets[n], 260, "Part %s  -  %s\n\"%s\"", f[2], f[3], f[4]);
        it[n] = names[n]; de[n] = dets[n]; n++;
    }
    int p = ui_menu("Load Game", "Pick a save", it, de, n, 0); int ok = 0;
    if (p >= 0) { char e[64]; snprintf(e, 64, "Rt.loadSlot('%s')?1:0", key[p]); ok = js_int(e); }
    free(all); return ok;
}
