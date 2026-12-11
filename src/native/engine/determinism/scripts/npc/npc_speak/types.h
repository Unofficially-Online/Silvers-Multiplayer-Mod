/* NPC speech family: the defines, X4 function types and records of npc_speak.h .. npc_deadline.h (tests,
 * x4/thunk_emit.h and core/gate.c use them). Included first by determinism/scripts/npc/npc_speak.h and by
 * the generated rust.h. */

/* ---- npc_speak.h ---- */

#define NPC_SPEAK_ENTRY X4_RVA_ENTITY_SPEAK_DATA_SPEAK_NEXT_LINE
#define NPC_SPEAK_LIMIT 1024u
#define NPC_SPEAKERS 128u
typedef void (*npc_speak_fn)(void *);
typedef struct {
    void *object;
    uint64_t entity, request_serial, enqueue, origin, active_enqueue, active_origin, active_start;
    uint64_t active_serial, active_start_event, ready_serial, ready_start_event, ready_duration;
    uint32_t active_page, active_line;
    unsigned active_valid, ready_count;
} npc_speaker;
typedef struct {
    uint32_t state, handle, page, line;
    uint64_t duration, start;
} npc_speak_state;
typedef struct {
    uint64_t tick, ordinal, action, exec, saved, entity, caller, clock, before, after, enqueue, origin;
    npc_speak_state a, b;
} npc_speak_sample;

/* ---- npc_enqueue.h ---- */

#define NPC_ENQUEUE_ENTRY 0x561a10u
#define NPC_ENQUEUE_LIMIT 512u
#define NPC_ENQUEUE_LINES 64u
typedef unsigned char (*npc_enqueue_fn)(void *, void *, int, unsigned char, void *, void *, unsigned, void *);
typedef struct {
    uint64_t tick, ordinal, action, exec, saved, recipients[2], before, after;
    int priority;
    unsigned interrupt, flags, count, result;
    uint32_t lines[NPC_ENQUEUE_LINES][2];
} npc_enqueue_sample;

/* ---- npc_finish.h ---- */

#define NPC_FINISH_ENTRY X4_RVA_ENTITY_SPEAK_DATA_ON_SPEAK_FINISHED
#define NPC_FINISH_LIMIT 1024u
typedef void (*npc_finish_fn)(void *, unsigned char);
typedef struct {
    uint64_t tick, ordinal, enqueue, origin, saved, caller, clock, before, after;
    unsigned interrupted, audio, flags[3];
    npc_speak_state state;
} npc_finish_sample;

/* ---- npc_ready.h ---- */

#define NPC_READY_WORD 0x563fb0u
#define NPC_READY_LIMIT 1024u
typedef struct {
    uint64_t tick, ordinal, enqueue, origin, saved, start_event, generation, duration, estimate, start, clock;
    uint32_t page, line;
    unsigned repeat;
} npc_ready_sample;

/* ---- npc_deadline.h ---- */

#define NPC_DEADLINE_WORD 0x563e80u
#define NPC_DEADLINE_LIMIT 512u
typedef struct {
    uint64_t tick, ordinal, enqueue, origin, saved, start, duration, clock;
    uint32_t page, line;
    unsigned early;
} npc_deadline_sample;
#define SPEECH_TIME_STOP_REASON 120u
#define SPEECH_TIME_RING 256u
typedef struct {
    uint64_t tick, key, duration, start, clock;
    uint32_t page, line;
    unsigned klass, early;
} speech_time_row_t;
