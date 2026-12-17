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

#if defined(__WIIU__) && !defined(BD_WIIU_MIRROR) && !defined(WIIU_DUAL)
#define WIIU_DUAL 1
#endif
#ifdef WIIU_DUAL
typedef struct { uint8_t *px; int w, h, pitch; } Surf;   /* RGBA bytes, pitch in bytes; also used straight on the OSScreen buffers */
static Surf scr[2], *tgt; static int cur = 0;
#ifdef WIIU_DUAL
#define WIIU_OPEN_PAD(i) open_pad(i)
#define SKIPDRAW if (!tgt) return;   /* a skipped frame draws nothing: the game still calls us, so bail out before any geometry or text work */
static uint64_t prof_fill, prof_blit, prof_text, prof_load;   /* ticks spent per drawing category, printed in the perf line */
static bool skip_now; static uint64_t gb_t;   /* gb_t: when the game started drawing this frame */   /* this frame is not drawn (the console is behind the 60 Hz game clock) */
#endif
#else
#define SKIPDRAW
#define WIIU_OPEN_PAD(i) do { SDL_GameController *g_ = SDL_GameControllerOpen(i); if (g_) pads[npads++] = g_; } while (0)
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *scr[2]; static int cur = 0;
#endif
static Input in; static char romfs[512] = "3ds/romfs", gfxdir[512] = "3ds/build/gfx", savedir[512] = "save_test";
static char **script; static int nscript, spos, waitf, pendkey_hold; static uint32_t scriptkeys; static bool quit_req;
static const char *shotpath;
#ifdef WIIU_DUAL
struct Img { uint8_t *px; int w, h; };
#else
struct Img { SDL_Texture *t; int w, h; };
#endif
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
#include <coreinit/memheap.h>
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
typedef struct { void *mem; uint32_t size; uint32_t *base; int pitch, w, h; bool ok; uint32_t *cand[2]; unsigned gen[2]; int nc; } Fb;   /* cand: the (up to) two buffer halves OSScreen alternates between; gen: which backdrop version each half holds */
static unsigned bg_gen = 1; 
static Fb fbtv = { .w = 1280, .h = 720 }, fbdr = { .w = 854, .h = 480 };
static bool pad_seen;
#define DR_MX 107   /* the touch screen is shown 2x (640x480) in the middle of the 854x480 GamePad */
#define TV_MX 40    /* the top screen is shown 3x (1200x720) in the middle of the 1280x720 TV */
static void wlog(const char *f, ...); static void fb_attach(int id, Fb *f); static bool ps_released;
/* Pressing HOME: OSScreen has to be shut down before the screen is released (without that the console crashes), and started again on return. Afterwards the HOME menu
 * was drawn black, so there are two levels, tried in this order. If the app crashes while HOME is handled (a "home_try" marker is left behind), the next start
 * moves on to the next level and remembers it (home_level file in the save folder):
 *   1  OSScreenShutdown, then switch the TV and GamePad outputs back on through GX2 so the HOME menu can draw
 *   2  OSScreenShutdown only (HOME menu works but can be invisible) */
extern void wiiu_gx2init(void *attr) __asm__("GX2Init");
extern void wiiu_gx2shutdown(void) __asm__("GX2Shutdown");
extern void wiiu_gx2tv(int on) __asm__("GX2SetTVEnable");
extern void wiiu_gx2drc(int on) __asm__("GX2SetDRCEnable");
static int home_level = 1;
static void home_setup(void) {
    char hp[600]; snprintf(hp, sizeof hp, "%s/home_try", savedir); FILE *f = fopen(hp, "rb");
    char *d; size_t l; if (plat_store_read("home_lvl", &d, &l)) { if (l > 0 && d[0] >= '1' && d[0] <= '2') home_level = d[0] - '0'; free(d); }
    if (f) { fclose(f); remove(hp); if (home_level < 2) home_level++; char v[2] = { (char)('0' + home_level), 0 }; plat_store_write("home_lvl", v, 1); wlog("HOME crashed last time: now using HOME level %d", home_level); }
    else wlog("HOME level %d", home_level);
}
static bool wiiu_video_init(void);
static void wiiu_present(void); static uint64_t prof_flip, prof_find;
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

#ifdef WIIU_DUAL
/* The GamePad is read directly through VPAD. SDL's Wii U joystick driver reads the very same VPAD sample queue for every controller it has open, so each sample went either
 * to SDL or to us - taps and button releases were randomly lost. Only other controllers (Pro Controller, Wiimotes) are opened through SDL. */
static bool name_has(const char *h, const char *n) { for (; *h; h++) { const char *a = h, *b = n; while (*a && *b && (*a | 32) == (*b | 32)) { a++; b++; } if (!*b) return true; } return false; }
static bool open_pad(int i) {
    const char *nm = SDL_GameControllerNameForIndex(i); wlog("controller %d: %s", i, nm ? nm : "?");
    if (nm && (name_has(nm, "gamepad") || name_has(nm, "vpad"))) return false;
    SDL_GameController *g = SDL_GameControllerOpen(i); if (!g) return false; pads[npads++] = g; return true;
}
#endif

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
    scr[0] = (Surf){ calloc(400 * 240, 4), 400, 240, 400 * 4 }; scr[1] = (Surf){ calloc(320 * 240, 4), 320, 240, 320 * 4 }; tgt = &scr[0];
    SDL_GameControllerEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks() && npads < 8; i++) if (SDL_IsGameController(i)) open_pad(i);
    wlog("build dual-screen %s %s; own pixel renderer %s, %d controller(s)", __DATE__, __TIME__, scr[0].px && scr[1].px ? "ok" : "FAILED", npads);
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
#ifndef WIIU_DUAL
    if (!ren) { plat_log("renderer: %s", SDL_GetError()); return false; }
#endif
#ifdef WIIU_DUAL
    /* drawing targets are textures; no window, so no logical size */
#elif defined(__WIIU__)
    SDL_RenderSetLogicalSize(ren, 1280, 720);
#else
    SDL_RenderSetLogicalSize(ren, 400, 480);
#endif
#ifndef WIIU_DUAL
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    scr[0] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 400, 240);
    scr[1] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 320, 240);
#endif
    mkdir(savedir, 0777);
#ifdef WIIU_DUAL
    if (!wiiu_video_init()) { wlog("OSScreen setup failed"); return false; }
    home_setup();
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
#ifndef WIIU_DUAL
static void save_shot(const char *path) {
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, s->pixels, s->pitch);
    stbi_write_png(path, w, h, 4, s->pixels, s->pitch); SDL_FreeSurface(s);
}
#endif
static bool shot_pending; static char shot_name[256];

#ifdef WIIU_DUAL
/* Touch buttons in the GamePad's side margins (the 2x touch screen leaves 107 px on each side): L Y B - on the left, R X A + on the right */
static const struct { int x; int y; uint32_t k; const char *big, *cap; } PADB[8] = {
    { 8, 22, K_L, "L", "Shoulder" }, { 8, 134, K_Y, "Y", "Action" }, { 8, 246, K_B, "B", "Back" }, { 8, 358, K_SELECT, "-", "Select" },
    { 755, 22, K_R, "R", "Shoulder" }, { 755, 134, K_X, "X", "Action" }, { 755, 246, K_A, "A", "OK" }, { 755, 358, K_START, "+", "Start" } };
