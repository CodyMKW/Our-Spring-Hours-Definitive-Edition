/* bd_net.c — online client. Protocol: see bd/relay/hub.js. */
#include "bd_net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bd.h"

#ifndef BD_PLATFORM
#define BD_PLATFORM "3ds"     /* what the relay shows next to our name: 3ds, wiiu (web clients say web) */
#endif
#ifndef BD_RELAY_URL
#define BD_RELAY_URL "http://bdonlinerelay.codymkw.workers.dev/"     /* replaced by sdmc:/3ds/BlossomDrop/online.txt, or at build time with -DBD_RELAY_URL */
#endif
#define INMAX 40
#define OUTMAX 32
typedef struct { unsigned to; char type[8]; char data[2200]; bool fl; } Out;

static char url[256], key[24], myName[24], room[10], err[96];
static unsigned myPid; static int nfr = -1, st = NS_OFF, selfCh, selfSt, polls, rtt, onlineN;
static Friend fr[NET_MAXFR]; static int frN;
static NetFriend peers[NET_MAXFR + 16]; static int peerN;
static NetMsg inq[INMAX]; static int inN;
static Out outq[OUTMAX]; static int outN;
static volatile bool stop; static int64_t srvOff; static bool haveOff; static long lastSeq; static char epoch[24];
static bool started; static char lastReply[72]; static int lastLen;

