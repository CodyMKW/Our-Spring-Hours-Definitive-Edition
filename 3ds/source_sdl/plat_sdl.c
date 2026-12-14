/* plat_sdl.c — desktop harness (SDL2 + SDL2_ttf + stb_image). Same drawing model as the 3DS build: a 400x240 top
 * screen and a 320x240 bottom screen, shown stacked in one window. A scriptable input mode (--script) lets the
 * game be driven and screenshotted without a display (SDL_VIDEODRIVER=dummy).
 *   --script "a,a,w5,t160:200,shot:out.png,quit"   keys: a b x y l r start select up down left right
 *   --font PATH   TTF to use (default: first found)   --romfs DIR   --gfx DIR   --save DIR */
#include "plat.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"

static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *scr[2]; static int cur = 0;
static Input in; static char romfs[512] = "3ds/romfs", gfxdir[512] = "3ds/build/gfx", savedir[512] = "save_test";
static char **script; static int nscript, spos, waitf, pendkey_hold; static uint32_t scriptkeys; static bool quit_req;
static const char *shotpath;
struct Img { SDL_Texture *t; int w, h; };
static TTF_Font *fonts[200]; static const char *fontpath;

void plat_log(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); fputc('\n', stderr); va_end(a); }
static TTF_Font *font(float size) {
    int s = (int)(size * 0.92f + 0.5f); if (s < 6) s = 6; if (s > 199) s = 199;
    if (!fonts[s]) fonts[s] = TTF_OpenFont(fontpath, s);
    return fonts[s];
}
#ifdef __WIIU__
/* Wii U (Aroma .wuhb): the same SDL2 backend; see 3ds/bd/wiiu/README.md. Assets are looked up in the .wuhb's content
 * folder first, then in the app's folder on the SD card. */
#define WIIU_SD "fs:/vol/external01/wiiu/apps/BlossomDrop"
static const char *WROOTS[] = { "fs:/vol/content", "/vol/content", "romfs:", WIIU_SD "/content", NULL };
static SDL_GameController *pads[8]; static int npads; static SDL_AudioDeviceID adev;
static float finger_x, finger_y; static bool finger_down;
static void wlog(const char *f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); FILE *l = fopen(WIIU_SD "/log.txt", "ab"); if (l) { fprintf(l, "%s\n", b); fclose(l); } }
#endif
static const char *CANDS[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/google-fonts/ofl/opensans/OpenSans[wdth,wght].ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", NULL };
#ifdef __WIIU__
#include "synth.h"
/* Mixer: music loop + up to 8 sound effects, all mono 16 kHz from synth.c, resampled (linear) to 48 kHz stereo. */
#define NV 8
typedef struct { int16_t *pcm; size_t n; double pos; bool loop, on; float vol; } Voice;
static Voice mus, vox[NV]; static float vol_m = 1, vol_s = 1; static char mood[16];
static struct { char *name; int16_t *pcm; size_t n; } sfxc[40]; static int nsfxc;
static void mix_cb(void *u, Uint8 *st, int len) {
    (void)u; int16_t *o = (int16_t *)st; int frames = len / 4; const double step = (double)SYN_RATE / 48000.0;
    for (int f = 0; f < frames; f++) {
        float acc = 0; Voice *all[NV + 1]; int k = 0; all[k++] = &mus; for (int i = 0; i < NV; i++) all[k++] = &vox[i];
        for (int i = 0; i < k; i++) {
            Voice *v = all[i]; if (!v->on) continue; size_t p = (size_t)v->pos;
            if (p + 1 >= v->n) { if (v->loop) { v->pos -= (double)v->n; p = (size_t)v->pos; } else { v->on = false; continue; } }
            float fr = (float)(v->pos - p); float smp = v->pcm[p] + (v->pcm[p + 1 < v->n ? p + 1 : p] - v->pcm[p]) * fr;
            acc += smp * v->vol * (i == 0 ? vol_m * 0.5f : vol_s * 0.7f); v->pos += step;
        }
        if (acc > 32000) acc = 32000; if (acc < -32000) acc = -32000; o[f * 2] = o[f * 2 + 1] = (int16_t)acc;
    }
}
static void wiiu_audio_open(void) {
    SDL_AudioSpec w = { 0 }, got; w.freq = 48000; w.format = AUDIO_S16SYS; w.channels = 2; w.samples = 1024; w.callback = mix_cb;
    adev = SDL_OpenAudioDevice(NULL, 0, &w, &got, 0); if (adev) SDL_PauseAudioDevice(adev, 0); wlog("audio %s (%d Hz)", adev ? "ok" : "unavailable", adev ? got.freq : 0);
}
#endif
static uint32_t gettime(void) { return SDL_GetTicks(); }
uint64_t plat_time_ms(void) { return gettime(); }

bool plat_init(int argc, char **argv) {
    const char *script_s = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--script") && i + 1 < argc) script_s = argv[++i];
        else if (!strcmp(argv[i], "--font") && i + 1 < argc) fontpath = argv[++i];
        else if (!strcmp(argv[i], "--romfs") && i + 1 < argc) strncpy(romfs, argv[++i], 500);
        else if (!strcmp(argv[i], "--gfx") && i + 1 < argc) strncpy(gfxdir, argv[++i], 500);
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) strncpy(savedir, argv[++i], 500);
    }