static int pad_btn(int x, int y) {
    if (x >= DR_MX && x < DR_MX + 640) return -1;
    for (int i = 0; i < 8; i++) if (x >= PADB[i].x - 6 && x < PADB[i].x + 97 && y >= PADB[i].y - 6 && y < PADB[i].y + 106) return i;
    return -1;
}
#endif
bool plat_frame_begin(void) {
    uint32_t prevh = in.held; bool pth = in.touch_held;
#ifdef WIIU_DUAL
    for (;;) {   /* HOME menu / exit: ProcUI tells us when we lose or regain the screen (blocks while we are in the background) */
        ProcUIStatus ps = ProcUIProcessMessages(TRUE);
        if (ps == PROCUI_STATUS_EXITING) { { char hp[600]; snprintf(hp, sizeof hp, "%s/home_try", savedir); remove(hp); }   /* closing the game from the HOME menu is not a crash */
            quit_req = true; break; }
        else if (ps == PROCUI_STATUS_RELEASE_FOREGROUND) {
            wlog("HOME: releasing the screen (level %d)", home_level); ps_released = true;
            { char hp[600]; snprintf(hp, sizeof hp, "%s/home_try", savedir); FILE *f = fopen(hp, "wb"); if (f) fclose(f); }   /* removed again on return: if it is still there at the next start, HOME crashed */
            OSScreenShutdown();
            if (home_level == 1) { wiiu_gx2init(NULL); wiiu_gx2tv(1); wiiu_gx2drc(1); wiiu_gx2shutdown(); }
            ProcUIDrawDoneRelease(); continue; }
        else if (ps == PROCUI_STATUS_IN_FOREGROUND) {
            if (ps_released) {
                ps_released = false; bg_gen++;
                OSScreenInit(); fbtv.nc = fbdr.nc = 0; fbtv.ok = fbdr.ok = false; fb_attach(SCREEN_TV, &fbtv); fb_attach(SCREEN_DRC, &fbdr);
                { char hp[600]; snprintf(hp, sizeof hp, "%s/home_try", savedir); remove(hp); }
                wlog("back in the foreground");
            }
            break; }
        else break;
    }
#endif
    SDL_Event e; while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit_req = true;
#ifdef __WIIU__
        else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION) { finger_x = e.tfinger.x; finger_y = e.tfinger.y; finger_down = true; }
        else if (e.type == SDL_FINGERUP) { finger_down = false; }
        else if (e.type == SDL_CONTROLLERDEVICEADDED && npads < 8) { WIIU_OPEN_PAD(e.cdevice.which); }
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
        VPADStatus vsb[8]; VPADReadError ve = VPAD_READ_SUCCESS;
        int ns = VPADRead(VPAD_CHAN_0, vsb, 8, &ve);   /* every sample since the last call (newest first): a short tap during a slow frame must not be lost */
        static uint32_t pheld; static bool pth_; static int ptx, pty, cpx, cpy; static bool contact, have_pos, prov; static VPADTouchData cal_prov; bool cany = false;   /* the last known GamePad state, reused on frames that bring no new sample */
        if (ns > 0 && ve == VPAD_READ_SUCCESS) {
            pad_seen = true; pheld = 0; pth_ = false; cany = false;
            static const struct { uint32_t b, k; } VM[] = { {VPAD_BUTTON_A, K_A}, {VPAD_BUTTON_B, K_B}, {VPAD_BUTTON_X, K_X}, {VPAD_BUTTON_Y, K_Y}, {VPAD_BUTTON_L, K_L}, {VPAD_BUTTON_R, K_R},
                {VPAD_BUTTON_PLUS, K_START}, {VPAD_BUTTON_MINUS, K_SELECT}, {VPAD_BUTTON_UP, K_UP}, {VPAD_BUTTON_DOWN, K_DOWN}, {VPAD_BUTTON_LEFT, K_LEFT}, {VPAD_BUTTON_RIGHT, K_RIGHT}, {VPAD_BUTTON_ZL, K_ZL}, {VPAD_BUTTON_ZR, K_ZR} };
            for (int n = ns - 1; n >= 0; n--) {
                VPADStatus *v = &vsb[n];
                for (unsigned i = 0; i < sizeof VM / sizeof *VM; i++) if (v->hold & VM[i].b) pheld |= VM[i].k;
                if (v->leftStick.x < -0.5f) pheld |= K_LEFT; if (v->leftStick.x > 0.5f) pheld |= K_RIGHT; if (v->leftStick.y > 0.5f) pheld |= K_UP; if (v->leftStick.y < -0.5f) pheld |= K_DOWN;
                /* A touch is a contact that lasts from the first touched sample to the first untouched one. The position of the early samples of a contact is unreliable
                 * (the panel flags them invalid), so a position is only taken from valid samples; a tap that ends before any valid sample falls back to what we saw. */
                bool touched = v->tpNormal.touched || v->tpFiltered1.touched;
                const VPADTouchData *tp = (v->tpFiltered1.touched && v->tpFiltered1.validity == 0) ? &v->tpFiltered1 : (v->tpNormal.touched && v->tpNormal.validity == 0) ? &v->tpNormal : NULL;
                const VPADTouchData *rawp = v->tpNormal.touched ? &v->tpNormal : &v->tpFiltered1;
                if (touched) {
                    if (!contact) { contact = true; have_pos = false; prov = false; }
                    VPADTouchData cal; bool got = false;
                    if (tp) { VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &cal, tp); got = true; have_pos = true; prov = false; }
                    else if (!have_pos) { VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &cal, rawp); got = true; prov = true; cal_prov = cal; }
                    if (got) {
                        { static int tlog; if (tlog < 40) { tlog++; wlog("touch %s %d,%d -> %d,%d", tp ? "valid" : "provisional", (int)(tp ? tp : rawp)->x, (int)(tp ? tp : rawp)->y, (int)cal.x, (int)cal.y); } }
                        cpx = (int)cal.x; cpy = (int)cal.y;
                    }
                    if (have_pos || prov) { cany = true; }
                } else if (contact) { contact = false; if (!have_pos && prov) cany = true; have_pos = false; prov = false; }
                if (cany) {
                    float lx = ((float)cpx - DR_MX) / 2.0f, ly = (float)cpy / 2.0f;
                    if (lx >= 0 && lx < 320 && ly >= 0 && ly < 240) { pth_ = true; ptx = (int)lx; pty = (int)ly; }
                    else { int b = pad_btn(cpx, cpy); if (b >= 0) pheld |= PADB[b].k; }   /* side touch buttons */
                }
            }
        }
        /* The resistive panel jitters by several pixels while a finger rests on it, which the 3DS-tuned menus read as a drag (more than 8 px) and drop the tap.
         * So a contact keeps reporting where it started until the finger really moves (more than 10 logical px). */
        { static int ax, ay; static bool had; if (pth_) { if (!had || !pth) { ax = ptx; ay = pty; } else if (abs(ptx - ax) > 10 || abs(pty - ay) > 10) { ax = ptx; ay = pty; } ptx = ax; pty = ay; had = true; } else had = false; }
        held |= pheld; if (pth_) { th = true; tx = ptx; ty = pty; }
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
#ifdef WIIU_DUAL
    gb_t = SDL_GetPerformanceCounter();
    if (skip_now) { tgt = NULL; return !quit_req; }
    for (int i = 0; i < 2; i++) for (int y = 0; y < scr[i].h; y++) { uint32_t *p = (uint32_t *)(scr[i].px + (size_t)y * scr[i].pitch); uint8_t k[4] = { 0, 0, 0, 255 }; uint32_t w; memcpy(&w, k, 4); for (int x = 0; x < scr[i].w; x++) p[x] = w; }
    cur = 0; tgt = &scr[0];
#else
    SDL_SetRenderTarget(ren, scr[0]); SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_SetRenderTarget(ren, scr[1]); SDL_RenderClear(ren);
    cur = 0; SDL_SetRenderTarget(ren, scr[0]);
