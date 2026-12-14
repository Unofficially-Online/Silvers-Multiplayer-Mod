/* ---- Platform facts and limits ---- */

/* The Linux gate (linux/gate_gravidar.h) defines these for its executable, and its own thread access. */
#ifndef AI_SCHED_OWN_PLATFORM
#define AI_SCHED_WORKER 0x6cf1650u
#define AI_SCHED_VTABLE 0x2c68860u
#define AI_SCHED_RUN 0x10ae0e0u
#define AI_SCHED_TRAMPOLINE 0x14b7740u
#define AI_SCHED_RETURN 0x14b779au
#define AI_SCHED_CURSOR 0x288u
#define AI_SCHED_W_READY_LOCK 0x6960
#define AI_SCHED_W_READY 0x6988
#define AI_SCHED_W_LIST 0x68b8
#define AI_SCHED_W_PRIORITY 0x68d0
#define AI_SCHED_W_LIST_LOCK 0x6890
#define AI_SCHED_PUBLISH 0x10b12c0u
#endif
#define AI_SCHED_WINDOW 0x10000u /* bytes of the radar thread's stack searched for Run's frame */
#define AI_SCHED_ENTRIES 0x100000u /* a sector list longer than this is not X4's */
#define AI_SCHED_ORDER_CAP 4096u /* sectors the order (mask 4) can permute */
enum {
    AI_SCHED_GRAVIDAR = 1,
    AI_SCHED_HOLD = 2,
    AI_SCHED_ORDER = 4
};

typedef void (*ai_sched_publish_fn)(void *, unsigned char);