#ifdef __WIIU__
    mkdir("fs:/vol/external01/wiiu", 0777); mkdir("fs:/vol/external01/wiiu/apps", 0777); mkdir(WIIU_SD, 0777); remove(WIIU_SD "/log.txt");
    for (int i = 0; WROOTS[i]; i++) { char t[600]; snprintf(t, sizeof t, "%s/gfx/bd_logo.png", WROOTS[i]); FILE *f = fopen(t, "rb"); if (f) { fclose(f); snprintf(romfs, sizeof romfs, "%s", WROOTS[i]); break; } }
    snprintf(gfxdir, sizeof gfxdir, "%s/gfx", romfs); snprintf(savedir, sizeof savedir, "%s/save", WIIU_SD);
    wlog("content root: %s", romfs);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { wlog("SDL_Init: %s", SDL_GetError()); return false; }
    static char fp[600]; snprintf(fp, sizeof fp, "%s/font.ttf", romfs); fontpath = fp;
#else
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { plat_log("SDL: %s", SDL_GetError()); return false; }
#endif
    TTF_Init();
    for (int i = 0; !fontpath && CANDS[i]; i++) { FILE *f = fopen(CANDS[i], "rb"); if (f) { fclose(f); fontpath = CANDS[i]; } }
#ifdef __WIIU__
    win = SDL_CreateWindow("Blossom Drop", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
    if (!win) { wlog("window: %s", SDL_GetError()); return false; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_GameControllerEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks() && npads < 8; i++) if (SDL_IsGameController(i)) pads[npads++] = SDL_GameControllerOpen(i);
    wlog("renderer %s, %d controller(s)", ren ? "ok" : "FAILED", npads);
    wiiu_audio_open();
#else
    win = SDL_CreateWindow("Our Spring Hours (desktop harness)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 400 * (script_s ? 1 : 2), 480 * (script_s ? 1 : 2), 0);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
#endif
    if (!ren) { plat_log("renderer: %s", SDL_GetError()); return false; }
    SDL_RenderSetLogicalSize(ren, 400, 480);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    scr[0] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 400, 240);
    scr[1] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 320, 240);
    mkdir(savedir, 0777);
    if (script_s) {
        char *d = strdup(script_s); script = calloc(8192, sizeof(char *));
        for (char *t = strtok(d, ","); t && nscript < 8192; t = strtok(NULL, ",")) script[nscript++] = t;
    }
    return true;
}
void plat_exit(void) { SDL_Quit(); }

