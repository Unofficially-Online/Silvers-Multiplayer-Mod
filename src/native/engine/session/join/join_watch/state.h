/* Join watch part: the watched objects and the rows' limits. Included by session/join/join_watch.h only. */

/* ---- The join watch (diagnostic) ---- */

/* native_gate_join_watch (diagnostic, off): up to 8 objects by portable ID, one JOIN_WATCH row per object and
 * ancestor up to the sector at the saver's capture (side s), the joiner's admission after GRAVD (j) and after
 * the steps T+1 and T+2 on every side (t, u): what the radar's gather reads per level, both views' cached
 * parents, children and flags, and the object's radar unit. Read only, apart from X4's const predicates. */
#define JOIN_WATCH_MAX 8u
#define JOIN_WATCH_LEVELS 7u
#define JOIN_WATCH_PARENT 0x70u
#define JOIN_WATCH_FLAGS 0x1e4u
/* JOIN_WATCHRAW: the object's first bytes (a medium ship is larger than 0x800) */
#define JOIN_WATCH_RAW 0x1400u
#define JOIN_WATCH_REQ 0x318u /* and what this pointer of it points at (a weapon's fire request) */
#define JOIN_WATCH_RAW_REQ 0x100u
#define JOIN_WATCH_MOV 0x200u /* and the movement controller (Positional +0x200) */
#define JOIN_WATCH_RAW_MOV 0x200u
/* and a navigation or pilot controller's Agent (determinism/navigation/travel_snapshot.h) */
#define JOIN_WATCH_RAW_AGENT 0xf90u
/* and its command and probe block */
#define JOIN_WATCH_RAW_CMD 0x400u
/* and a steering model's active behaviour */
#define JOIN_WATCH_RAW_BEH 0x100u
/* The watched objects: set by gate.join_watch, resolved and dumped on the main thread; the hooks below append
 * their rows from any thread through Interlocked indices. */
static struct {
    uint64_t portable[JOIN_WATCH_MAX], runtime[JOIN_WATCH_MAX];
    unsigned n;
    uint64_t tick;
    int armed;
    unsigned char *volatile object[JOIN_WATCH_MAX];
} join_watch;