#endif
    return !quit_req;
}
void plat_frame_end(void) {
#ifdef WIIU_DUAL
    { static uint64_t tp, tgm, last, n, drawn, skipped, t300; static double next_tick; static int skip_run;
      uint64_t a = SDL_GetPerformanceCounter();
      if (!skip_now) { tgm += a - gb_t; wiiu_present(); drawn++; } else skipped++;
      last = SDL_GetPerformanceCounter(); tp += last - a;
      if (!nscript) {   /* the game logic is per-frame: keep it at 60 Hz and drop the drawing of a frame when we are late */
          double now = SDL_GetTicks();
          if (next_tick == 0 || now - next_tick > 500) next_tick = now;
          next_tick += 1000.0 / 60; double behind = now - next_tick;
          if (behind > 8 && skip_run < 7) { skip_now = true; skip_run++; }
          else { skip_now = false; skip_run = 0; if (behind < -1) SDL_Delay((Uint32)(-behind)); }
      }
      if (++n % 300 == 0) { double f = 1000.0 / SDL_GetPerformanceFrequency(); double secs = (double)(SDL_GetTicks() - t300) / 1000.0; t300 = SDL_GetTicks();
          wlog("perf: logic %.0f Hz | game draw %.1f ms, present %.1f ms (flip %.1f, search %.1f) per drawn frame | drawn %llu skipped %llu", 300.0 / (secs > 0 ? secs : 1), tgm * f / (drawn ? drawn : 1), tp * f / (drawn ? drawn : 1), prof_flip * f / (drawn ? drawn : 1), prof_find * f / (drawn ? drawn : 1), (unsigned long long)drawn, (unsigned long long)skipped);
          wlog("perf: per 300 frames - fills %.0f ms, image/text blits %.0f ms, text rendering %.0f ms, image loading %.0f ms", prof_fill * f, prof_blit * f, prof_text * f, prof_load * f); prof_fill = prof_blit = prof_text = prof_load = 0; tp = tgm = drawn = skipped = 0; prof_flip = prof_find = 0; } }
    return;
#else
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
#endif
}
#ifdef WIIU_DUAL
void plat_target(int s) { cur = s; tgt = skip_now ? NULL : &scr[s]; }
#else
void plat_target(int s) { cur = s; SDL_SetRenderTarget(ren, scr[s]); }
#endif
const Input *plat_input(void) { return &in; }

#ifdef WIIU_DUAL
/* ---- own software rasterizer (the Wii U has no fast path through SDL's software renderer: thousands of tiny fill calls per frame were ~200 ms).
 * Pixels are 4 bytes R,G,B,A in memory (the same layout OSScreen wants); targets are plain buffers (the two 3DS screens, or the OSScreen buffers themselves). */
