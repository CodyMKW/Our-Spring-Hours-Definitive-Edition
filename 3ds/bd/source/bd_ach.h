/* bd_ach.h — achievements for the standalone Blossom Drop.
 * Two audiences: (1) the player (list on Records -> Achievements, popup when one unlocks, saved in bd_ach.txt);
 * (2) the community "3DS Achievements" tracker (github.com/LiamTrader43/3ds-Achievements), which watches game memory:
 *     bd_ach_mem[0] = 'ACH1' magic, bd_ach_mem[1 + i] = 1 once achievement i is earned. tools/gen_ach_defs.py turns the
 *     address of bd_ach_mem (read from the linked ELF by CI) into a definitions.txt for that tracker. */
#ifndef BD_ACH_H
#define BD_ACH_H
#include <stdbool.h>
#include <stdint.h>
#include "bd.h"
#define NACH 24
typedef struct { const char *name, *desc; int pts; } AchDef;
extern const AchDef ACH[NACH];
extern volatile uint32_t bd_ach_mem[32];
void ach_load(void);                                   /* read bd_ach.txt, mirror into bd_ach_mem, re-evaluate from stats (retroactive) */
void ach_check(const MatchCfg *c, const MatchResult *r);   /* call after stats were updated (r may be NULL) */
void ach_reset(void);                                  /* "erase everything" */
bool ach_has(int i);
int  ach_points(void);                                 /* points earned */
int  ach_total_points(void);
int  ach_count(void);
int  ach_pop_new(void);                                /* index of a newly earned achievement not yet shown, or -1 */
#endif