static uint32_t keybit(const char *n) {
    static const struct { const char *n; uint32_t b; } T[] = { {"a",K_A},{"b",K_B},{"x",K_X},{"y",K_Y},{"l",K_L},{"r",K_R},{"start",K_START},{"select",K_SELECT},{"up",K_UP},{"down",K_DOWN},{"left",K_LEFT},{"right",K_RIGHT},{"zl",K_ZL},{"zr",K_ZR} };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(n, T[i].n)) return T[i].b;
    return 0;
}
static void save_shot(const char *path) {
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 400, 480, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, s->pixels, s->pitch);
    stbi_write_png(path, 400, 480, 4, s->pixels, s->pitch); SDL_FreeSurface(s);
}
static bool shot_pending; static char shot_name[256];

bool plat_frame_begin(void) {
    uint32_t prevh = in.held; bool pth = in.touch_held;
    SDL_Event e; while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit_req = true;
#ifdef __WIIU__
        else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION) { finger_x = e.tfinger.x; finger_y = e.tfinger.y; finger_down = true; }
        else if (e.type == SDL_FINGERUP) { finger_down = false; }
        else if (e.type == SDL_CONTROLLERDEVICEADDED && npads < 8) { SDL_GameController *g = SDL_GameControllerOpen(e.cdevice.which); if (g) pads[npads++] = g; }
        else if (e.type == SDL_CONTROLLERDEVICEREMOVED) { for (int i = 0; i < npads; i++) if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == e.cdevice.which) { SDL_GameControllerClose(pads[i]); pads[i] = pads[--npads]; break; } }
#endif
    }
    uint32_t held = 0; bool th = false; int tx = in.tx, ty = in.ty;
#ifdef __WIIU__
    static const struct { int b; uint32_t k; } MAP[] = { {SDL_CONTROLLER_BUTTON_A, K_A}, {SDL_CONTROLLER_BUTTON_B, K_B}, {SDL_CONTROLLER_BUTTON_X, K_X}, {SDL_CONTROLLER_BUTTON_Y, K_Y},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, K_L}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, K_R}, {SDL_CONTROLLER_BUTTON_START, K_START}, {SDL_CONTROLLER_BUTTON_BACK, K_SELECT},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, K_UP}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, K_DOWN}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT, K_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, K_RIGHT} };
    for (int p = 0; p < npads; p++) {
        for (unsigned i = 0; i < sizeof MAP / sizeof *MAP; i++) if (SDL_GameControllerGetButton(pads[p], MAP[i].b)) held |= MAP[i].k;
        int lx = SDL_GameControllerGetAxis(pads[p], SDL_CONTROLLER_AXIS_LEFTX), ly = SDL_GameControllerGetAxis(pads[p], SDL_CONTROLLER_AXIS_LEFTY);
        if (lx < -16000) held |= K_LEFT; if (lx > 16000) held |= K_RIGHT; if (ly < -16000) held |= K_UP; if (ly > 16000) held |= K_DOWN;
        if (SDL_GameControllerGetAxis(pads[p], SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) held |= K_ZL; if (SDL_GameControllerGetAxis(pads[p], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) held |= K_ZR;
    }
    if (finger_down) {   /* the GamePad shows a copy of the TV picture: the 400x480 game sits centred, scaled to the TV's height */
        int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); float sc = fminf((float)ow / 400, (float)oh / 480), cw = 400 * sc / ow;
        float lx = (finger_x - (1 - cw) / 2) / cw * 400, ly = finger_y * 480 - 240, lxb = lx - 40;
        if (lxb >= 0 && lxb < 320 && ly >= 0 && ly < 240) { th = true; tx = (int)lxb; ty = (int)ly; }
    }
#endif
    if (script) {
        if (waitf > 0) waitf--;
        else if (pendkey_hold > 0) { pendkey_hold--; if (pendkey_hold == 0) waitf = 1; held = scriptkeys; th = in.touch_held && pendkey_hold > 0 && (scriptkeys == 0); }
        else {
            scriptkeys = 0;
            if (spos >= nscript) quit_req = true;
            else {
                char *t = script[spos++];
                if (t[0] == 'w') waitf = atoi(t + 1);
                else if (!strncmp(t, "shot:", 5)) { shot_pending = true; strncpy(shot_name, t + 5, 255); waitf = 1; }
                else if (!strcmp(t, "quit")) quit_req = true;
                else if (t[0] == 't' && strchr(t, ':')) { tx = atoi(t + 1); ty = atoi(strchr(t, ':') + 1); th = true; pendkey_hold = 2; scriptkeys = 0; }
                else if (t[0] == 'd' && strchr(t, ':')) { /* drag: dX:Y start (held until next token) */ tx = atoi(t + 1); ty = atoi(strchr(t, ':') + 1); th = true; pendkey_hold = 1; }
                else { scriptkeys = keybit(t); held = scriptkeys; pendkey_hold = 2; }
            }
        }
    }
    in.down = held & ~prevh; in.up = prevh & ~held; in.held = held;
    in.touch_down = th && !pth; in.touch_up = !th && pth; in.touch_held = th;
    if (th) { in.dx = tx - in.tx; in.dy = ty - in.ty; in.tx = tx; in.ty = ty; if (!pth) in.dx = in.dy = 0; } else in.dx = in.dy = 0;
    SDL_SetRenderTarget(ren, scr[0]); SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_SetRenderTarget(ren, scr[1]); SDL_RenderClear(ren);
    cur = 0; SDL_SetRenderTarget(ren, scr[0]);
    return !quit_req;
}
void plat_frame_end(void) {
    SDL_SetRenderTarget(ren, NULL); SDL_SetRenderDrawColor(ren, 20, 20, 24, 255); SDL_RenderClear(ren);
    SDL_Rect a = { 0, 0, 400, 240 }, b = { 40, 240, 320, 240 };
    SDL_RenderCopy(ren, scr[0], NULL, &a); SDL_RenderCopy(ren, scr[1], NULL, &b);
    if (shot_pending) { save_shot(shot_name); shot_pending = false; plat_log("shot %s", shot_name); }
    SDL_RenderPresent(ren);
#ifndef __WIIU__
    if (!script || getenv("BD_REALTIME")) SDL_Delay(16);
#endif
}
void plat_target(int s) { cur = s; SDL_SetRenderTarget(ren, scr[s]); }
const Input *plat_input(void) { return &in; }