static uint32_t cur_col = 0xFFFFFFFFu, c_w, c_s1, c_s2, c_ia, c_am; static unsigned c_a;   /* current colour and what the fill loops derive from it */
static void set_col(unsigned r, unsigned g, unsigned b, unsigned a) {
    cur_col = (r << 24) | (g << 16) | (b << 8) | a; c_a = a;
    uint8_t k[4] = { (uint8_t)r, (uint8_t)g, (uint8_t)b, 255 }; memcpy(&c_w, k, 4);
    uint8_t m[4] = { 0, 0, 0, 255 }; memcpy(&c_am, m, 4);
    unsigned a1 = a + (a >> 7); c_ia = 256 - a1; c_s1 = (c_w & 0x00FF00FFu) * a1; c_s2 = ((c_w >> 8) & 0x00FF00FFu) * a1;
}
#define SDL_SetRenderDrawColor(R, r, g, b, a) set_col((r), (g), (b), (a))
#define SDL_RenderFillRectF(R, q) sw_fill(q)
#define ren 0
static int rnd(float v) { return (int)floorf(v + 0.5f); }
/* fill the integer rectangle [x0,x1) x [y0,y1) with the current colour (clipped to the target) */
static inline void fill_ints(int x0, int y0, int x1, int y1) {
    Surf *s = tgt; if (!s) return; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > s->w) x1 = s->w; if (y1 > s->h) y1 = s->h; if (x0 >= x1 || y0 >= y1 || !c_a) return;
    if (c_a == 255) {
        for (int y = y0; y < y1; y++) { uint32_t *p = (uint32_t *)(s->px + (size_t)y * s->pitch) + x0; for (int x = x0; x < x1; x++) *p++ = c_w; }
    } else {   /* two channels per 32-bit operation: lanes 0/2 and 1/3 of the word are blended together (works the same on either byte order) */
        for (int y = y0; y < y1; y++) { uint32_t *d = (uint32_t *)(s->px + (size_t)y * s->pitch) + x0;
            for (int x = x0; x < x1; x++, d++) { uint32_t v = *d; uint32_t r1 = ((c_s1 + (v & 0x00FF00FFu) * c_ia) >> 8) & 0x00FF00FFu, r2 = (c_s2 + ((v >> 8) & 0x00FF00FFu) * c_ia) & 0xFF00FF00u; *d = r1 | r2 | c_am; } }
    }
}
static void sw_fill(const SDL_FRect *q) { uint64_t t = SDL_GetPerformanceCounter(); fill_ints(rnd(q->x), rnd(q->y), rnd(q->x + q->w), rnd(q->y + q->h)); prof_fill += SDL_GetPerformanceCounter() - t; }
/* bilinear sample of the source window (sx,sy,sw,sh) at 24.8 fixed-point (u,v) */
static inline void samp(const Img *im, int sx, int sy, int sw, int sh, int u, int v, unsigned out[4]) {
    int ix = u >> 8, iy = v >> 8, fx = u & 255, fy = v & 255, ix1 = ix + 1, iy1 = iy + 1;
    if (ix < 0) { ix = 0; fx = 0; } if (iy < 0) { iy = 0; fy = 0; } if (ix >= sw) { ix = sw - 1; fx = 0; } if (iy >= sh) { iy = sh - 1; fy = 0; }
    if (ix1 >= sw) ix1 = sw - 1; if (iy1 >= sh) iy1 = sh - 1;
    const uint8_t *p00 = im->px + ((size_t)(sy + iy) * im->w + sx + ix) * 4, *p10 = im->px + ((size_t)(sy + iy) * im->w + sx + ix1) * 4;
    const uint8_t *p01 = im->px + ((size_t)(sy + iy1) * im->w + sx + ix) * 4, *p11 = im->px + ((size_t)(sy + iy1) * im->w + sx + ix1) * 4;
    int w00 = (256 - fx) * (256 - fy), w10 = fx * (256 - fy), w01 = (256 - fx) * fy, w11 = fx * fy;
    for (int k = 0; k < 4; k++) out[k] = (p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11) >> 16;
}
static inline void put_blend(uint8_t *d, unsigned r, unsigned g, unsigned b, unsigned a) {   /* a 0..256 */
    if (a >= 256) { d[0] = r; d[1] = g; d[2] = b; d[3] = 255; return; } if (!a) return;
    d[0] += (int)((((int)r - d[0]) * (int)a) >> 8); d[1] += (int)((((int)g - d[1]) * (int)a) >> 8); d[2] += (int)((((int)b - d[2]) * (int)a) >> 8); d[3] = 255;
}
/* draw the window (sx,sy,sw,sh) of im into the float rect (x,y,w,h), rotated about its centre, optionally flipped, tinted 0xRRGGBBAA */
static void sw_blit_i(const Img *im, int sx, int sy, int sw, int sh, float x, float y, float w, float h, float rot, int flipx, int flipy, uint32_t tint) {
    Surf *s = tgt; if (!s) return; unsigned tr = tint >> 24, tg = (tint >> 16) & 255, tb = (tint >> 8) & 255, ta = tint & 255; if (!ta || sw <= 0 || sh <= 0) return;
    unsigned ta1 = ta + (ta >> 7); int tinted = (tr & tg & tb) != 255; if (tinted) { tr += tr >> 7; tg += tg >> 7; tb += tb >> 7; }
    if (fabsf(rot) < 1e-4f) {
        int dx0 = rnd(x), dy0 = rnd(y), dx1 = rnd(x + w), dy1 = rnd(y + h), dw = dx1 - dx0, dh = dy1 - dy0; if (dw <= 0 || dh <= 0) return;
        int cx0 = dx0 < 0 ? 0 : dx0, cx1 = dx1 > s->w ? s->w : dx1, cy0 = dy0 < 0 ? 0 : dy0, cy1 = dy1 > s->h ? s->h : dy1; if (cx0 >= cx1 || cy0 >= cy1) return;
        bool exact = dw == sw && dh == sh;
        int du = (sw << 8) / dw, dv = (sh << 8) / dh;
        for (int y2 = cy0; y2 < cy1; y2++) {
            uint8_t *d = s->px + (size_t)y2 * s->pitch + cx0 * 4; int ry = y2 - dy0; if (flipy) ry = dh - 1 - ry;
            if (exact && !tinted && ta == 255 && !flipx) {   /* untinted 1:1 copy (backgrounds, sprites): opaque pixels are plain word copies */
                const uint32_t *pw = (const uint32_t *)(im->px + ((size_t)(sy + ry) * im->w + sx + (cx0 - dx0)) * 4); uint32_t *dw_ = (uint32_t *)d;
                for (int x2 = cx0; x2 < cx1; x2++, dw_++, pw++) { uint32_t v = *pw; unsigned a = ((const uint8_t *)pw)[3]; if (a == 255) *dw_ = v; else if (a) put_blend((uint8_t *)dw_, ((const uint8_t *)pw)[0], ((const uint8_t *)pw)[1], ((const uint8_t *)pw)[2], a + (a >> 7)); }
            } else if (exact) {
                const uint8_t *p = im->px + ((size_t)(sy + ry) * im->w + sx + (flipx ? sw - 1 - (cx0 - dx0) : cx0 - dx0)) * 4; int step = flipx ? -4 : 4;
                for (int x2 = cx0; x2 < cx1; x2++, d += 4, p += step) {
                    unsigned a = p[3]; if (!a) continue; a = (a * ta1) >> 8; if (!a) continue;
                    unsigned r = p[0], g = p[1], b = p[2]; if (tinted) { r = (r * tr) >> 8; g = (g * tg) >> 8; b = (b * tb) >> 8; }
                    put_blend(d, r, g, b, a + (a >> 7));
                }
            } else {
                int v = ry * dv + (dv >> 1) - 128;
                for (int x2 = cx0; x2 < cx1; x2++, d += 4) {
                    int rx = x2 - dx0; if (flipx) rx = dw - 1 - rx; int u = rx * du + (du >> 1) - 128; unsigned c[4]; samp(im, sx, sy, sw, sh, u, v, c);
                    unsigned a = (c[3] * ta1) >> 8; if (!a) continue; if (tinted) { c[0] = (c[0] * tr) >> 8; c[1] = (c[1] * tg) >> 8; c[2] = (c[2] * tb) >> 8; }
                    put_blend(d, c[0], c[1], c[2], a + (a >> 7));
                }
            }
        }
        return;
    }
    float ca = cosf(rot), sa = sinf(rot), hw = w / 2, hh = h / 2, ccx = x + hw, ccy = y + hh;
    float ex = fabsf(hw * ca) + fabsf(hh * sa), ey = fabsf(hw * sa) + fabsf(hh * ca);
    int x0 = (int)floorf(ccx - ex), x1 = (int)ceilf(ccx + ex), y0 = (int)floorf(ccy - ey), y1 = (int)ceilf(ccy + ey);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > s->w) x1 = s->w; if (y1 > s->h) y1 = s->h;
    float kx = sw / w, ky = sh / h;
    for (int y2 = y0; y2 < y1; y2++) {
        uint8_t *d = s->px + (size_t)y2 * s->pitch + x0 * 4;
        for (int x2 = x0; x2 < x1; x2++, d += 4) {
            float px = x2 + 0.5f - ccx, py = y2 + 0.5f - ccy, lx = px * ca + py * sa + hw, ly = -px * sa + py * ca + hh;
            if (lx < 0 || ly < 0 || lx >= w || ly >= h) continue;
            float fu = (flipx ? w - lx : lx) * kx - 0.5f, fv = (flipy ? h - ly : ly) * ky - 0.5f; unsigned c[4]; samp(im, sx, sy, sw, sh, (int)(fu * 256), (int)(fv * 256), c);
            unsigned a = (c[3] * ta1) >> 8; if (!a) continue; if (tinted) { c[0] = (c[0] * tr) >> 8; c[1] = (c[1] * tg) >> 8; c[2] = (c[2] * tb) >> 8; }
            put_blend(d, c[0], c[1], c[2], a + (a >> 7));
        }
    }
}
static void sw_blit(const Img *im, int sx, int sy, int sw, int sh, float x, float y, float w, float h, float rot, int flipx, int flipy, uint32_t tint) { uint64_t t = SDL_GetPerformanceCounter(); sw_blit_i(im, sx, sy, sw, sh, x, y, w, h, rot, flipx, flipy, tint); prof_blit += SDL_GetPerformanceCounter() - t; }
Img *plat_img_load(const char *name) {
    uint64_t t0 = SDL_GetPerformanceCounter(); char p[1024]; snprintf(p, sizeof p, "%s/%s.png", gfxdir, name);
    int w, h, n; unsigned char *px = stbi_load(p, &w, &h, &n, 4); if (!px) return NULL;
    Img *im = calloc(1, sizeof *im); im->w = w; im->h = h; im->px = malloc((size_t)w * h * 4); if (!im->px) { free(im); stbi_image_free(px); return NULL; }
    memcpy(im->px, px, (size_t)w * h * 4); stbi_image_free(px); prof_load += SDL_GetPerformanceCounter() - t0; return im;
}
void plat_img_free(Img *im) { if (im) { free(im->px); free(im); } }
int plat_img_w(const Img *im) { return im->w; }
size_t plat_img_bytes(const Img *im) { (void)im; return 0; }
int plat_img_h(const Img *im) { return im->h; }
void plat_img_draw(const Img *im, float x, float y, float sx, float sy, float rot, uint32_t tint) { SKIPDRAW
    if (!im) return; sw_blit(im, 0, 0, im->w, im->h, x, y, im->w * fabsf(sx), im->h * fabsf(sy), rot, sx < 0, sy < 0, tint);
}
void plat_img_draw_part(const Img *im, int sx, int sy, int sw, int sh, float x, float y, float w, float h, uint32_t tint) { SKIPDRAW
    if (!im) return; sw_blit(im, sx, sy, sw, sh, x, y, w, h, 0, 0, 0, tint);
}
#else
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

#endif

