/* plat_3ds.c — the real Nintendo 3DS backend: libctru + citro2d/citro3d + ndsp. Built only by devkitARM. */
#include "plat.h"
#include "synth.h"
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static C3D_RenderTarget *tgt[2]; static int cur;
static Input in; static C2D_TextBuf tbuf, mbuf;
static bool audio_ok; static float vol_music = 0.7f, vol_sfx = 0.8f;
#ifndef OSH_DIR
#define OSH_DIR "OurSpringHours"
#endif
static const char *SAVE_DIR = "sdmc:/3ds/" OSH_DIR;

static void flush_dead(void);
struct Img { C2D_SpriteSheet sheet; C2D_Image img; int w, h; };

static void bootlog(const char *msg);
void plat_log(const char *f, ...) { va_list a; va_start(a, f); char b[256]; vsnprintf(b, sizeof b, f, a); va_end(a); svcOutputDebugString(b, strlen(b)); fprintf(stderr, "%s\n", b); bootlog(b); }
uint64_t plat_time_ms(void) { return osGetTime(); }

/* boot.log: a few progress lines so a crash on launch can be located (SD:/3ds/OurSpringHours/boot.log, rewritten each start) */
static void bootlog(const char *msg) {
    static bool first = true; FILE *f = fopen("sdmc:/3ds/" OSH_DIR "/boot.log", first ? "wb" : "ab"); first = false;
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
}
bool plat_init(int argc, char **argv) {
    (void)argc; (void)argv;
    mkdir("sdmc:/3ds", 0777); mkdir(SAVE_DIR, 0777); bootlog("plat_init: start");
    Result rr = romfsInit(); { char b[64]; snprintf(b, 64, "romfsInit -> %08lX", (unsigned long)rr); bootlog(b); }
    gfxInitDefault(); bootlog("gfxInitDefault ok");
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE); bootlog("C3D_Init ok"); C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2); C2D_Prepare(); bootlog("C2D ok");
    tgt[0] = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT); tgt[1] = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(9000); mbuf = C2D_TextBufNew(64);
    mkdir("sdmc:/3ds", 0777); mkdir(SAVE_DIR, 0777);
    { bool n3 = false; APT_CheckNew3DS(&n3); if (n3) osSetSpeedupEnable(true); }   /* only meaningful (and permitted) on a New 3DS */
    if (R_SUCCEEDED(ndspInit())) { audio_ok = true; ndspSetOutputMode(NDSP_OUTPUT_STEREO); bootlog("ndsp ok"); } else bootlog("ndsp unavailable");
    bootlog("plat_init: done");   /* needs dspfirm.cdc on the SD card; fine if absent */
    return true;
}
void plat_exit(void) {
    if (audio_ok) ndspExit();
    C2D_TextBufDelete(tbuf); C2D_TextBufDelete(mbuf); C2D_Fini(); C3D_Fini(); gfxExit(); romfsExit();
}

bool plat_frame_begin(void) {
    if (!aptMainLoop()) return false;
    hidScanInput();
    uint32_t d = hidKeysDown(), h = hidKeysHeld(), u = hidKeysUp();
    static const struct { uint32_t k, b; } MAP[] = { {KEY_A,K_A},{KEY_B,K_B},{KEY_X,K_X},{KEY_Y,K_Y},{KEY_L,K_L},{KEY_R,K_R},{KEY_START,K_START},{KEY_SELECT,K_SELECT},
        {KEY_DUP,K_UP},{KEY_DDOWN,K_DOWN},{KEY_DLEFT,K_LEFT},{KEY_DRIGHT,K_RIGHT},{KEY_ZL,K_ZL},{KEY_ZR,K_ZR},{KEY_CPAD_UP,K_UP},{KEY_CPAD_DOWN,K_DOWN},{KEY_CPAD_LEFT,K_LEFT},{KEY_CPAD_RIGHT,K_RIGHT} };
    in.down = in.held = in.up = 0;
    for (unsigned i = 0; i < sizeof MAP / sizeof *MAP; i++) { if (d & MAP[i].k) in.down |= MAP[i].b; if (h & MAP[i].k) in.held |= MAP[i].b; if (u & MAP[i].k) in.up |= MAP[i].b; }
    touchPosition t; hidTouchRead(&t);
    in.touch_down = (d & KEY_TOUCH) != 0; in.touch_up = (u & KEY_TOUCH) != 0; in.touch_held = (h & KEY_TOUCH) != 0;
    if (in.touch_held) { in.dx = in.touch_down ? 0 : t.px - in.tx; in.dy = in.touch_down ? 0 : t.py - in.ty; in.tx = t.px; in.ty = t.py; } else in.dx = in.dy = 0;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW); flush_dead(); C2D_TextBufClear(tbuf);
    C2D_TargetClear(tgt[0], C2D_Color32(0, 0, 0, 255)); C2D_TargetClear(tgt[1], C2D_Color32(0, 0, 0, 255));
    cur = 0; C2D_SceneBegin(tgt[0]);
    return true;
}
void plat_frame_end(void) { C3D_FrameEnd(0); }
void plat_target(int s) { cur = s; C2D_SceneBegin(tgt[s]); }
const Input *plat_input(void) { return &in; }

