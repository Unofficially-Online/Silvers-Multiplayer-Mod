/* Pilot foot body, part: the state of the parts (transport, doors, agent, people) that they write and this
 * module's status row reads; C-declared while those parts are C (also with pilot_foot_body in Rust). */

/* ---- The parts' state, declared here for the status row ---- */

/* players/on_foot/pilot_foot_transport.h: a slot's travel by X4's transporter. */
static int pftr_installed;
static volatile LONG64 pftr_notes, pftr_carried, pftr_skipped, pftr_idle;
static void pftr_install(int on);
/* players/on_foot/pilot_foot_doors.h: X4's doors open for a walking slot as for its own player. */
static int pfdoor_installed;
static volatile LONG64 pfdoor_asks, pfdoor_slot_asks, pfdoor_opened, pfdoor_other_room, pfdoor_far;
static void pfdoor_install(int on);
/* players/on_foot/pilot_foot_agent.h: a slot's player keeps its own crowd agent. */
static int pfagent_installed;
static volatile LONG64 pfagent_checks, pfagent_kept, pfagent_stale, pfagent_foreign, pfagent_removed,
        pfagent_none, pfagent_faults;
static void pfagent_install(int on);
/* players/on_foot/pilot_foot_people.h: people have their click body while any slot walks. */
static int pfppl_installed;
static volatile LONG64 pfppl_changes;
static volatile unsigned char pfppl_cell;
static void pfppl_install(int on);