/* ---- shapes */
static void setc(uint32_t c) { SDL_SetRenderDrawColor(ren, c >> 24, (c >> 16) & 255, (c >> 8) & 255, c & 255); }
void plat_rect(float x, float y, float w, float h, uint32_t c) { SKIPDRAW setc(c); SDL_FRect r = { x, y, w, h }; SDL_RenderFillRectF(ren, &r); }
void plat_rect_grad(float x, float y, float w, float h, uint32_t t, uint32_t b) { SKIPDRAW
    int n = (int)h; if (n < 1) return;
    for (int i = 0; i < n; i++) {
        float f = n > 1 ? (float)i / (n - 1) : 0; int ch[4];
        for (int k = 0; k < 4; k++) { int sh = 24 - k * 8; int a = (t >> sh) & 255, bb = (b >> sh) & 255; ch[k] = (int)(a + (bb - a) * f); }
        plat_rect(x, y + i, w, 1, RGBA(ch[0], ch[1], ch[2], ch[3]));
    }
}
#ifdef WIIU_DUAL
void plat_circle(float cx, float cy, float r, uint32_t c) { SKIPDRAW
    setc(c); uint64_t t = SDL_GetPerformanceCounter();
    for (float y = -r; y <= r; y += 1) { float hw = sqrtf(fmaxf(0, r * r - y * y)); int yy = rnd(cy + y); fill_ints(rnd(cx - hw), yy, rnd(cx + hw), yy + 1); }
    prof_fill += SDL_GetPerformanceCounter() - t;
}
void plat_ring(float cx, float cy, float r, float th, uint32_t c) { SKIPDRAW   /* annulus between r-th and r, one or two spans per row */
    setc(c); uint64_t t = SDL_GetPerformanceCounter(); float ri = r - th; if (ri < 0) ri = 0;
    for (float y = -r; y <= r; y += 1) {
        float ho = sqrtf(fmaxf(0, r * r - y * y)); int yy = rnd(cy + y);
        if (fabsf(y) < ri) { float hi = sqrtf(fmaxf(0, ri * ri - y * y)); fill_ints(rnd(cx - ho), yy, rnd(cx - hi), yy + 1); fill_ints(rnd(cx + hi), yy, rnd(cx + ho), yy + 1); }
        else fill_ints(rnd(cx - ho), yy, rnd(cx + ho), yy + 1);
    }
    prof_fill += SDL_GetPerformanceCounter() - t;
}
void plat_line(float x0, float y0, float x1, float y1, float th, uint32_t c) { SKIPDRAW
    setc(c); uint64_t t = SDL_GetPerformanceCounter(); float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy);
    if (fabsf(dx) < 0.01f || fabsf(dy) < 0.01f) {   /* straight horizontal / vertical: one rectangle */
        float lx = fminf(x0, x1) - th / 2, ly = fminf(y0, y1) - th / 2; fill_ints(rnd(lx), rnd(ly), rnd(lx + fabsf(dx) + th), rnd(ly + fabsf(dy) + th));
    } else { int n = (int)L + 1; for (int i = 0; i <= n; i++) { float f = (float)i / n; float sx = x0 + dx * f - th / 2, sy = y0 + dy * f - th / 2; fill_ints(rnd(sx), rnd(sy), rnd(sx + th), rnd(sy + th)); } }
    prof_fill += SDL_GetPerformanceCounter() - t;
}
#else
void plat_circle(float cx, float cy, float r, uint32_t c) { SKIPDRAW
    setc(c);
    for (float y = -r; y <= r; y += 1) { float hw = sqrtf(fmaxf(0, r * r - y * y)); SDL_FRect q = { cx - hw, cy + y, hw * 2, 1 }; SDL_RenderFillRectF(ren, &q); }
}
void plat_ring(float cx, float cy, float r, float th, uint32_t c) { SKIPDRAW
    setc(c); int n = (int)(r * 6) + 12;
    for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n; SDL_FRect q = { cx + cosf(a) * (r - th / 2) - th / 2 + th / 2, cy + sinf(a) * (r - th / 2), th, th }; q.x -= th / 2; q.y -= th / 2; SDL_RenderFillRectF(ren, &q); }
}
void plat_line(float x0, float y0, float x1, float y1, float th, uint32_t c) { SKIPDRAW
    setc(c); float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); int n = (int)L + 1;
    for (int i = 0; i <= n; i++) { float f = (float)i / n; SDL_FRect q = { x0 + dx * f - th / 2, y0 + dy * f - th / 2, th, th }; SDL_RenderFillRectF(ren, &q); }
}
#endif
void plat_rrect(float x, float y, float w, float h, float r, uint32_t c) { SKIPDRAW
    if (r > h / 2) r = h / 2; if (r > w / 2) r = w / 2; setc(c);
    for (int i = 0; i < (int)ceilf(r); i++) {
        float dy = r - i - 0.5f, inset = r - sqrtf(fmaxf(0, r * r - dy * dy));
        SDL_FRect a = { x + inset, y + i, w - inset * 2, 1 }, b = { x + inset, y + h - 1 - i, w - inset * 2, 1 };
        SDL_RenderFillRectF(ren, &a); SDL_RenderFillRectF(ren, &b);
    }
    SDL_FRect m = { x, y + ceilf(r), w, h - 2 * ceilf(r) }; if (m.h > 0) SDL_RenderFillRectF(ren, &m);
}
void plat_rrect_line(float x, float y, float w, float h, float r, uint32_t c) { SKIPDRAW
    plat_rect(x + r, y, w - 2 * r, 1, c); plat_rect(x + r, y + h - 1, w - 2 * r, 1, c);
    plat_rect(x, y + r, 1, h - 2 * r, c); plat_rect(x + w - 1, y + r, 1, h - 2 * r, c);
    plat_line(x + 1, y + r, x + r, y + 1, 1, c); plat_line(x + w - 1, y + r, x + w - r, y + 1, 1, c);
    plat_line(x + 1, y + h - r, x + r, y + h - 1, 1, c); plat_line(x + w - 1, y + h - r, x + w - r, y + h - 1, 1, c);
}

#ifdef WIIU_DUAL
/* ---- text (cached white renders as RGBA images, tinted at draw) */
#define TC 256
static struct { char *s; int size; Img im; } tc[TC]; static int tcn;
/* Rendering a whole string with TTF costs tens of milliseconds on the Wii U's CPU, which showed up as the game freezing for a moment whenever a new number or text
 * appeared (the timer, the score...). So every glyph is rendered once (about a millisecond) and strings are put together from the cached glyphs. */
