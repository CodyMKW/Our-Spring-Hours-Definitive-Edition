/* bd_net.h — online play client for the standalone Blossom Drop. A background thread polls a small relay (bd/relay/)
 * over HTTP(S); the game thread only touches the queues below (all guarded by plat_net_lock). */
#ifndef BD_NET_H
#define BD_NET_H
#include <stdbool.h>
#include <stdint.h>
#include "plat.h"
#define NET_MAXFR 100
typedef struct { unsigned pid; char name[24]; bool online; int ch, st; } NetFriend;     /* one row of the friends screen */
typedef struct { unsigned from; char type[8]; char data[2200]; } NetMsg;
enum { NS_OFF, NS_CONNECTING, NS_OK, NS_ERROR };

bool net_start(void);                       /* load friend list + settings, start the thread; false = see net_err() */
void net_stop(void);
int  net_state(void);                        /* NS_* */
const char *net_err(void);                   /* last problem, human readable ("" when fine) */
const char *net_url(void);
unsigned net_my_pid(void); const char *net_my_name(void);
bool net_name_saved(void); void net_set_name(const char *n);   /* the name shown to others when there is no friend profile (Wii U / room-code play) */
int  net_friend_count(void);                 /* friends from the 3DS list (-1 = friend service unavailable) */
int  net_list(NetFriend *out, int max);      /* friends (online first) + room-code players; copy under lock */
void net_set_self(int ch, int status);       /* shown to others; status 0 = menu, 1 = in a match */
void net_set_room(const char *code);         /* "" = off. Same code on two consoles = they can play (no friend list needed) */
const char *net_room(void);
bool net_pop(NetMsg *m);                     /* next incoming message (from anyone) */
void net_send(unsigned to, const char *type, const char *data);   /* "sn" messages replace an unsent "sn" to the same player */
int64_t net_srv_ms(void);                    /* relay clock (ms), valid once NS_OK */
int  net_rtt(void);                          /* last request time in ms */
const char *net_last_reply(void); int net_last_len(void);   /* first bytes of the relay's last reply (diagnostics) */
int  net_polls(void); int net_online_count(void);
#endif