static inline u32 C(uint32_t c) { return C2D_Color32(c >> 24, (c >> 16) & 255, (c >> 8) & 255, c & 255); }

/* ---- images */
Img *plat_img_load(const char *name) {
    char p[160]; snprintf(p, sizeof p, "romfs:/gfx/%s.t3x", name);
    C2D_SpriteSheet s = C2D_SpriteSheetLoad(p); if (!s) return NULL;
    Img *im = calloc(1, sizeof *im); im->sheet = s; im->img = C2D_SpriteSheetGetImage(s, 0); im->w = im->img.subtex->width; im->h = im->img.subtex->height; return im;
}
/* A sheet can still be referenced by draw calls queued this frame, so freeing is deferred to the next frame start. */
static Img *dead[32]; static int ndead;
static void flush_dead(void) { for (int i = 0; i < ndead; i++) { C2D_SpriteSheetFree(dead[i]->sheet); free(dead[i]); } ndead = 0; }
void plat_img_free(Img *im) { if (!im) return; if (ndead >= 32) { C3D_FrameSync(); flush_dead(); } dead[ndead++] = im; }
int plat_img_w(const Img *im) { return im->w; }
size_t plat_img_bytes(const Img *im) { (void)im; return 0; }
int plat_img_h(const Img *im) { return im->h; }
static void tint_of(C2D_ImageTint *t, uint32_t c) {      /* RGB modulates by darkening toward black, alpha = opacity */
    float dim = 1.0f - (float)(((c >> 24) & 255) + ((c >> 16) & 255) + ((c >> 8) & 255)) / (3 * 255.0f);
    u32 col = C2D_Color32(0, 0, 0, c & 255);
    for (int i = 0; i < 4; i++) C2D_SetImageTint(t, (C2D_Corner)i, col, dim);
}
void plat_img_draw(const Img *im, float x, float y, float sx, float sy, float rot, uint32_t tint) {
    if (!im) return; C2D_ImageTint t; tint_of(&t, tint);
    if (rot == 0) C2D_DrawImageAt(im->img, x, y, 0.5f, &t, sx, sy);
    else C2D_DrawImageAtRotated(im->img, x + im->w * sx / 2, y + im->h * sy / 2, 0.5f, rot, &t, sx, sy);
}
void plat_img_draw_part(const Img *im, int srcx, int srcy, int srcw, int srch, float x, float y, float w, float h, uint32_t tint) {
    if (!im) return; Tex3DS_SubTexture st = *im->img.subtex;
    float du = st.right - st.left, dv = st.bottom - st.top, W = (float)im->w, H = (float)im->h, l = st.left, tp = st.top;
    st.left = l + du * srcx / W; st.right = l + du * (srcx + srcw) / W; st.top = tp + dv * srcy / H; st.bottom = tp + dv * (srcy + srch) / H; st.width = srcw; st.height = srch;
    C2D_Image part = { im->img.tex, &st }; C2D_ImageTint t; tint_of(&t, tint);
    C2D_DrawImageAt(part, x, y, 0.5f, &t, w / srcw, h / srch);
}

