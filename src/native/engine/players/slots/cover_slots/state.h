/* Cover slots, part: the state of the keys, the readers and the rows. */

#include "players/slots/cover_slots/c_shared.h"
static unsigned pcov_own_slot_test; /* tests: this client's own slot */
static unsigned char *(*pcov_view_test)(void); /* tests: the presentation's player */
static volatile LONG64 pcov_keys[2], pcov_key_slots[PILOT_SLOTS + 1], pcov_shown, pcov_held, pcov_none,
        pcov_faults, pcov_reads_slot[PCOV_READS], pcov_reads_stock[PCOV_READS];
static unsigned char
        pcov_last_state[PILOT_SLOTS +
                        1]; /* the notice state of each slot's last cover key (2 on, 0x14 off, 0x22 none) */
/* Each slot's last cover key as X4 left it: who the ship's pilot was (Ship slot 1072: P the slot's player, n
 * another entity, 0 nobody), then whether the ship and the player wear a cover (y/n). */
static char pcov_last_key[PILOT_SLOTS + 1][4];
