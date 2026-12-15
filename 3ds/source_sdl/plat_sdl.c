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
#include <curl/curl.h>
#include <nn/ac/ac_c.h>
#ifndef BD_WIIU_MIRROR
/* Default build ("dual screen"): the TV shows the 3DS top screen and the GamePad shows the touch screen.  The SDL2 Wii U port can only
 * mirror one picture to both displays, so this build draws with SDL's software renderer into memory and puts the pixels on the two
 * displays itself through OSScreen (coreinit); input comes from VPAD (GamePad) and SDL (Pro Controller etc.), foreground handling from ProcUI.
 * -DBD_WIIU_MIRROR builds the older single-picture layout (SDL window, both screens on the TV, GamePad mirrors it). */
#define WIIU_DUAL 1
#include <coreinit/screen.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/cache.h>
#include <coreinit/foreground.h>
#include <proc_ui/procui.h>
#include <vpad/input.h>
#endif
/* Layout on the 1280x720 picture (the GamePad shows a copy of it): the 3DS top screen on the left at 1.7x, the touch screen on the right at 1.7x. */
#define W_SC 1.7f
#define W_AX 16
#define W_AY 164
#define W_BX 720
#define W_BY 164
static const char *WROOTS[] = { "fs:/vol/content", "/vol/content", "romfs:", WIIU_SD "/content", NULL };
static SDL_GameController *pads[8]; static int npads; static SDL_AudioDeviceID adev;
static float finger_x, finger_y; static bool finger_down;
#ifdef WIIU_DUAL
/* Frame buffers: what OSScreen gives us is a linear 32-bit picture whose row pitch we measure at start-up (see fb_cal). */
typedef struct { void *mem; uint32_t size; uint32_t *base; int pitch, w, h; bool ok; } Fb;
static Fb fbtv = { .w = 1280, .h = 720 }, fbdr = { .w = 854, .h = 480 };
static bool pad_seen;
#define DR_MX 107   /* the touch screen is shown 2x (640x480) in the middle of the 854x480 GamePad */
#define TV_MX 40    /* the top screen is shown 3x (1200x720) in the middle of the 1280x720 TV */
static bool ps_released;
static bool wiiu_video_init(void);
static void wiiu_present(void);
#endif
#if defined(__WIIU__) && !defined(WIIU_DUAL)
static void wiiu_compose(void);
#endif
static int net_state;   /* 0 = not tried, 1 = connected, -1 = no network (set by plat_net_up) */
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
#ifdef WIIU_DUAL
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { wlog("SDL_Init: %s", SDL_GetError()); return false; }
    ProcUIInit(OSSavesDone_ReadyToRelease); VPADInit();
#else
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { wlog("SDL_Init: %s", SDL_GetError()); return false; }
#endif
    static char fp[600]; snprintf(fp, sizeof fp, "%s/font.ttf", romfs); fontpath = fp;
#else
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { plat_log("SDL: %s", SDL_GetError()); return false; }
#endif
    TTF_Init();
    for (int i = 0; !fontpath && CANDS[i]; i++) { FILE *f = fopen(CANDS[i], "rb"); if (f) { fclose(f); fontpath = CANDS[i]; } }
#ifdef WIIU_DUAL
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    { SDL_Surface *dummy = SDL_CreateRGBSurfaceWithFormat(0, 16, 16, 32, SDL_PIXELFORMAT_RGBA32); ren = dummy ? SDL_CreateSoftwareRenderer(dummy) : NULL; }
    SDL_GameControllerEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks() && npads < 8; i++) if (SDL_IsGameController(i)) pads[npads++] = SDL_GameControllerOpen(i);
    wlog("build dual-screen %s %s; software renderer %s, %d controller(s)", __DATE__, __TIME__, ren ? "ok" : "FAILED", npads);
    wiiu_audio_open();