/* ---- shapes */
void plat_rect(float x, float y, float w, float h, uint32_t c) { C2D_DrawRectSolid(x, y, 0.5f, w, h, C(c)); }
void plat_rect_grad(float x, float y, float w, float h, uint32_t t, uint32_t b) { C2D_DrawRectangle(x, y, 0.5f, w, h, C(t), C(t), C(b), C(b)); }
void plat_circle(float x, float y, float r, uint32_t c) { C2D_DrawCircleSolid(x, y, 0.5f, r, C(c)); }
void plat_ring(float x, float y, float r, float th, uint32_t c) {
    int n = r < 12 ? 12 : (r < 40 ? 24 : 40); float pa = r, pb = 0; u32 col = C(c);
    for (int i = 1; i <= n; i++) { float a = i * 6.2831853f / n, nx = x + cosf(a) * r, ny = y + sinf(a) * r; if (i == 1) { pa = x + r; pb = y; } C2D_DrawLine(pa, pb, col, nx, ny, col, th < 1 ? 1 : th, 0.5f); pa = nx; pb = ny; }
}
void plat_line(float x0, float y0, float x1, float y1, float th, uint32_t c) { C2D_DrawLine(x0, y0, C(c), x1, y1, C(c), th < 1 ? 1 : th, 0.5f); }
void plat_rrect(float x, float y, float w, float h, float r, uint32_t c) {
    if (r > h / 2) r = h / 2; if (r > w / 2) r = w / 2; u32 col = C(c); int n = (int)ceilf(r);
    for (int i = 0; i < n; i++) { float dy = r - i - 0.5f, inset = r - sqrtf(fmaxf(0, r * r - dy * dy)); C2D_DrawRectSolid(x + inset, y + i, 0.5f, w - inset * 2, 1, col); C2D_DrawRectSolid(x + inset, y + h - 1 - i, 0.5f, w - inset * 2, 1, col); }
    if (h - 2 * n > 0) C2D_DrawRectSolid(x, y + n, 0.5f, w, h - 2 * n, col);
}
void plat_rrect_line(float x, float y, float w, float h, float r, uint32_t c) {
    plat_rect(x + r, y, w - 2 * r, 1, c); plat_rect(x + r, y + h - 1, w - 2 * r, 1, c); plat_rect(x, y + r, 1, h - 2 * r, c); plat_rect(x + w - 1, y + r, 1, h - 2 * r, c);
    plat_line(x + 1, y + r, x + r, y + 1, 1, c); plat_line(x + w - 1, y + r, x + w - r, y + 1, 1, c); plat_line(x + 1, y + h - r, x + r, y + h - 1, 1, c); plat_line(x + w - 1, y + h - r, x + w - r, y + h - 1, 1, c);
}

/* ---- text: advance widths cached per code point (scale 1) so wrapping never touches the glyph buffer */
static float *adv; 
static float cp_adv(uint32_t cp) {
    if (cp >= 0x10000) return 0; if (!adv) adv = calloc(0x10000, sizeof(float));
    if (adv[cp] == 0) {
        char s[8]; int n = 0;
        if (cp < 0x80) s[n++] = (char)cp; else if (cp < 0x800) { s[n++] = 0xC0 | (cp >> 6); s[n++] = 0x80 | (cp & 63); } else { s[n++] = 0xE0 | (cp >> 12); s[n++] = 0x80 | ((cp >> 6) & 63); s[n++] = 0x80 | (cp & 63); }
        s[n] = 0; C2D_TextBufClear(mbuf); C2D_Text t; C2D_TextParse(&t, mbuf, s); float w = 0, h = 0; C2D_TextGetDimensions(&t, 1, 1, &w, &h); adv[cp] = w > 0 ? w : 0.001f;
    }
    return adv[cp];
}
static uint32_t next_cp(const char **p) {
    const unsigned char *s = (const unsigned char *)*p; uint32_t c = *s;
    if (c < 0x80) { *p += 1; return c; } if ((c & 0xE0) == 0xC0) { *p += 2; return ((c & 31) << 6) | (s[1] & 63); }
    if ((c & 0xF0) == 0xE0) { *p += 3; return ((c & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63); } *p += 4; return '?';
}
#define SC(size) ((size) / 30.0f)
float plat_text_w(float size, const char *s) { float w = 0; while (*s) { uint32_t c = next_cp(&s); w += cp_adv(c); } return w * SC(size); }
void plat_text(float x, float y, float size, uint32_t c, int fl, const char *s) {
    if (!*s) return; C2D_Text t; C2D_TextParse(&t, tbuf, s); C2D_TextOptimize(&t); float sc = SC(size), w = plat_text_w(size, s);
    if ((fl & 3) == T_CENTER) x -= w / 2; else if ((fl & 3) == T_RIGHT) x -= w;
    if (fl & T_SHADOW) C2D_DrawText(&t, C2D_WithColor, x + 1, y + 1, 0.5f, sc, sc, C2D_Color32(0, 0, 0, ((c & 255) * 3) / 5));
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, sc, sc, C(c));
}