/* ---- images */
Img *plat_img_load(const char *name) {
    char p[1024]; snprintf(p, sizeof p, "%s/%s.png", gfxdir, name);
    int w, h, n; unsigned char *px = stbi_load(p, &w, &h, &n, 4); if (!px) return NULL;
    Img *im = calloc(1, sizeof *im); im->w = w; im->h = h;
    im->t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    SDL_UpdateTexture(im->t, NULL, px, w * 4); SDL_SetTextureBlendMode(im->t, SDL_BLENDMODE_BLEND);
    stbi_image_free(px); return im;
}
void plat_img_free(Img *im) { if (im) { SDL_DestroyTexture(im->t); free(im); } }
int plat_img_w(const Img *im) { return im->w; }
size_t plat_img_bytes(const Img *im) { (void)im; return 0; }
int plat_img_h(const Img *im) { return im->h; }
static void tint_set(SDL_Texture *t, uint32_t c) { SDL_SetTextureColorMod(t, c >> 24, (c >> 16) & 255, (c >> 8) & 255); SDL_SetTextureAlphaMod(t, c & 255); }
void plat_img_draw(const Img *im, float x, float y, float sx, float sy, float rot, uint32_t tint) {
    if (!im) return; tint_set(im->t, tint);
    SDL_FRect d = { x, y, im->w * fabsf(sx), im->h * fabsf(sy) };
    SDL_RendererFlip fl = (sx < 0 ? SDL_FLIP_HORIZONTAL : 0) | (sy < 0 ? SDL_FLIP_VERTICAL : 0);
    SDL_RenderCopyExF(ren, im->t, NULL, &d, rot * 180.0 / M_PI, NULL, fl);
}
void plat_img_draw_part(const Img *im, int sx, int sy, int sw, int sh, float x, float y, float w, float h, uint32_t tint) {
    if (!im) return; tint_set(im->t, tint);
    SDL_Rect s = { sx, sy, sw, sh }; SDL_FRect d = { x, y, w, h };
    SDL_RenderCopyF(ren, im->t, &s, &d);
}