#elif defined(__WIIU__)
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    win = SDL_CreateWindow("Blossom Drop", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
    if (!win) { wlog("window: %s", SDL_GetError()); return false; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_GameControllerEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks() && npads < 8; i++) if (SDL_IsGameController(i)) pads[npads++] = SDL_GameControllerOpen(i);
    wlog("build mirror %s %s; renderer %s, %d controller(s)", __DATE__, __TIME__, ren ? "ok" : "FAILED", npads);
    wiiu_audio_open();
#else
    win = SDL_CreateWindow("Our Spring Hours (desktop harness)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 400 * (script_s ? 1 : 2), 480 * (script_s ? 1 : 2), 0);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
#endif
    if (!ren) { plat_log("renderer: %s", SDL_GetError()); return false; }
#ifdef WIIU_DUAL
    /* drawing targets are textures; no window, so no logical size */
#elif defined(__WIIU__)
    SDL_RenderSetLogicalSize(ren, 1280, 720);
#else
    SDL_RenderSetLogicalSize(ren, 400, 480);
#endif
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    scr[0] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 400, 240);
    scr[1] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 320, 240);
    mkdir(savedir, 0777);
#ifdef WIIU_DUAL
    if (!wiiu_video_init()) { wlog("OSScreen setup failed"); return false; }
#endif
    if (script_s) {
        char *d = strdup(script_s); script = calloc(8192, sizeof(char *));
        for (char *t = strtok(d, ","); t && nscript < 8192; t = strtok(NULL, ",")) script[nscript++] = t;
    }
    return true;
}
void plat_exit(void) {
#ifdef WIIU_DUAL
    ProcUIShutdown();
#endif
    SDL_Quit();
}

static uint32_t keybit(const char *n) {
    static const struct { const char *n; uint32_t b; } T[] = { {"a",K_A},{"b",K_B},{"x",K_X},{"y",K_Y},{"l",K_L},{"r",K_R},{"start",K_START},{"select",K_SELECT},{"up",K_UP},{"down",K_DOWN},{"left",K_LEFT},{"right",K_RIGHT},{"zl",K_ZL},{"zr",K_ZR} };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(n, T[i].n)) return T[i].b;
    return 0;
}
static void save_shot(const char *path) {
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, s->pixels, s->pitch);
    stbi_write_png(path, w, h, 4, s->pixels, s->pitch); SDL_FreeSurface(s);
}
static bool shot_pending; static char shot_name[256];

bool plat_frame_begin(void) {
    uint32_t prevh = in.held; bool pth = in.touch_held;
#ifdef WIIU_DUAL
    for (;;) {   /* HOME menu / exit: ProcUI tells us when we lose or regain the screen (blocks while we are in the background) */
        ProcUIStatus ps = ProcUIProcessMessages(TRUE);
        if (ps == PROCUI_STATUS_EXITING) { quit_req = true; break; }
        else if (ps == PROCUI_STATUS_RELEASE_FOREGROUND) { ps_released = true; ProcUIDrawDoneRelease(); continue; }
        else if (ps == PROCUI_STATUS_IN_FOREGROUND) { if (ps_released) { ps_released = false; wiiu_video_init(); } break; }
        else break;
    }
#endif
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
#ifdef WIIU_DUAL
    {   /* GamePad: buttons, left stick and the touch screen (calibrated to 854x480; the touch screen is drawn 2x at DR_MX) */
        VPADStatus vs; VPADReadError ve = VPAD_READ_SUCCESS;
        if (VPADRead(VPAD_CHAN_0, &vs, 1, &ve) > 0 && ve == VPAD_READ_SUCCESS) {
            pad_seen = true;
            static const struct { uint32_t b, k; } VM[] = { {VPAD_BUTTON_A, K_A}, {VPAD_BUTTON_B, K_B}, {VPAD_BUTTON_X, K_X}, {VPAD_BUTTON_Y, K_Y}, {VPAD_BUTTON_L, K_L}, {VPAD_BUTTON_R, K_R},
                {VPAD_BUTTON_PLUS, K_START}, {VPAD_BUTTON_MINUS, K_SELECT}, {VPAD_BUTTON_UP, K_UP}, {VPAD_BUTTON_DOWN, K_DOWN}, {VPAD_BUTTON_LEFT, K_LEFT}, {VPAD_BUTTON_RIGHT, K_RIGHT}, {VPAD_BUTTON_ZL, K_ZL}, {VPAD_BUTTON_ZR, K_ZR} };
            for (unsigned i = 0; i < sizeof VM / sizeof *VM; i++) if (vs.hold & VM[i].b) held |= VM[i].k;
            if (vs.leftStick.x < -0.5f) held |= K_LEFT; if (vs.leftStick.x > 0.5f) held |= K_RIGHT; if (vs.leftStick.y > 0.5f) held |= K_UP; if (vs.leftStick.y < -0.5f) held |= K_DOWN;
            if (vs.tpNormal.touched) {
                VPADTouchData cal; VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &cal, &vs.tpNormal);
                float lx = ((float)cal.x - DR_MX) / 2.0f, ly = (float)cal.y / 2.0f;
                if (lx >= 0 && lx < 320 && ly >= 0 && ly < 240) { th = true; tx = (int)lx; ty = (int)ly; }
            }
        }
    }