/* ---- storage / assets */
bool plat_store_read(const char *n, char **d, size_t *len) {
    char p[256]; snprintf(p, sizeof p, "%s/%s", SAVE_DIR, n); FILE *f = fopen(p, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); *d = malloc(L + 1); size_t r = fread(*d, 1, L, f); (void)r; (*d)[L] = 0; *len = L; fclose(f); return true;
}
bool plat_store_write(const char *n, const char *d, size_t len) {
    char p[256]; snprintf(p, sizeof p, "%s/%s", SAVE_DIR, n); FILE *f = fopen(p, "wb"); if (!f) return false; fwrite(d, 1, len, f); fclose(f); return true;
}
void plat_store_remove(const char *n) { char p[256]; snprintf(p, sizeof p, "%s/%s", SAVE_DIR, n); remove(p); }
bool plat_asset_read(const char *n, char **d, size_t *len) {
    char p[256]; snprintf(p, sizeof p, "romfs:/%s", n); FILE *f = fopen(p, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); *d = malloc(L + 1); size_t r = fread(*d, 1, L, f); (void)r; (*d)[L] = 0; *len = L; fclose(f); return true;
}

/* ---- audio: ndsp channel 0 = music loop, channels 1-6 = sound effects (round robin) */
#define NSFX 14
static struct { const char *name; int16_t *pcm; size_t n; } sfxc[NSFX]; static int nsfxc;
static ndspWaveBuf mwb, swb[6]; static int16_t *mpcm; static char mname[16]; static int nextch;
/* ndsp's DSP reads sample data straight from memory, so it MUST live in linear (physically contiguous) memory — plain malloc'd buffers play silence. */
static int16_t *to_linear(int16_t *src, size_t n) {
    int16_t *d = linearAlloc(n * sizeof(int16_t)); if (d) memcpy(d, src, n * sizeof(int16_t)); free(src); return d;
}
static void play_buf(int ch, ndspWaveBuf *wb, int16_t *pcm, size_t n, bool loop, float vol) {
    ndspChnReset(ch); ndspChnSetInterp(ch, NDSP_INTERP_LINEAR); ndspChnSetRate(ch, SYN_RATE); ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    float mix[12] = { vol, vol }; ndspChnSetMix(ch, mix);
    memset(wb, 0, sizeof *wb); wb->data_vaddr = pcm; wb->nsamples = n; wb->looping = loop; DSP_FlushDataCache(pcm, n * 2); ndspChnWaveBufAdd(ch, wb);
}
void plat_set_volume(float m, float s) { vol_music = m; vol_sfx = s; if (audio_ok && mpcm) { float mix[12] = { vol_music * 0.8f, vol_music * 0.8f }; ndspChnSetMix(0, mix); } }
void plat_sfx(const char *name) {
    if (!audio_ok || vol_sfx <= 0) return;
    int16_t *pcm = NULL; size_t n = 0;
    for (int i = 0; i < nsfxc; i++) if (!strcmp(sfxc[i].name, name)) { pcm = sfxc[i].pcm; n = sfxc[i].n; }
    if (!pcm) { size_t k; pcm = synth_sfx(name, &k); if (!pcm || nsfxc >= NSFX) { free(pcm); return; } pcm = to_linear(pcm, k); if (!pcm) return; sfxc[nsfxc].name = strdup(name); sfxc[nsfxc].pcm = pcm; sfxc[nsfxc].n = k; nsfxc++; n = k; }
    int ch = 1 + (nextch++ % 6); play_buf(ch, &swb[ch - 1], pcm, n, false, vol_sfx * 0.9f);
}
void plat_music(const char *mood) {
    if (!audio_ok) return;
    if (!mood) { ndspChnWaveBufClear(0); ndspChnReset(0); if (mpcm) linearFree(mpcm); mpcm = NULL; mname[0] = 0; return; }
    if (!strcmp(mname, mood)) return;
    size_t n; int16_t *pcm = synth_music(mood, &n); if (!pcm) return; pcm = to_linear(pcm, n); if (!pcm) return;
    ndspChnWaveBufClear(0); ndspChnReset(0); svcSleepThread(20 * 1000 * 1000LL); if (mpcm) linearFree(mpcm); mpcm = pcm; snprintf(mname, 16, "%s", mood);
    play_buf(0, &mwb, mpcm, n, true, vol_music * 0.8f);
}