/* ---- shapes */
static void setc(uint32_t c) { SDL_SetRenderDrawColor(ren, c >> 24, (c >> 16) & 255, (c >> 8) & 255, c & 255); }
void plat_rect(float x, float y, float w, float h, uint32_t c) { setc(c); SDL_FRect r = { x, y, w, h }; SDL_RenderFillRectF(ren, &r); }
void plat_rect_grad(float x, float y, float w, float h, uint32_t t, uint32_t b) {
    int n = (int)h; if (n < 1) return;
    for (int i = 0; i < n; i++) {
        float f = n > 1 ? (float)i / (n - 1) : 0; int ch[4];
        for (int k = 0; k < 4; k++) { int sh = 24 - k * 8; int a = (t >> sh) & 255, bb = (b >> sh) & 255; ch[k] = (int)(a + (bb - a) * f); }
        plat_rect(x, y + i, w, 1, RGBA(ch[0], ch[1], ch[2], ch[3]));
    }
}
void plat_circle(float cx, float cy, float r, uint32_t c) {
    setc(c);
    for (float y = -r; y <= r; y += 1) { float hw = sqrtf(fmaxf(0, r * r - y * y)); SDL_FRect q = { cx - hw, cy + y, hw * 2, 1 }; SDL_RenderFillRectF(ren, &q); }
}
void plat_ring(float cx, float cy, float r, float th, uint32_t c) {
    setc(c); int n = (int)(r * 6) + 12;
    for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n; SDL_FRect q = { cx + cosf(a) * (r - th / 2) - th / 2 + th / 2, cy + sinf(a) * (r - th / 2), th, th }; q.x -= th / 2; q.y -= th / 2; SDL_RenderFillRectF(ren, &q); }
}
void plat_line(float x0, float y0, float x1, float y1, float th, uint32_t c) {
    setc(c); float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); int n = (int)L + 1;
    for (int i = 0; i <= n; i++) { float f = (float)i / n; SDL_FRect q = { x0 + dx * f - th / 2, y0 + dy * f - th / 2, th, th }; SDL_RenderFillRectF(ren, &q); }
}
void plat_rrect(float x, float y, float w, float h, float r, uint32_t c) {
    if (r > h / 2) r = h / 2; if (r > w / 2) r = w / 2; setc(c);
    for (int i = 0; i < (int)ceilf(r); i++) {
        float dy = r - i - 0.5f, inset = r - sqrtf(fmaxf(0, r * r - dy * dy));
        SDL_FRect a = { x + inset, y + i, w - inset * 2, 1 }, b = { x + inset, y + h - 1 - i, w - inset * 2, 1 };
        SDL_RenderFillRectF(ren, &a); SDL_RenderFillRectF(ren, &b);
    }
    SDL_FRect m = { x, y + ceilf(r), w, h - 2 * ceilf(r) }; if (m.h > 0) SDL_RenderFillRectF(ren, &m);
}
void plat_rrect_line(float x, float y, float w, float h, float r, uint32_t c) {
    plat_rect(x + r, y, w - 2 * r, 1, c); plat_rect(x + r, y + h - 1, w - 2 * r, 1, c);
    plat_rect(x, y + r, 1, h - 2 * r, c); plat_rect(x + w - 1, y + r, 1, h - 2 * r, c);
    plat_line(x + 1, y + r, x + r, y + 1, 1, c); plat_line(x + w - 1, y + r, x + w - r, y + 1, 1, c);
    plat_line(x + 1, y + h - r, x + r, y + h - 1, 1, c); plat_line(x + w - 1, y + h - r, x + w - r, y + h - 1, 1, c);
}