#else
    if (finger_down) {   /* the GamePad shows a copy of the whole 1280x720 picture; the touch screen sits at (W_BX, W_BY) at W_SC x */
        float lx = (finger_x * 1280 - W_BX) / W_SC, ly = (finger_y * 720 - W_BY) / W_SC;
        if (lx >= 0 && lx < 320 && ly >= 0 && ly < 240) { th = true; tx = (int)lx; ty = (int)ly; }
    }
#endif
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
#ifdef WIIU_DUAL
    wiiu_present();
    return;
#endif
    SDL_SetRenderTarget(ren, NULL); SDL_SetRenderDrawColor(ren, 20, 20, 24, 255); SDL_RenderClear(ren);
#if defined(__WIIU__) && !defined(WIIU_DUAL)
    wiiu_compose();
#else
    SDL_Rect a = { 0, 0, 400, 240 }, b = { 40, 240, 320, 240 };
    SDL_RenderCopy(ren, scr[0], NULL, &a); SDL_RenderCopy(ren, scr[1], NULL, &b);
#endif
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

#if defined(__WIIU__) && !defined(WIIU_DUAL)
/* Wii U screen: a pink backdrop with drifting petals, a header with the logo, the two 3DS screens in frames and a footer with the controls. */
static void wiiu_compose(void) {
    static Img *logo; static bool tried; if (!tried) { logo = plat_img_load("bd_logo"); tried = true; }
    float t = SDL_GetTicks() / 1000.0f;
    plat_rect_grad(0, 0, 1280, 720, RGB(255, 196, 218), RGB(176, 120, 200));
    for (int i = 0; i < 14; i++) { float x = fmodf(i * 211 + t * (12 + i % 5 * 4), 1380) - 50, y = fmodf(i * 97 + t * (20 + i % 4 * 8), 800) - 40; plat_circle(x, y, 26 + (i % 4) * 14, RGBA(255, 255, 255, 26)); }
    if (logo) plat_img_draw(logo, 36, 2, 0.66f, 0.66f, 0, RGB(255, 255, 255));
    plat_text(206, 32, 58, RGB(255, 255, 255), T_SHADOW, "Blossom Drop"); plat_text(208, 98, 24, RGB(255, 240, 248), T_SHADOW, "Wii U Edition  -  made by CodyMKW");
    plat_rrect(W_AX - 8, W_AY - 8, 400 * W_SC + 16, 240 * W_SC + 16, 20, RGBA(60, 20, 70, 150)); plat_rrect(W_BX - 8, W_BY - 8, 320 * W_SC + 16, 240 * W_SC + 16, 20, RGBA(60, 20, 70, 150));
    SDL_FRect a = { W_AX, W_AY, 400 * W_SC, 240 * W_SC }, b = { W_BX, W_BY, 320 * W_SC, 240 * W_SC };
    SDL_RenderCopyF(ren, scr[0], NULL, &a); SDL_RenderCopyF(ren, scr[1], NULL, &b);
    plat_text(W_AX + 400 * W_SC / 2, W_AY + 240 * W_SC + 18, 20, RGB(255, 255, 255), T_CENTER | T_SHADOW, "Top screen");
    plat_text(W_BX + 320 * W_SC / 2, W_BY + 240 * W_SC + 18, 20, RGB(255, 255, 255), T_CENTER | T_SHADOW, "Touch screen  -  tap it on the GamePad");
    plat_rrect(16, 650, 1248, 52, 16, RGBA(60, 20, 70, 140));
    plat_text(640, 662, 24, RGB(255, 240, 248), T_CENTER, "A / B / X / Y   Buttons     D-pad or Left stick   Move     L / R   Shoulders     +   Start     -   Select");
}
#endif