const char *net_err(void) { return err; }
const char *net_last_reply(void) { return lastReply; }
int net_last_len(void) { return lastLen; }
const char *net_url(void) { return url; }
int net_state(void) { return st; }
unsigned net_my_pid(void) { return myPid; }
const char *net_my_name(void) { return myName; }
static void clean_name(char *dst, size_t cap, const char *src) {   /* printable ASCII only: the relay protocol is line based */
    size_t o = 0; while (*src == ' ') src++;
    for (; *src && o + 1 < cap && o < 20; src++) if ((unsigned char)*src >= 32 && (unsigned char)*src < 127) dst[o++] = *src;
    while (o && dst[o - 1] == ' ') o--; dst[o] = 0;
}
bool net_name_saved(void) { char *d; size_t l; if (plat_store_read("name.txt", &d, &l)) { free(d); return l > 0; } return false; }
void net_set_name(const char *n) {
    char t[24]; clean_name(t, sizeof t, n); if (!t[0]) return;
    plat_store_write("name.txt", t, strlen(t)); snprintf(myName, sizeof myName, "%s", t);
}
int net_friend_count(void) { return nfr; }
const char *net_room(void) { return room; }
int net_rtt(void) { return rtt; }
int net_polls(void) { return polls; }
int net_online_count(void) { return onlineN; }
int64_t net_srv_ms(void) { return (int64_t)plat_time_ms() + srvOff; }
void net_set_self(int ch, int s) { plat_net_lock(); selfCh = ch; selfSt = s; plat_net_unlock(); }
void net_set_room(const char *c) { plat_net_lock(); snprintf(room, sizeof room, "%s", c ? c : ""); for (char *p = room; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; plat_net_unlock(); }
static void seterr(const char *e) { plat_net_lock(); snprintf(err, sizeof err, "%s", e); plat_net_unlock(); }

static void make_key(void) {   /* a random secret per install, so nobody else can answer to our friend id while we are online */
    char *d; size_t n;
    if (plat_store_read("online_key.txt", &d, &n)) { if (n >= 8 && n < 24) { memcpy(key, d, n); key[n] = 0; } free(d); }
    if (!key[0]) {
        static const char A[] = "abcdefghijklmnopqrstuvwxyz0123456789"; unsigned s = (unsigned)plat_time_ms() * 2654435761u ^ (unsigned)myPid;
        for (int i = 0; i < 16; i++) { s = s * 1664525u + 1013904223u; key[i] = A[(s >> 16) % 36]; } key[16] = 0;
        plat_store_write("online_key.txt", key, 16);
    }
}
static void load_cfg(void) {
    snprintf(url, sizeof url, "%s", getenv("BD_RELAY") ? getenv("BD_RELAY") : BD_RELAY_URL);
    char *d; size_t n;
    if (plat_store_read("online.txt", &d, &n)) {
        char *e = d; while (e < d + n && *e != '\n' && *e != '\r') e++; *e = 0; char *b = d; while (*b == ' ') b++;
        if (!strncmp(b, "http", 4)) snprintf(url, sizeof url, "%s", b);
        free(d);
    }
}

/* ---- thread --------------------------------------------------------------------------------------------- */
static void field(char *dst, int cap, const char *s, int len) { if (len >= cap) len = cap - 1; memcpy(dst, s, len); dst[len] = 0; }
static NetFriend tpeers[NET_MAXFR + 16]; static NetMsg tmsg[INMAX];     /* scratch for the worker thread only */
static void parse(char *resp) {   /* runs without the lock; commits at the end */
    char *save = NULL; int pc = 0, mc = 0; char e[96] = ""; int64_t T = 0; char hep[24] = ""; bool epochChanged = false;
    for (char *ln = strtok_r(resp, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
        if (ln[0] == 0 || ln[1] != '=') continue; char k = ln[0]; char *v = ln + 2;
        if (k == 'H') { snprintf(hep, sizeof hep, "%s", v); if (strcmp(epoch, hep)) { snprintf(epoch, sizeof epoch, "%s", hep); epochChanged = true; } }
        else if (k == 'T') T = atoll(v);
        else if (k == 'E') snprintf(e, sizeof e, "relay: %s", v);
        else if (k == 'o' && pc < NET_MAXFR + 16) {
            char *a = strchr(v, '|'); if (!a) continue; char *b = strchr(a + 1, '|'); if (!b) continue; char *c = strchr(b + 1, '|'); if (!c) continue;
            NetFriend *f = &tpeers[pc++]; memset(f, 0, sizeof *f); f->pid = (unsigned)strtoul(v, NULL, 10); field(f->name, 24, a + 1, (int)(b - a - 1)); f->ch = atoi(b + 1); f->st = atoi(c + 1); f->online = true;
        } else if (k == 'i' && mc < INMAX) {
            char *a = strchr(v, '|'); if (!a) continue; char *b = strchr(a + 1, '|'); if (!b) continue; char *c = strchr(b + 1, '|'); if (!c) continue;
            long seq = atol(v); if (!epochChanged && seq <= lastSeq) continue; if (epochChanged) { epochChanged = false; lastSeq = 0; } lastSeq = seq;
            NetMsg *m = &tmsg[mc++]; m->from = (unsigned)strtoul(a + 1, NULL, 10); field(m->type, 8, b + 1, (int)(c - b - 1)); snprintf(m->data, sizeof m->data, "%s", c + 1);
        }
    }
    plat_net_lock();
    if (T > 0) { srvOff = T + rtt / 2 - (int64_t)plat_time_ms(); haveOff = true; }
    memcpy(peers, tpeers, pc * sizeof(NetFriend)); peerN = pc; onlineN = pc;
    for (int i = 0; i < mc; i++) {
        NetMsg *m = &tmsg[i];
        if (!strcmp(m->type, "sn")) for (int j = 0; j < inN; j++) if (inq[j].from == m->from && !strcmp(inq[j].type, "sn")) { memmove(&inq[j], &inq[j + 1], (inN - j - 1) * sizeof(NetMsg)); inN--; break; }
        if (inN >= INMAX) { memmove(&inq[0], &inq[1], (INMAX - 1) * sizeof(NetMsg)); inN = INMAX - 1; }
        inq[inN++] = *m;
    }
    if (st != NS_OK) st = NS_OK;
    snprintf(err, sizeof err, "%s", e);
    plat_net_unlock();
}
static void worker(void *arg) {
    (void)arg; static char req[9000], resp[12000]; int tick = 0, fails = 0;
    while (!stop) {
        uint64_t t0 = plat_time_ms(); int len = 0;
        plat_net_lock();
        len += snprintf(req + len, sizeof req - len, "p=%u\nk=%s\nn=%s\nc=%d\ns=%d\na=%ld\nr=%s\nd=%s\n", myPid, key, myName, selfCh, selfSt, lastSeq, room, BD_PLATFORM);
        if (tick % 20 == 0) { len += snprintf(req + len, sizeof req - len, "f="); for (int i = 0; i < frN; i++) len += snprintf(req + len, sizeof req - len, "%s%u", i ? "," : "", fr[i].pid); len += snprintf(req + len, sizeof req - len, "\n"); }
        for (int i = 0; i < outN; i++) { if (len > (int)sizeof req - 2400) break; outq[i].fl = true; len += snprintf(req + len, sizeof req - len, "m=%u|%s|%s\n", outq[i].to, outq[i].type, outq[i].data); }
        plat_net_unlock();
        int n = plat_http_post(url, req, len, resp, sizeof resp);
        rtt = (int)(plat_time_ms() - t0);
        plat_net_lock();   /* sent items leave the queue on success; on failure they stay (flag cleared) */
        { int w = 0; for (int i = 0; i < outN; i++) { if (outq[i].fl && n > 0) continue; outq[i].fl = false; if (w != i) outq[w] = outq[i]; w++; } outN = w; }
        plat_net_unlock();
        plat_net_lock(); lastLen = n > 0 ? n : -plat_http_code; { int k = 0; for (int i = 0; n > 0 && i < 70 && resp[i]; i++) lastReply[k++] = (resp[i] == '\n' || resp[i] == '\r') ? '/' : resp[i]; lastReply[k] = 0; if (n <= 0) lastReply[0] = 0; } plat_net_unlock();
        if (n > 0 && !(resp[0] == 'H' && resp[1] == '=')) n = -6;   /* 200 OK but not our hub (e.g. a web page): treat as an error */
        if (n > 0) { fails = 0; tick++; polls++; parse(resp); }
        else {
            fails++; char b[96];
            if (n == -8) snprintf(b, sizeof b, "no HTTP status from the relay (see Info)"); else if (n == -3) snprintf(b, sizeof b, "network service unavailable"); else if (n == -4 || n == -5) snprintf(b, sizeof b, "can't reach the relay (%s)", fails > 2 ? "check Wi-Fi / online.txt" : "retrying"); else if (n == -6) snprintf(b, sizeof b, "reply is not from the relay hub (HTTP %d, see Info)", plat_http_code); else snprintf(b, sizeof b, "relay answered HTTP %d", -n);
            plat_net_lock(); snprintf(err, sizeof err, "%s", b); if (fails >= 3) st = NS_ERROR; plat_net_unlock();
        }
        int target = selfSt == 1 ? 110 : (fails ? 2500 : 1400);
        for (int w = (int)(plat_time_ms() - t0); w < target && !stop; w += 40) { plat_sleep_ms(40); if (selfSt == 0 && w > 250) { plat_net_lock(); bool pend = outN > 0; plat_net_unlock(); if (pend) break; } }
    }
}

/* ---- public ------------------------------------------------------------------------------------------- */
bool net_start(void) {
    if (started) return true;
    memset(err, 0, sizeof err); frN = 0; nfr = -1; inN = outN = peerN = 0; lastSeq = 0; haveOff = false; epoch[0] = 0; srvOff = 0; stop = false;
    load_cfg();
    if (!plat_net_up()) { snprintf(err, sizeof err, "Wi-Fi is off or not connected"); st = NS_ERROR; return false; }
    int n = plat_friends(&myPid, myName, sizeof myName, fr, NET_MAXFR);
    if (n < 0) { nfr = -1; if (!myPid) myPid = 0; }
    else { nfr = n; frN = n; }
    if (n < 0) { char *d; size_t l; if (plat_store_read("name.txt", &d, &l)) { char *z = malloc(l + 1); memcpy(z, d, l); z[l] = 0; free(d); clean_name(myName, sizeof myName, z); free(z); } }   /* no friend profile (Wii U): the name the player typed */
    if (!myPid) {   /* no friend service / no friend code registered: play with a room code instead, under a made-up id */
        unsigned s = (unsigned)plat_time_ms() * 2246822519u; char *d; size_t l;
        if (plat_store_read("online_id.txt", &d, &l)) { myPid = (unsigned)strtoul(d, NULL, 10); free(d); }
        if (!myPid) { myPid = 3000000000u + (s % 900000000u); char b[16]; snprintf(b, sizeof b, "%u", myPid); plat_store_write("online_id.txt", b, strlen(b)); }
        snprintf(err, sizeof err, n < 0 ? "Friend list unavailable - use a room code" : "No friend code registered - use a room code");
        if (!myName[0]) snprintf(myName, sizeof myName, "Player");
    }
    if (!myName[0]) snprintf(myName, sizeof myName, "Player%u", myPid % 1000);
    make_key(); st = NS_CONNECTING; selfSt = 0;
    if (!plat_thread_start(worker, NULL)) { snprintf(err, sizeof err, "couldn't start the network thread"); st = NS_ERROR; return false; }
    started = true; return true;
}
void net_stop(void) { if (!started) return; stop = true; plat_thread_join(); started = false; st = NS_OFF; inN = outN = peerN = 0; }
int net_list(NetFriend *out, int max) {
    plat_net_lock(); int n = 0;
    for (int i = 0; i < peerN && n < max; i++) out[n++] = peers[i];                         /* everyone online who may play with us (friends + room) */
    for (int i = 0; i < frN && n < max; i++) { bool on = false; for (int j = 0; j < peerN; j++) if (peers[j].pid == fr[i].pid) on = true; if (on) continue; NetFriend *f = &out[n++]; memset(f, 0, sizeof *f); f->pid = fr[i].pid; snprintf(f->name, 24, "%s", fr[i].name); }
    plat_net_unlock();
    for (int i = 0; i < n; i++) if (out[i].online) for (int j = 0; j < frN; j++) if (fr[j].pid == out[i].pid && fr[j].name[0] && out[i].name[0] == 0) snprintf(out[i].name, 24, "%s", fr[j].name);
    return n;
}
bool net_pop(NetMsg *m) { plat_net_lock(); bool ok = inN > 0; if (ok) { *m = inq[0]; memmove(&inq[0], &inq[1], (inN - 1) * sizeof(NetMsg)); inN--; } plat_net_unlock(); return ok; }
void net_send(unsigned to, const char *type, const char *data) {
    if (!type[0]) return;
    plat_net_lock();
    if (!strcmp(type, "sn")) for (int i = 0; i < outN; i++) if (!outq[i].fl && outq[i].to == to && !strcmp(outq[i].type, "sn")) { memmove(&outq[i], &outq[i + 1], (outN - i - 1) * sizeof(Out)); outN--; break; }
    if (outN >= OUTMAX) { int d = 0; while (d < outN - 1 && outq[d].fl) d++; memmove(&outq[d], &outq[d + 1], (outN - d - 1) * sizeof(Out)); outN--; }
    Out *o = &outq[outN++]; o->fl = false; o->to = to; snprintf(o->type, sizeof o->type, "%s", type); snprintf(o->data, sizeof o->data, "%s", data ? data : "");
    plat_net_unlock();
}