/* ---- text (cached white renders, tinted at draw) */
#define TC 256
static struct { char *s; int size; SDL_Texture *t; int w, h; } tc[TC]; static int tcn;
static int tc_get(float size, const char *s) {
    int sz = (int)(size * 10);
    for (int i = 0; i < TC; i++) if (tc[i].s && tc[i].size == sz && !strcmp(tc[i].s, s)) return i;
    int i = tcn++ % TC; if (tc[i].s) { free(tc[i].s); SDL_DestroyTexture(tc[i].t); }
    TTF_Font *f = font(size); SDL_Color w = { 255, 255, 255, 255 };
    SDL_Surface *sf = TTF_RenderUTF8_Blended(f, *s ? s : " ", w);
    tc[i].s = strdup(s); tc[i].size = sz; tc[i].t = SDL_CreateTextureFromSurface(ren, sf); tc[i].w = sf->w; tc[i].h = sf->h; SDL_FreeSurface(sf);
    return i;
}
float plat_text_w(float size, const char *s) { if (!*s) return 0; int w, h; TTF_SizeUTF8(font(size), s, &w, &h); return (float)w; }
void plat_text(float x, float y, float size, uint32_t c, int fl, const char *s) {
    if (!*s) return; int i = tc_get(size, s); float w = (float)tc[i].w;
    if ((fl & 3) == T_CENTER) x -= w / 2; else if ((fl & 3) == T_RIGHT) x -= w;
    SDL_FRect d = { x, y, w, (float)tc[i].h };
    if (fl & T_SHADOW) { SDL_SetTextureColorMod(tc[i].t, 0, 0, 0); SDL_SetTextureAlphaMod(tc[i].t, (c & 255) * 3 / 5); SDL_FRect s2 = { x + 1, y + 1, w, d.h }; SDL_RenderCopyF(ren, tc[i].t, NULL, &s2); }
    tint_set(tc[i].t, c); SDL_RenderCopyF(ren, tc[i].t, NULL, &d);
}

/* ---- storage / assets */
bool plat_store_read(const char *n, char **d, size_t *len) {
    char p[1024]; snprintf(p, sizeof p, "%s/%s", savedir, n); FILE *f = fopen(p, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); *d = malloc(L + 1); fread(*d, 1, L, f); (*d)[L] = 0; *len = L; fclose(f); return true;
}
bool plat_store_write(const char *n, const char *d, size_t len) {
    char p[1024]; snprintf(p, sizeof p, "%s/%s", savedir, n); FILE *f = fopen(p, "wb"); if (!f) return false; fwrite(d, 1, len, f); fclose(f); return true;
}
void plat_store_remove(const char *n) { char p[1024]; snprintf(p, sizeof p, "%s/%s", savedir, n); remove(p); }
bool plat_asset_read(const char *n, char **d, size_t *len) {
    char p[1024]; snprintf(p, sizeof p, "%s/%s", romfs, n); FILE *f = fopen(p, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); *d = malloc(L + 1); fread(*d, 1, L, f); (*d)[L] = 0; *len = L; fclose(f); return true;
}
#ifdef __WIIU__
void plat_sfx(const char *name) {
    if (!adev) return; int16_t *pcm = NULL; size_t n = 0;
    for (int i = 0; i < nsfxc; i++) if (!strcmp(sfxc[i].name, name)) { pcm = sfxc[i].pcm; n = sfxc[i].n; }
    if (!pcm) { pcm = synth_sfx(name, &n); if (!pcm) return; if (nsfxc < 40) { sfxc[nsfxc].name = strdup(name); sfxc[nsfxc].pcm = pcm; sfxc[nsfxc].n = n; nsfxc++; } }
    SDL_LockAudioDevice(adev); static int next; Voice *v = &vox[next++ % NV]; v->pcm = pcm; v->n = n; v->pos = 0; v->loop = false; v->vol = 1; v->on = true; SDL_UnlockAudioDevice(adev);
}
void plat_music(const char *m) {
    if (!adev) return;
    if (!m) { SDL_LockAudioDevice(adev); mus.on = false; SDL_UnlockAudioDevice(adev); mood[0] = 0; return; }
    if (!strcmp(m, mood)) return; size_t n; int16_t *pcm = synth_music(m, &n); if (!pcm) return;
    SDL_LockAudioDevice(adev); int16_t *old = mus.pcm; mus.on = false; mus.pcm = pcm; mus.n = n; mus.pos = 0; mus.loop = true; mus.vol = 1; mus.on = true; SDL_UnlockAudioDevice(adev);
    free(old); snprintf(mood, 16, "%s", m);
}
void plat_set_volume(float m, float s) { vol_m = m; vol_s = s; }
#else
void plat_sfx(const char *n) { (void)n; }
void plat_music(const char *m) { (void)m; }
void plat_set_volume(float m, float s) { (void)m; (void)s; }
#endif

