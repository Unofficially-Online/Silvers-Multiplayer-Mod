/* Pilot slots, part: the updates' state, C in both builds (the status row reads the clocks, the flag's and
 * the lookup's installs and counters; the hooks install the two sites; a test reads the lookup stub's place
 * by name), and pilot_present's site install the hooks call. The updates themselves: update.h. */

/* ---- The slots' updates ---- */

static volatile LONG64 pslot_update_orphans; /* updates left out because the seat's controller was gone */
/* Diagnostics: the update's clock by its two ways (bits) and the pass's tick (status upd=). */
static uint64_t pslot_hook_now, pslot_pass_now, pslot_pass_tick;

/* ---- The take's flight control ---- */

/* The take's bank reset (d84c20) sets the flight control 0x2f4b828 from THIS client's input object. While the
 * slots' call site is re-pointed those three instructions are jumped over: the flight control keeps the
 * slot's own replayed state on every client, also in the takes X4 makes for its own player. */
#define PSLOT_FLAG_SITE 0xd84d9cu /* 48 8b 05 ..: mov rax,[rip+..]; the jump goes to d84db0 */
static const unsigned char pslot_flag_original[2] = {0x48, 0x8b}, pslot_flag_patched[2] = {0xeb, 0x12};
static int pslot_flag_installed;

/* ---- The lookup before the update ---- */

/* When X4's player has no PlayerController (slot 1 on foot, in a transition, dead) X4 skips its own update,
 * and the re-pointed call with it. So the lookup just before (9fe2a9) is re-pointed too: when it answers
 * nothing the slots' updates run right there, with the frame's time. The pass's fallback stays for another
 * image's site. */
/* UniverseFrameUpdate: call 9fc550 (X4's own player's PlayerController) */
#define PSLOT_LOOKUP_SITE 0x9fe2a9u
#define PSLOT_LOOKUP_RVA 0x9fc550u
#define PSLOT_LOOKUP_STUB 0xe0u /* on the slots' near page, after the kill guard's (0xc0) */
static unsigned char pslot_lookup_patched[5];
static int pslot_lookup_installed;
static volatile LONG64 pslot_lookup_empty;
static int pres_site_install(unsigned site, unsigned target, unsigned stub_offset, void *wrapper,
                             unsigned char patched[5]); /* players/slots/pilot_present.h */
static int pres_site_uninstall(unsigned site, unsigned target, const unsigned char patched[5]);