#define GH 4096
static struct { int size; uint32_t cp; bool used; uint8_t *px; int w, h, ox, adv; } gh[GH]; static int ghn;
static int glyph_get(TTF_Font *f, int sz, uint32_t cp) {
    unsigned i = (cp * 2654435761u + (unsigned)sz * 40503u) % GH;
    for (int n = 0; n < GH; n++, i = (i + 1) % GH) { if (!gh[i].used) break; if (gh[i].cp == cp && gh[i].size == sz) return (int)i; }
    if (ghn > GH * 3 / 4) { for (int k = 0; k < GH; k++) { free(gh[k].px); } memset(gh, 0, sizeof gh); ghn = 0; i = (cp * 2654435761u + (unsigned)sz * 40503u) % GH; }
    gh[i].used = true; gh[i].cp = cp; gh[i].size = sz; ghn++;
    int minx = 0, maxx = 0, miny = 0, maxy = 0, adv = 0; TTF_GlyphMetrics(f, (Uint16)cp, &minx, &maxx, &miny, &maxy, &adv); gh[i].adv = adv;
    SDL_Color w = { 255, 255, 255, 255 }; SDL_Surface *sf = cp <= 0xFFFF ? TTF_RenderGlyph_Blended(f, (Uint16)cp, w) : NULL;
    if (sf) {
        SDL_Surface *c = SDL_ConvertSurfaceFormat(sf, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(sf);
        int cl = c->w, cr = -1; for (int y = 0; y < c->h; y++) { const uint8_t *r = (const uint8_t *)c->pixels + (size_t)y * c->pitch; for (int x = 0; x < c->w; x++) if (r[x * 4 + 3]) { if (x < cl) cl = x; if (x > cr) cr = x; } }
        if (cr >= cl) {   /* ink found: keep the whole glyph row-by-row, positioned so its ink starts where the metrics say it does (independent of how this SDL_ttf lays out glyph surfaces) */
            gh[i].w = c->w; gh[i].h = c->h; gh[i].px = malloc((size_t)c->w * c->h * 4); gh[i].ox = minx - cl;
            for (int y = 0; y < c->h; y++) memcpy(gh[i].px + (size_t)y * c->w * 4, (uint8_t *)c->pixels + (size_t)y * c->pitch, (size_t)c->w * 4);
        }
        SDL_FreeSurface(c);
    }
    return (int)i;
}
static int tc_get(float size, const char *s) {
    int sz = (int)(size * 10);
    for (int i = 0; i < TC; i++) if (tc[i].s && tc[i].size == sz && !strcmp(tc[i].s, s)) return i;
    uint64_t tm0 = SDL_GetPerformanceCounter(); int i = tcn++ % TC; if (tc[i].s) { free(tc[i].s); free(tc[i].im.px); tc[i].s = NULL; }
    TTF_Font *f = font(size); int fh = TTF_FontHeight(f);
    uint32_t cps[256]; int n = 0;   /* UTF-8 -> code points */
    for (const unsigned char *u = (const unsigned char *)s; *u && n < 255;) {
        uint32_t cp; if (*u < 0x80) { cp = *u++; } else if ((*u >> 5) == 6 && u[1]) { cp = ((*u & 31) << 6) | (u[1] & 63); u += 2; } else if ((*u >> 4) == 14 && u[1] && u[2]) { cp = ((*u & 15) << 12) | ((u[1] & 63) << 6) | (u[2] & 63); u += 3; } else { cp = '?'; u++; }
        cps[n++] = cp;
    }
    int gi[256], pen = 0, wmax = 1;
    for (int k = 0; k < n; k++) { gi[k] = glyph_get(f, sz, cps[k]); int ext = pen + gh[gi[k]].ox + gh[gi[k]].w; if (ext > wmax) wmax = ext; pen += gh[gi[k]].adv; if (pen > wmax) wmax = pen; }
    for (int k = 0; k < n; k++) gi[k] = glyph_get(f, sz, cps[k]);   /* the table may have been flushed while filling: look everything up again */
    pen = 0; wmax = 1; for (int k = 0; k < n; k++) { int ext = pen + gh[gi[k]].ox + gh[gi[k]].w; if (gh[gi[k]].px && ext > wmax) wmax = ext; pen += gh[gi[k]].adv; if (pen > wmax) wmax = pen; }
    tc[i].im.w = wmax; tc[i].im.h = fh; tc[i].im.px = calloc((size_t)wmax * fh, 4);
    pen = 0;
    for (int k = 0; k < n; k++) {
        int g = gi[k];
        if (gh[g].px) for (int y = 0; y < gh[g].h && y < fh; y++) for (int x = 0; x < gh[g].w; x++) {
            int dx = pen + gh[g].ox + x; if (dx < 0 || dx >= wmax) continue; const uint8_t *sp = gh[g].px + ((size_t)y * gh[g].w + x) * 4; uint8_t *dp = tc[i].im.px + ((size_t)y * wmax + dx) * 4;
            if (sp[3] > dp[3]) { dp[0] = dp[1] = dp[2] = 255; dp[3] = sp[3]; }
        }
        pen += gh[g].adv;
    }
    tc[i].s = strdup(s); tc[i].size = sz; prof_text += SDL_GetPerformanceCounter() - tm0;
    return i;
}
float plat_text_w(float size, const char *s) { if (!*s) return 0; int w, h; TTF_SizeUTF8(font(size), s, &w, &h); return (float)w; }
void plat_text(float x, float y, float size, uint32_t c, int fl, const char *s) { SKIPDRAW
    if (!*s) return; int i = tc_get(size, s); float w = (float)tc[i].im.w, h = (float)tc[i].im.h;
    if ((fl & 3) == T_CENTER) x -= w / 2; else if ((fl & 3) == T_RIGHT) x -= w;
    if (fl & T_SHADOW) sw_blit(&tc[i].im, 0, 0, tc[i].im.w, tc[i].im.h, x + 1, y + 1, w, h, 0, 0, 0, (c & 255) * 3 / 5);
    sw_blit(&tc[i].im, 0, 0, tc[i].im.w, tc[i].im.h, x, y, w, h, 0, 0, 0, c);
}
#else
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

#endif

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
    f->base = m + off; f->pitch = pitch; f->ok = true;
    { int k = 0; for (; k < f->nc; k++) if (f->cand[k] == f->base) break; if (k == f->nc && f->nc < 2) { f->cand[f->nc] = f->base; f->gen[f->nc] = 0; f->nc++; } }
    return true;
}
static void fb_attach(int id, Fb *f) {
    OSScreenSetBufferEx((OSScreenID)id, f->mem); OSScreenEnableEx((OSScreenID)id, TRUE);
    bool ok = fb_find(id, f); wlog("screen %d: %s (size %u, pitch %d)", id, ok ? "direct" : "pixel-by-pixel fallback", (unsigned)f->size, f->ok ? f->pitch : 0);
}
/* ---- the Wii U "chrome": everything around the two 3DS screens is drawn by us, so each display gets its own layout.
 *   Console layout (default): TV = a framed 2x top screen on the left, the touch screen mirrored beside it for anyone watching, a status panel, header and footer.
 *   Theater layout (ZL+ZR toggles): TV = the top screen at 3x, full height.
 *   GamePad: the touch screen at 2x in the middle, title/status on the left, controls on the right.  Petals drift over the chrome on both. */