/* ===================================================================== online (desktop fakes)
 *   BD_PID=1001           this console's principal id (default 1001)      BD_NAME=Me
 *   BD_FRIENDS=2002:Ann,3003:Bo   the friend list (default: none)           BD_KBD=ABCDE   what the keyboard "types"
 *   HTTP goes through curl (must be installed).  BD_NONET=1 pretends Wi-Fi is off. */
#ifdef __WIIU__
bool plat_net_up(void) { return false; }   /* online play is not part of the Wii U port yet */
#else
bool plat_net_up(void) { return !getenv("BD_NONET"); }
#endif
int plat_friends(unsigned *myPid, char *myName, int myCap, Friend *out, int max) {
#ifdef __WIIU__
    (void)myPid; (void)myName; (void)myCap; (void)out; (void)max; return -1;
#else
    if (getenv("BD_NOFRD")) return -1;
    *myPid = getenv("BD_PID") ? (unsigned)atoi(getenv("BD_PID")) : 1001; snprintf(myName, myCap, "%s", getenv("BD_NAME") ? getenv("BD_NAME") : "Me");
    int n = 0; const char *f = getenv("BD_FRIENDS"); if (!f) return 0;
    char *cp = strdup(f), *tok = strtok(cp, ",");
    while (tok && n < max) { out[n].pid = (unsigned)atoi(tok); const char *c = strchr(tok, ':'); snprintf(out[n].name, 24, "%s", c ? c + 1 : "Friend"); n++; tok = strtok(NULL, ","); }
    free(cp); return n;
#endif
}
int plat_http_code; char plat_http_dbg[64];
int plat_http_post(const char *url, const char *body, int blen, char *out, int cap) {
#ifdef __WIIU__
    (void)url; (void)body; (void)blen; (void)out; (void)cap; return -5;
#else
    char path[64]; snprintf(path, sizeof path, "/tmp/bd_post_%d.txt", (int)getpid());
    FILE *f = fopen(path, "wb"); if (!f) return -4; fwrite(body, 1, blen, f); fclose(f);
    char cmd[700]; snprintf(cmd, sizeof cmd, "curl -s -m 6 -X POST --data-binary @%s '%s' 2>/dev/null", path, url);
    FILE *p = popen(cmd, "r"); if (!p) return -5; int n = (int)fread(out, 1, cap - 1, p); int rc = pclose(p); out[n > 0 ? n : 0] = 0; plat_http_code = (rc == 0 && n > 0) ? 200 : 0; return (rc == 0 && n > 0) ? n : -5;
#endif
}
static SDL_Thread *thr; static SDL_mutex *nmx;
struct TA { void (*fn)(void *); void *arg; }; static struct TA tas;
static int thr_main(void *p) { struct TA *a = p; a->fn(a->arg); return 0; }
bool plat_thread_start(void (*fn)(void *), void *arg) { if (thr) return false; tas.fn = fn; tas.arg = arg; thr = SDL_CreateThread(thr_main, "bd_net", &tas); return thr != NULL; }
void plat_thread_join(void) { if (thr) { SDL_WaitThread(thr, NULL); thr = NULL; } }
void plat_net_lock(void) { if (!nmx) nmx = SDL_CreateMutex(); SDL_LockMutex(nmx); }
void plat_net_unlock(void) { SDL_UnlockMutex(nmx); }
void plat_sleep_ms(int ms) { SDL_Delay((Uint32)ms); }
bool plat_kbd(const char *hint, char *out, int cap) { const char *k = getenv("BD_KBD"); if (!k || !*k) return false; snprintf(out, cap, "%s", k); return true; }