#ifdef WIIU_DUAL
/* ---- Wii U dual-screen output.  OSScreen hands out one linear 32-bit buffer per display; we find where pixel (x,y) lives by plotting two
 * marker pixels with OSScreenPutPixelEx and searching the buffer (so we never have to guess the row pitch), then write our pictures straight in. */
static bool fb_find(int id, Fb *f) {
    uint32_t *m = (uint32_t *)f->mem; size_t nw = f->size / 4, a = (size_t)-1, b = (size_t)-1;
    OSScreenPutPixelEx((OSScreenID)id, 100, 2, 0x5A6B7C00); OSScreenPutPixelEx((OSScreenID)id, 3, 7, 0x6B7C8D00);
    for (size_t i = 0; i < nw && (a == (size_t)-1 || b == (size_t)-1); i++) {
        uint32_t v = m[i] & 0xFFFFFF00u;
        if (v == 0x5A6B7C00u && a == (size_t)-1) a = i; else if (v == 0x6B7C8D00u && b == (size_t)-1) b = i;
    }
    f->ok = false; if (a == (size_t)-1 || b == (size_t)-1 || b <= a) return false;
    size_t d = b - a + 97; if (d % 5) return false;
    int pitch = (int)(d / 5); if (pitch < f->w || pitch > f->w + 1024 || a < (size_t)(2 * pitch + 100)) return false;
    size_t off = a - (size_t)(2 * pitch + 100); if (off + (size_t)pitch * f->h > nw) return false;
    f->base = m + off; f->pitch = pitch; f->ok = true; return true;
}
static void fb_attach(int id, Fb *f) {
    OSScreenSetBufferEx((OSScreenID)id, f->mem); OSScreenEnableEx((OSScreenID)id, TRUE);
    bool ok = fb_find(id, f); wlog("screen %d: %s (size %u, pitch %d)", id, ok ? "direct" : "pixel-by-pixel fallback", (unsigned)f->size, f->ok ? f->pitch : 0);
}
/* ---- the Wii U "chrome": everything around the two 3DS screens is drawn by us, so each display gets its own layout.
 *   Console layout (default): TV = a framed 2x top screen on the left, the touch screen mirrored beside it for anyone watching, a status panel, header and footer.
 *   Theater layout (ZL+ZR toggles): TV = the top screen at 3x, full height.
 *   GamePad: the touch screen at 2x in the middle, title/status on the left, controls on the right.  Petals drift over the chrome on both. */