static Surf bg_con, bg_thr, bg_pad; static int tv_layout, bg_sig = -1; /* bg_gen (declared near the top): bumped whenever a backdrop changes, so a static one is copied only once per buffer half */
typedef struct { float x, y, v, ph, s; } Petal; static Petal pet[16];
static void chrome_draw_status(float x, float y, bool tv) {
    int on = net_state > 0;
    plat_circle(x + 5, y + 9, 5, on ? RGB(120, 220, 150) : RGB(240, 150, 150)); plat_text(x + 16, y, 14, RGB(255, 255, 255), tv ? T_LEFT | T_SHADOW : T_LEFT, on ? "Online" : "Offline");
    plat_circle(x + 5, y + 31, 5, npads > 0 || pad_seen ? RGB(120, 220, 150) : RGB(200, 200, 200)); plat_text(x + 16, y + 22, 14, RGB(255, 255, 255), tv ? T_LEFT | T_SHADOW : T_LEFT, npads > 0 ? "Controller + GamePad" : "GamePad");
}
static void chrome_build(void) {
    static Img *logo; static bool tried; if (!tried) { logo = plat_img_load("bd_logo"); tried = true; }
    /* TV, console layout */
    tgt = &bg_con; plat_rect_grad(0, 0, 1280, 720, RGB(255, 200, 222), RGB(150, 104, 190));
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
    tgt = &bg_thr; plat_rect_grad(0, 0, 1280, 720, RGB(255, 196, 218), RGB(176, 120, 200));
    for (int i = 0; i < 9; i++) { float y = 40 + i * 82; plat_circle(i % 2 ? 14 : 1266, y, 22 + (i % 3) * 6, RGBA(255, 255, 255, 60)); plat_circle(i % 2 ? 30 : 1250, y + 40, 10, RGBA(255, 255, 255, 40)); }
    /* GamePad */
    tgt = &bg_pad; plat_rect_grad(0, 0, 854, 480, RGB(255, 200, 222), RGB(150, 100, 190));
    /* the side margins continue the touch screen's own gradient so the whole GamePad reads as one surface */
    plat_rect_grad(0, 0, 107, 480, RGB(78, 42, 92), RGB(34, 18, 52)); plat_rect_grad(747, 0, 107, 480, RGB(78, 42, 92), RGB(34, 18, 52));
    for (int i = 0; i < 8; i++) {
        int x = PADB[i].x, y = PADB[i].y;
        plat_rrect(x, y, 91, 100, 18, RGBA(255, 255, 255, 34)); plat_rrect_line(x, y, 91, 100, 18, RGB(255, 170, 205));
        plat_text(x + 45, y + 22, 40, RGB(255, 255, 255), T_CENTER | T_SHADOW, PADB[i].big); plat_text(x + 45, y + 74, 12, RGB(255, 225, 240), T_CENTER, PADB[i].cap);
    }
    bg_gen++; tgt = &scr[0]; cur = 0; bg_sig = (net_state > 0) * 2 + (npads > 0) * 4 + pad_seen;
}
static void fb_backdrops(void) {
    bg_con = (Surf){ calloc(1280 * 720, 4), 1280, 720, 1280 * 4 }; bg_thr = (Surf){ calloc(1280 * 720, 4), 1280, 720, 1280 * 4 }; bg_pad = (Surf){ calloc(854 * 480, 4), 854, 480, 854 * 4 };
    for (int i = 0; i < 16; i++) { pet[i].x = (float)((i * 197) % 1280); pet[i].y = (float)((i * 89) % 720); pet[i].v = 0.6f + (i % 5) * 0.25f; pet[i].ph = (float)i; pet[i].s = 4 + (i % 4); }
    if (bg_con.px && bg_thr.px && bg_pad.px) chrome_build();
}
static bool wiiu_video_init(void) {
    OSScreenInit();
    fbtv.size = OSScreenGetBufferSizeEx(SCREEN_TV); fbdr.size = OSScreenGetBufferSizeEx(SCREEN_DRC);
    fbtv.mem = MEMAllocFromDefaultHeapEx(fbtv.size, 0x100); fbdr.mem = MEMAllocFromDefaultHeapEx(fbdr.size, 0x100);
    if (!fbtv.mem || !fbdr.mem) { wlog("out of memory for the screens"); return false; }
    memset(fbtv.mem, 0, fbtv.size); memset(fbdr.mem, 0, fbdr.size);
    fb_backdrops(); if (!bg_con.px || !bg_thr.px || !bg_pad.px) { wlog("out of memory for the backdrops"); return false; }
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
typedef struct { int x0, y0, x1, y1; } Rc;
/* copy the backdrop into d, skipping rectangles (sorted left to right) that will be overwritten anyway */
static void bg_copy(Surf *d, const Surf *bg, const Rc *cv, int nc) {
    for (int y = 0; y < d->h; y++) {
        uint8_t *dr = d->px + (size_t)y * d->pitch; const uint8_t *br = bg->px + (size_t)y * bg->pitch; int x = 0;
        for (int i = 0; i < nc; i++) if (y >= cv[i].y0 && y < cv[i].y1) { if (cv[i].x0 > x) memcpy(dr + x * 4, br + x * 4, (size_t)(cv[i].x0 - x) * 4); x = cv[i].x1; }
        if (x < d->w) memcpy(dr + x * 4, br + x * 4, (size_t)(d->w - x) * 4);
    }
}
/* nearest-neighbour integer upscale of src into d at (dx,dy) */
/* nearest-neighbour integer upscale of src into d at (dx,dy). With prev (a copy of what this buffer half already shows) only the changed part of each row is
 * written and flushed: the framebuffer is slow memory, so not touching unchanged pixels (menus, backgrounds, the countdown) is where the time goes. */
static void scale_diff(Surf *d, int dx, int dy, const Surf *src, int k, uint32_t *prev, bool flush) {
    static uint32_t line[1280];   /* built in cached memory: the framebuffer is slow to read back, so rows are only ever written */
    for (int sy = 0; sy < src->h; sy++) {
        const uint32_t *sr = (const uint32_t *)(src->px + (size_t)sy * src->pitch); int x0 = 0, x1 = src->w - 1;
        if (prev) {
            uint32_t *pr = prev + (size_t)sy * src->w;
            while (x0 <= x1 && sr[x0] == pr[x0]) x0++;
            if (x0 > x1) continue;
            while (sr[x1] == pr[x1]) x1--;
            memcpy(pr + x0, sr + x0, (size_t)(x1 - x0 + 1) * 4);
        }
        int n = x1 - x0 + 1;
        if (k == 1) { uint32_t *r0 = (uint32_t *)(d->px + (size_t)(dy + sy) * d->pitch) + dx + x0; memcpy(r0, sr + x0, (size_t)n * 4); if (flush) DCFlushRange(r0, (uint32_t)n * 4); continue; }
        uint32_t *o = line; for (int x = x0; x <= x1; x++) { uint32_t v = sr[x]; for (int j = 0; j < k; j++) *o++ = v; }
        for (int r = 0; r < k; r++) { uint32_t *dst = (uint32_t *)(d->px + (size_t)(dy + sy * k + r) * d->pitch) + dx + x0 * k; memcpy(dst, line, (size_t)n * k * 4); if (flush) DCFlushRange(dst, (uint32_t)n * k * 4); }
    }
}
static void scale_into(Surf *d, int dx, int dy, const Surf *src, int k) { scale_diff(d, dx, dy, src, k, NULL, false); }
static void wiiu_present(void) {
    static uint32_t t0, prevz; static uint32_t stage[1280 * 720];
    if (bg_sig != (net_state > 0) * 2 + (npads > 0) * 4 + pad_seen) chrome_build();
    uint32_t z = in.held & (K_ZL | K_ZR); if (z == (K_ZL | K_ZR) && prevz != z) { tv_layout ^= 1; bg_gen++; } prevz = z;
    Fb *fs[2] = { &fbtv, &fbdr }; static const int ids[2] = { SCREEN_TV, SCREEN_DRC };
    /* OSScreen alternates between two halves of its buffer: find which one we are drawing into (a rotating marker pixel at (200,200), which is always overwritten
     * by the game picture afterwards). A full buffer scan (fb_find) is only the last resort - it reads megabytes and used to run every frame. */
    static unsigned mkn; mkn++; uint32_t mk = ((mkn * 0x9E3779B1u) & 0xFFFFFFu) << 8; int slot[2] = { -1, -1 };
    for (int i = 0; i < 2; i++) { Fb *f = fs[i]; if (!f->ok) continue;
        OSScreenPutPixelEx((OSScreenID)ids[i], 200, 200, mk);
        if ((f->base[200 * f->pitch + 200] & 0xFFFFFF00u) != mk) {
            bool hit = false;
            for (int k = 0; k < f->nc && !hit; k++) if ((f->cand[k][200 * f->pitch + 200] & 0xFFFFFF00u) == mk) { f->base = f->cand[k]; hit = true; }
            if (!hit) { uint64_t q = SDL_GetPerformanceCounter(); fb_find(ids[i], f); prof_find += SDL_GetPerformanceCounter() - q; OSScreenPutPixelEx((OSScreenID)ids[i], 200, 200, mk); }
        }
        for (int k = 0; k < f->nc; k++) if (f->cand[k] == f->base) slot[i] = k;
    }
    static uint32_t *snap[2][2][2]; static bool snapok[2][2];   /* [fb][buffer half][3DS screen]: what each half of each display currently shows */
    for (int i = 0; i < 2; i++) {
        Fb *f = fs[i]; Surf d = f->ok ? (Surf){ (uint8_t *)f->base, f->w, f->h, f->pitch * 4 } : (Surf){ (uint8_t *)stage, f->w, f->h, f->w * 4 };
        unsigned *gen = (f->ok && slot[i] >= 0) ? &f->gen[slot[i]] : NULL; bool need_bg = !gen || *gen != bg_gen;
        int sl = gen ? slot[i] : 0; bool fl = f->ok;
        if (!snap[i][sl][0]) { snap[i][sl][0] = calloc(400 * 240, 4); snap[i][sl][1] = calloc(320 * 240, 4); }
        if (need_bg) snapok[i][sl] = false;
        uint32_t *p0 = snapok[i][sl] ? snap[i][sl][0] : NULL, *p1 = snapok[i][sl] ? snap[i][sl][1] : NULL;
        if (!gen) p0 = p1 = NULL;
        if (!p0 && gen) { memset(snap[i][sl][0], 0, 400 * 240 * 4); memset(snap[i][sl][1], 0, 320 * 240 * 4); }
        if (i == 0) {
            if (tv_layout) { Rc cv[1] = { { TV_MX, 0, TV_MX + 1200, 720 } }; if (need_bg) bg_copy(&d, &bg_thr, cv, 1); scale_diff(&d, TV_MX, 0, &scr[0], 3, p0 ? p0 : (gen ? snap[i][sl][0] : NULL), fl && !need_bg); }
            else {
                Rc cv[2] = { { 26, 110, 826, 590 }, { 900, 140, 1220, 380 } }; if (need_bg) bg_copy(&d, &bg_con, cv, 2);
                scale_diff(&d, 26, 110, &scr[0], 2, p0 ? p0 : (gen ? snap[i][sl][0] : NULL), fl && !need_bg); scale_diff(&d, 900, 140, &scr[1], 1, p1 ? p1 : (gen ? snap[i][sl][1] : NULL), fl && !need_bg);
            }
            if (need_bg && f->ok) DCFlushRange(f->base, (uint32_t)f->pitch * f->h * 4);
        } else {   /* the GamePad's side margins hold the touch buttons, which change when pressed: redraw them every frame */
            Rc cv[1] = { { DR_MX, 0, DR_MX + 640, 480 } }; bg_copy(&d, &bg_pad, cv, 1); tgt = &d;
            for (int b = 0; b < 8; b++) if (in.held & PADB[b].k) plat_rrect(PADB[b].x, PADB[b].y, 91, 100, 18, RGBA(255, 170, 205, 150));   /* pressed */
            if (f->ok) for (int y = 0; y < 480; y++) { uint32_t *r = f->base + (size_t)y * f->pitch; DCFlushRange(r, DR_MX * 4); DCFlushRange(r + DR_MX + 640, (854 - DR_MX - 640) * 4); }
            scale_diff(&d, DR_MX, 0, &scr[1], 2, p1 ? p1 : (gen ? snap[i][sl][1] : NULL), fl && !need_bg);
            if (need_bg && f->ok) DCFlushRange(f->base, (uint32_t)f->pitch * f->h * 4);
        }
        if (gen) { *gen = bg_gen; snapok[i][sl] = true; }
        if (!f->ok) for (int y = 0; y < f->h; y++) for (int x = 0; x < f->w; x++) OSScreenPutPixelEx((OSScreenID)ids[i], x, y, stage[y * f->w + x]);
    }
    { uint64_t f0 = SDL_GetPerformanceCounter(); OSScreenFlipBuffersEx(SCREEN_TV); OSScreenFlipBuffersEx(SCREEN_DRC); prof_flip += SDL_GetPerformanceCounter() - f0; }
    tgt = &scr[0]; cur = 0;
    (void)t0;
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
    static const char *KU = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", *KL = "abcdefghijklmnopqrstuvwxyz0123456789"; bool lower = false; char buf[24]; int len = 0, sel = 0; buf[0] = 0; if (cap > 23) cap = 23;
    for (;;) {
        plat_frame_end(); if (!plat_frame_begin()) return false;
        const Input *i = plat_input(); int nk = 36; const char *KEYS = lower ? KL : KU;
        if (i->down & K_LEFT) sel = (sel + nk + 35) % 37; if (i->down & K_RIGHT) sel = (sel + 1) % 37;
        if (i->down & K_UP) sel = sel >= 10 ? sel - 10 : sel; if (i->down & K_DOWN) sel = sel + 10 < 36 ? sel + 10 : (sel < 36 ? 36 : sel);
        int pick = -1; if (i->down & K_A) pick = sel;
        for (int k = 0; k < 36; k++) { int x = 10 + (k % 10) * 30, y = 52 + (k / 10) * 36; if (i->touch_down && i->tx >= x && i->tx < x + 28 && i->ty >= y && i->ty < y + 32) { pick = k; sel = k; } }
        if (pick >= 0 && pick < 36 && len < cap - 1) { buf[len++] = KEYS[pick]; buf[len] = 0; plat_sfx("tap"); }
        bool del = (i->down & K_B) != 0, ok = (i->down & K_START) != 0, cancel = (i->down & K_SELECT) != 0;
        if (pick == 36) ok = true;
        if (i->down & K_X) lower = !lower;   /* X / the Shift key: abc <-> ABC */
        if (i->touch_down && i->ty >= 190) { if (i->tx < 78) lower = !lower; else if (i->tx < 153) del = true; else if (i->tx < 228) cancel = true; else ok = true; }
        if (del && len > 0) buf[--len] = 0;
        if (cancel) return false; if (ok && len > 0) { snprintf(out, cap, "%s", buf); return true; }
        plat_target(0); plat_rect_grad(0, 0, 400, 240, RGB(255, 226, 236), RGB(255, 170, 200));
        plat_text(200, 40, 18, RGB(92, 44, 78), T_CENTER, hint); plat_rrect(90, 90, 220, 54, 14, RGBA(255, 255, 255, 220));
        plat_text(200, 100, 34, RGB(92, 44, 78), T_CENTER, buf[0] ? buf : "_"); plat_text(200, 170, 14, RGB(120, 60, 100), T_CENTER, "A: type   B: delete   X: abc/ABC   +: OK   -: cancel");
        plat_target(1); plat_rect_grad(0, 0, 320, 240, RGB(70, 40, 90), RGB(40, 20, 60));
        for (int k = 0; k < 36; k++) { int x = 10 + (k % 10) * 30, y = 52 + (k / 10) * 36; plat_rrect(x, y, 28, 32, 8, k == sel ? RGB(255, 143, 180) : RGBA(255, 255, 255, 60)); char c[2] = { KEYS[k], 0 }; plat_text(x + 14, y + 6, 20, RGB(255, 255, 255), T_CENTER, c); }
        plat_rrect(10, 196, 66, 32, 8, lower ? RGB(255, 143, 180) : RGBA(255, 255, 255, 60)); plat_text(43, 202, 16, RGB(255, 255, 255), T_CENTER, lower ? "abc" : "ABC");
        plat_rrect(85, 196, 66, 32, 8, RGBA(255, 255, 255, 60)); plat_text(118, 202, 16, RGB(255, 255, 255), T_CENTER, "Delete");
        plat_rrect(160, 196, 66, 32, 8, RGBA(255, 255, 255, 60)); plat_text(193, 202, 16, RGB(255, 255, 255), T_CENTER, "Cancel");
        plat_rrect(235, 196, 75, 32, 8, sel == 36 ? RGB(255, 143, 180) : RGB(120, 200, 140)); plat_text(272, 202, 16, RGB(255, 255, 255), T_CENTER, "OK");
    }
}
#else
bool plat_kbd(const char *hint, char *out, int cap) { const char *k = getenv("BD_KBD"); if (!k || !*k) return false; snprintf(out, cap, "%s", k); return true; }
#endif
