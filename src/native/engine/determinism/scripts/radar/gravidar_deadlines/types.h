/* Gravidar deadlines, types part (included first by gravidar_deadlines.h and by rust.h): the domain, the
 * Windows facts (the Linux gate defines its own), the table size, the stop reason and the tick tally. */

/* ---- Constants and platform facts ---- */

#define GDL_DOMAIN 0x58344c4752444c4eULL /* "X4LGRDLN" */
/* The Linux gate (linux/gate_gravidar_deadlines.h) defines these for its executable. */
#ifndef GDL_OWN_PLATFORM
#define GDL_SLOT 0x2b1ff58u            /* U::Sector vtable 0x2b1ea48, slot 674 */
#define GDL_MOVE X4_RVA_SECTOR_MOVE             /* U::Sector::Move */
#define GDL_MOVE_LENGTH 0x2e2u
#define GDL_UNIT_CTOR X4_RVA_ACTIVE_GRAVIDAR_UNIT_CONSTRUCT       /* AI::ActiveGravidarUnit ctor */
#define GDL_UNIT_CTOR_LENGTH 0x1ffu
#define GDL_FIELD X4_OFF_SECTOR_HAS_GRAVIDAR_FIELD
#define GDL_DUE X4_OFF_SECTOR_RADAR_FACTOR_DUE
#define GDL_TLS_READY X4_OFF_THREAD_STATE_INITIALIZED
#define GDL_TLS_TIME X4_OFF_THREAD_STATE_GAME_TIME
#define GDL_TLS_WORD X4_OFF_THREAD_STATE_RNG_STATE
#endif
#define GDL_ATTENTION X4_OFF_COMPONENT_ATTENTION
#define GDL_TABLE 4096u
#define GDL_STOP_REASON 121u
typedef void (*gdl_move_fn)(void *);
typedef struct {
    uint64_t tick, calls, passes, keyed, dueset;
    uint32_t open;
} gdl_tally;