/* ===================================================================== online (friends, HTTP, thread, keyboard) */
static void utf16_name(const u16 *w, int units, char *out, int cap) {
    int o = 0;
    for (int i = 0; i < units && w[i] && o < cap - 4; i++) {
        u32 c = w[i];
        if (c < 0x80) out[o++] = (char)c;
        else if (c < 0x800) { out[o++] = (char)(0xC0 | (c >> 6)); out[o++] = (char)(0x80 | (c & 63)); }
        else { out[o++] = (char)(0xE0 | (c >> 12)); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
    }
    out[o] = 0;
}
static void mii_name(const void *mii, char *out, int cap) { utf16_name((const u16 *)((const u8 *)mii + 0x1A), 10, out, cap); }   /* Mii name: 10 UTF-16LE units at byte 0x1A */
bool plat_net_up(void) { static bool ok; static bool tried; if (!tried) { tried = true; ok = R_SUCCEEDED(acInit()); } u32 st = 0; if (!ok) return false; return R_SUCCEEDED(ACU_GetWifiStatus(&st)) && st != 0; }
int plat_friends(unsigned *myPid, char *myName, int myCap, Friend *out, int max) {
    static bool inited, okinit; if (!inited) { inited = true; okinit = R_SUCCEEDED(frdInit(false)); }
    if (!okinit) return -1;
    FriendKey me; memset(&me, 0, sizeof me);
    if (R_FAILED(FRD_GetMyFriendKey(&me))) return -1;
    *myPid = me.principalId;
    if (myName && myCap > 0) { myName[0] = 0; MiiData m; memset(&m, 0, sizeof m); if (R_SUCCEEDED(FRD_GetMyMii(&m))) mii_name(&m, myName, myCap); }
    static FriendKey keys[100]; static MiiData miis[100]; u32 n = 0;
    if (max > 100) max = 100;
    if (R_FAILED(FRD_GetFriendKeyList(keys, &n, 0, (u32)max))) return -1;
    memset(miis, 0, sizeof miis);
    bool haveMii = n > 0 && R_SUCCEEDED(FRD_GetFriendMii(miis, keys, n));
    static FriendInfo infos[100]; memset(infos, 0, sizeof infos);
    bool haveInfo = n > 0 && R_SUCCEEDED(FRD_GetFriendInfo(infos, keys, n, false, false));   /* screen names, as shown in the Friend List app */
    int cnt = 0;
    for (u32 i = 0; i < n; i++) {
        if (!keys[i].principalId) continue;
        out[cnt].pid = keys[i].principalId; out[cnt].name[0] = 0;
        if (haveInfo) utf16_name((const u16 *)&infos[i].screenName, 11, out[cnt].name, 24);   /* the friend-list nickname first, then the Mii name */
        if (!out[cnt].name[0] && haveMii) mii_name(&miis[i], out[cnt].name, 24);
        if (!out[cnt].name[0]) snprintf(out[cnt].name, 24, "Friend %u", (unsigned)keys[i].principalId);
        cnt++;
    }
    return cnt;
}
int plat_http_code; char plat_http_dbg[64];
int plat_http_post(const char *url, const char *body, int blen, char *out, int cap) {
    static bool inited, okinit; if (!inited) { inited = true; okinit = R_SUCCEEDED(httpcInit(0x4000)); }
    plat_http_code = 0; memset(out, 0, (size_t)cap);
    if (!okinit) return -3;
    httpcContext c; if (R_FAILED(httpcOpenContext(&c, HTTPC_METHOD_POST, url, 1))) return -4;
    httpcSetSSLOpt(&c, SSLCOPT_DisableVerify);
    httpcSetKeepAlive(&c, HTTPC_KEEPALIVE_ENABLED);
    httpcAddRequestHeaderField(&c, "User-Agent", "BlossomDrop-3DS/1");
    httpcAddRequestHeaderField(&c, "Content-Type", "text/plain");
    httpcAddPostDataRaw(&c, (const u32 *)body, (u32)blen);
    int ret = -5; plat_http_dbg[0] = 0;
    Result rb = httpcBeginRequest(&c), rs = -1, rd = -1; u32 code = 0;
    if (R_SUCCEEDED(rb)) {
        rs = httpcGetResponseStatusCode(&c, &code);
        if (R_FAILED(rs)) { code = 0; rs = httpcGetResponseStatusCodeTimeout(&c, &code, 15000000000ULL); }
        plat_http_code = R_SUCCEEDED(rs) ? (int)code : 0;
        if (R_SUCCEEDED(rs) && code == 200) {
            u32 got = 0; rd = httpcDownloadData(&c, (u8 *)out, (u32)(cap - 1), &got);
            out[cap - 1] = 0; ret = (int)strlen(out);   /* measure the buffer ourselves: 'got' proved unreliable */
            if (ret == 0) ret = -5;
        } else if (R_SUCCEEDED(rs)) ret = -(int)code;   /* e.g. -404, -500 */
        else ret = -8;
    }
    snprintf(plat_http_dbg, sizeof plat_http_dbg, "begin %08lX status %08lX dl %08lX", (unsigned long)rb, (unsigned long)rs, (unsigned long)rd);
    httpcCloseContext(&c);
    return ret;
}
static Thread net_thr; static bool net_thr_on; static LightLock net_lock; static bool net_lock_init;
struct ThrArg { void (*fn)(void *); void *arg; }; static struct ThrArg ta;
static void thr_entry(void *p) { struct ThrArg *a = (struct ThrArg *)p; a->fn(a->arg); }
void plat_net_lock(void) { if (!net_lock_init) { LightLock_Init(&net_lock); net_lock_init = true; } LightLock_Lock(&net_lock); }
void plat_net_unlock(void) { LightLock_Unlock(&net_lock); }
bool plat_thread_start(void (*fn)(void *), void *arg) {
    if (net_thr_on) return false;
    if (!net_lock_init) { LightLock_Init(&net_lock); net_lock_init = true; }
    s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    ta.fn = fn; ta.arg = arg; net_thr = threadCreate(thr_entry, &ta, 64 * 1024, prio + 1, -1, false);
    net_thr_on = net_thr != NULL; return net_thr_on;
}
void plat_thread_join(void) { if (!net_thr_on) return; threadJoin(net_thr, 4000000000ULL); threadFree(net_thr); net_thr = NULL; net_thr_on = false; }
void plat_sleep_ms(int ms) { svcSleepThread((s64)ms * 1000000LL); }
bool plat_kbd(const char *hint, char *out, int cap) {
    SwkbdState kb; swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, cap - 1); swkbdSetHintText(&kb, hint);
    out[0] = 0; SwkbdButton b = swkbdInputText(&kb, out, (size_t)cap); return b == SWKBD_BUTTON_CONFIRM && out[0];
}