static SDL_Texture *t_tv, *t_dr, *bg_con, *bg_thr, *bg_pad; static int tv_layout, bg_sig = -1;
typedef struct { float x, y, v, ph, s; } Petal; static Petal pet[16];
static void chrome_draw_status(float x, float y, bool tv) {
    int on = net_state > 0;
    plat_circle(x + 5, y + 9, 5, on ? RGB(120, 220, 150) : RGB(240, 150, 150)); plat_text(x + 16, y, 14, RGB(255, 255, 255), tv ? T_LEFT | T_SHADOW : T_LEFT, on ? "Online" : "Offline");
    plat_circle(x + 5, y + 31, 5, npads > 0 || pad_seen ? RGB(120, 220, 150) : RGB(200, 200, 200)); plat_text(x + 16, y + 22, 14, RGB(255, 255, 255), tv ? T_LEFT | T_SHADOW : T_LEFT, npads > 0 ? "Controller + GamePad" : "GamePad");
}
static void chrome_build(void) {
    static Img *logo; static bool tried; if (!tried) { logo = plat_img_load("bd_logo"); tried = true; }
    /* TV, console layout */
    SDL_SetRenderTarget(ren, bg_con); plat_rect_grad(0, 0, 1280, 720, RGB(255, 200, 222), RGB(150, 104, 190));
    plat_circle(1180, 60, 150, RGBA(255, 255, 255, 28)); plat_circle(90, 690, 190, RGBA(255, 255, 255, 22)); plat_circle(640, 760, 260, RGBA(120, 60, 160, 40));
    plat_rrect(0, 0, 1280, 84, 0, RGBA(60, 28, 84, 200)); if (logo) plat_img_draw(logo, 22, 4, 0.30f, 0.30f, 0, RGB(255, 255, 255));
    plat_text(1256, 22, 30, RGB(255, 255, 255), T_RIGHT | T_SHADOW, "Wii U Edition");
    plat_rrect(18, 102, 816, 496, 20, RGBA(40, 20, 60, 230)); plat_rrect(18, 102, 816, 496, 20, RGBA(255, 255, 255, 30)); plat_rrect_line(18, 102, 816, 496, 20, RGB(255, 170, 205));
    plat_text(426, 606, 14, RGB(255, 240, 248), T_CENTER | T_SHADOW, "TOP SCREEN");
    plat_rrect(858, 102, 404, 340, 20, RGBA(40, 20, 60, 220)); plat_rrect_line(858, 102, 404, 340, 20, RGB(190, 150, 235));
    plat_text(1060, 112, 14, RGB(255, 240, 248), T_CENTER, "GAMEPAD VIEW");
    plat_rrect(858, 460, 404, 138, 20, RGBA(255, 255, 255, 70)); plat_text(878, 472, 15, RGB(255, 255, 255), T_LEFT | T_SHADOW, "Status"); chrome_draw_status(878, 500, true);
    plat_rrect(0, 640, 1280, 80, 0, RGBA(60, 28, 84, 200));
    plat_text(40, 656, 18, RGB(255, 240, 248), T_LEFT, "D-pad / stick  Move      A  Select      B  Back      L R  Shoulders      +  Start      -  Select      ZL+ZR  Layout");
    plat_text(40, 684, 14, RGB(230, 205, 245), T_LEFT, "Play with the GamePad touch screen or any controller  -  Online with room codes, cross-play with 3DS and web");
    /* TV, theater layout */
    SDL_SetRenderTarget(ren, bg_thr); plat_rect_grad(0, 0, 1280, 720, RGB(255, 196, 218), RGB(176, 120, 200));
    for (int i = 0; i < 9; i++) { float y = 40 + i * 82; plat_circle(i % 2 ? 14 : 1266, y, 22 + (i % 3) * 6, RGBA(255, 255, 255, 60)); plat_circle(i % 2 ? 30 : 1250, y + 40, 10, RGBA(255, 255, 255, 40)); }
    /* GamePad */
    SDL_SetRenderTarget(ren, bg_pad); plat_rect_grad(0, 0, 854, 480, RGB(255, 200, 222), RGB(150, 100, 190));
    plat_rrect(0, 0, 107, 480, 0, RGBA(60, 28, 84, 70)); plat_rrect(747, 0, 107, 480, 0, RGBA(60, 28, 84, 70));
    if (logo) plat_img_draw(logo, 8, 8, 0.40f, 0.40f, 0, RGB(255, 255, 255));
    plat_text(53, 114, 15, RGB(255, 255, 255), T_CENTER | T_SHADOW, "Blossom Drop"); plat_text(53, 134, 11, RGB(255, 240, 248), T_CENTER, "Wii U Edition");
    chrome_draw_status(10, 330, false);
    plat_text(53, 400, 11, RGB(255, 240, 248), T_CENTER, "TOUCH SCREEN"); plat_text(53, 414, 10, RGB(255, 240, 248), T_CENTER, "tap to play >");
    static const char *H[] = { "D-pad", "Move", "A  B", "Select / Back", "X  Y", "Actions", "L  R", "Shoulders", "+  -", "Start / Select" };
    for (int i = 0; i < 5; i++) { plat_text(854 - 53, 50 + i * 62, 14, RGB(255, 255, 255), T_CENTER | T_SHADOW, H[i * 2]); plat_text(854 - 53, 70 + i * 62, 10, RGB(255, 240, 248), T_CENTER, H[i * 2 + 1]); }
    plat_text(854 - 53, 440, 10, RGB(255, 240, 248), T_CENTER, "ZL+ZR: TV layout");
    SDL_SetRenderTarget(ren, scr[0]); cur = 0; bg_sig = (net_state > 0) * 2 + (npads > 0) * 4 + pad_seen;
}
static void fb_backdrops(void) {
    t_tv = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 1280, 720); t_dr = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 854, 480);
    bg_con = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 1280, 720); bg_thr = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 1280, 720);
    bg_pad = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 854, 480);
    for (int i = 0; i < 16; i++) { pet[i].x = (float)((i * 197) % 1280); pet[i].y = (float)((i * 89) % 720); pet[i].v = 0.6f + (i % 5) * 0.25f; pet[i].ph = (float)i; pet[i].s = 4 + (i % 4); }
    chrome_build();
}
static bool wiiu_video_init(void) {
    static bool first = true;
    OSScreenInit();
    if (first) {
        first = false; fbtv.size = OSScreenGetBufferSizeEx(SCREEN_TV); fbdr.size = OSScreenGetBufferSizeEx(SCREEN_DRC);
        fbtv.mem = MEMAllocFromDefaultHeapEx(fbtv.size, 0x100); fbdr.mem = MEMAllocFromDefaultHeapEx(fbdr.size, 0x100);
        if (!fbtv.mem || !fbdr.mem) { wlog("out of memory for the screens"); return false; }
        memset(fbtv.mem, 0, fbtv.size); memset(fbdr.mem, 0, fbdr.size);
        fb_backdrops(); if (!t_tv || !t_dr || !bg_con || !bg_thr || !bg_pad) { wlog("textures failed: %s", SDL_GetError()); return false; }
    }
    DCFlushRange(fbtv.mem, fbtv.size); DCFlushRange(fbdr.mem, fbdr.size);
    fb_attach(SCREEN_TV, &fbtv); fb_attach(SCREEN_DRC, &fbdr);
    return true;
}
static void petals(float w, float h, uint32_t col) {
    for (int i = 0; i < 16; i++) {
        Petal *p = &pet[i]; p->y += p->v; p->ph += 0.03f; if (p->y > h + 10) { p->y = -10; p->x = (float)((i * 211 + (int)(p->ph * 100)) % (int)w); }
        plat_circle(fmodf(p->x + sinf(p->ph) * 18, w), p->y, p->s * (w > 900 ? 1.0f : 0.8f), col);
    }
}
static void wiiu_present(void) {
    static uint32_t t0, prevz; static uint32_t stage[1280 * 720];
    if (bg_sig != (net_state > 0) * 2 + (npads > 0) * 4 + pad_seen) chrome_build();
    uint32_t z = in.held & (K_ZL | K_ZR); if (z == (K_ZL | K_ZR) && prevz != z) tv_layout ^= 1; prevz = z;
    /* TV */
    SDL_SetRenderTarget(ren, t_tv); SDL_RenderCopy(ren, tv_layout ? bg_thr : bg_con, NULL, NULL);
    SDL_Rect a, b;
    if (tv_layout) { a = (SDL_Rect){ TV_MX, 0, 1200, 720 }; SDL_RenderCopy(ren, scr[0], NULL, &a); }
    else { petals(1280, 640, RGBA(255, 255, 255, 120)); a = (SDL_Rect){ 26, 110, 800, 480 }; SDL_RenderCopy(ren, scr[0], NULL, &a); b = (SDL_Rect){ 900, 140, 320, 240 }; SDL_RenderCopy(ren, scr[1], NULL, &b); }
    /* GamePad */
    SDL_SetRenderTarget(ren, t_dr); SDL_RenderCopy(ren, bg_pad, NULL, NULL); petals(854, 480, RGBA(255, 255, 255, 110));
    a = (SDL_Rect){ DR_MX, 0, 640, 480 }; SDL_RenderCopy(ren, scr[1], NULL, &a);
    /* get both pictures into OSScreen's memory (OSScreen may hand back the other half of its buffer after a flip: re-check where pixel (3,7) lives) */
    Fb *fs[2] = { &fbtv, &fbdr }; static const int ids[2] = { SCREEN_TV, SCREEN_DRC }; SDL_Texture *ts[2] = { t_tv, t_dr };
    for (int i = 0; i < 2; i++) {
        Fb *f = fs[i]; if (f->ok) { OSScreenPutPixelEx((OSScreenID)ids[i], 3, 7, 0x6B7C8D00); if ((f->base[7 * f->pitch + 3] & 0xFFFFFF00u) != 0x6B7C8D00u) fb_find(ids[i], f); }
        SDL_SetRenderTarget(ren, ts[i]);
        if (f->ok) SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, f->base, f->pitch * 4);
        else { SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, stage, f->w * 4); for (int y = 0; y < f->h; y++) for (int x = 0; x < f->w; x++) OSScreenPutPixelEx((OSScreenID)ids[i], x, y, stage[y * f->w + x]); }
    }
    DCFlushRange(fbtv.mem, fbtv.size); DCFlushRange(fbdr.mem, fbdr.size);
    OSScreenFlipBuffersEx(SCREEN_TV); OSScreenFlipBuffersEx(SCREEN_DRC);
    SDL_SetRenderTarget(ren, scr[0]); cur = 0;
    uint32_t now = SDL_GetTicks(); if (now - t0 < 16) SDL_Delay(16 - (now - t0)); t0 = SDL_GetTicks();
}
#endif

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
bool plat_net_up(void) {
    if (!net_state) {
        net_state = -1;
        if (NNResult_IsSuccess(ACInitialize())) {
            ACConfigId id; BOOL ok = FALSE; ACIsApplicationConnected(&ok);
            if (!ok && NNResult_IsSuccess(ACGetStartupId(&id))) { ACConnectWithConfigId(id); ACIsApplicationConnected(&ok); }
            net_state = ok ? 1 : -1; wlog("network: %s", ok ? "connected" : "no connection");
        } else wlog("network: ACInitialize failed");
        if (net_state > 0) curl_global_init(CURL_GLOBAL_DEFAULT);
    }
    return net_state > 0;
}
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
#ifdef __WIIU__
static size_t wiiu_sink(char *p, size_t sz, size_t nm, void *u) { struct { char *o; int cap, n; } *k = u; size_t n = sz * nm; if ((int)n > k->cap - k->n) n = (size_t)(k->cap - k->n); memcpy(k->o + k->n, p, n); k->n += (int)n; return sz * nm; }
#endif
int plat_http_post(const char *url, const char *body, int blen, char *out, int cap) {
#ifdef __WIIU__
    struct Sink { char *o; int cap, n; } sk = { out, cap - 1, 0 };
    CURL *c = curl_easy_init(); if (!c) return -5;
    struct curl_slist *h = curl_slist_append(NULL, "Content-Type: text/plain");
    curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_HTTPHEADER, h); curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, body); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)blen);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 6L); curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 5L); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, wiiu_sink); curl_easy_setopt(c, CURLOPT_WRITEDATA, &sk);
    CURLcode rc = curl_easy_perform(c); long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(h); curl_easy_cleanup(c); out[sk.n] = 0; plat_http_code = (int)code; snprintf(plat_http_dbg, sizeof plat_http_dbg, "curl %d", (int)rc);
    return (rc == CURLE_OK && code == 200 && sk.n > 0) ? sk.n : -5;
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
#ifdef __WIIU__
/* On-screen keyboard (A-Z, 0-9): touch the keys or use the D-pad + A; B = delete, + = OK, - = cancel. */
bool plat_kbd(const char *hint, char *out, int cap) {
    static const char *KEYS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; char buf[24]; int len = 0, sel = 0; buf[0] = 0; if (cap > 23) cap = 23;
    for (;;) {
        plat_frame_end(); if (!plat_frame_begin()) return false;
        const Input *i = plat_input(); int nk = 36;
        if (i->down & K_LEFT) sel = (sel + nk + 35) % 37; if (i->down & K_RIGHT) sel = (sel + 1) % 37;
        if (i->down & K_UP) sel = sel >= 10 ? sel - 10 : sel; if (i->down & K_DOWN) sel = sel + 10 < 36 ? sel + 10 : (sel < 36 ? 36 : sel);
        int pick = -1; if (i->down & K_A) pick = sel;
        for (int k = 0; k < 36; k++) { int x = 10 + (k % 10) * 30, y = 52 + (k / 10) * 36; if (i->touch_down && i->tx >= x && i->tx < x + 28 && i->ty >= y && i->ty < y + 32) { pick = k; sel = k; } }
        if (pick >= 0 && pick < 36 && len < cap - 1) { buf[len++] = KEYS[pick]; buf[len] = 0; plat_sfx("tap"); }
        bool del = (i->down & K_B) != 0, ok = (i->down & K_START) != 0, cancel = (i->down & K_SELECT) != 0;
        if (pick == 36) ok = true;
        if (i->touch_down && i->ty >= 190) { if (i->tx < 100) del = true; else if (i->tx < 210) cancel = true; else ok = true; }
        if (del && len > 0) buf[--len] = 0;
        if (cancel) return false; if (ok && len > 0) { snprintf(out, cap, "%s", buf); return true; }
        plat_target(0); plat_rect_grad(0, 0, 400, 240, RGB(255, 226, 236), RGB(255, 170, 200));
        plat_text(200, 40, 18, RGB(92, 44, 78), T_CENTER, hint); plat_rrect(90, 90, 220, 54, 14, RGBA(255, 255, 255, 220));
        plat_text(200, 100, 34, RGB(92, 44, 78), T_CENTER, buf[0] ? buf : "_"); plat_text(200, 170, 14, RGB(120, 60, 100), T_CENTER, "A: type   B: delete   +: OK   -: cancel");
        plat_target(1); plat_rect_grad(0, 0, 320, 240, RGB(70, 40, 90), RGB(40, 20, 60));
        for (int k = 0; k < 36; k++) { int x = 10 + (k % 10) * 30, y = 52 + (k / 10) * 36; plat_rrect(x, y, 28, 32, 8, k == sel ? RGB(255, 143, 180) : RGBA(255, 255, 255, 60)); char c[2] = { KEYS[k], 0 }; plat_text(x + 14, y + 6, 20, RGB(255, 255, 255), T_CENTER, c); }
        plat_rrect(10, 196, 90, 32, 8, RGBA(255, 255, 255, 60)); plat_text(55, 202, 16, RGB(255, 255, 255), T_CENTER, "Delete");
        plat_rrect(115, 196, 90, 32, 8, RGBA(255, 255, 255, 60)); plat_text(160, 202, 16, RGB(255, 255, 255), T_CENTER, "Cancel");
        plat_rrect(220, 196, 90, 32, 8, sel == 36 ? RGB(255, 143, 180) : RGB(120, 200, 140)); plat_text(265, 202, 16, RGB(255, 255, 255), T_CENTER, "OK");
    }
}
#else
bool plat_kbd(const char *hint, char *out, int cap) { const char *k = getenv("BD_KBD"); if (!k || !*k) return false; snprintf(out, cap, "%s", k); return true; }
#endif
