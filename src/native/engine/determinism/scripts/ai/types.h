#define AI_WORD X4_RVA_AI_DIRECTOR_MOVE_EXEC_STATE_RUN_CALL_WORD
#define AI_ORIGINAL X4_RVA_EXEC_STATE_RUN
typedef void (*ai_run_fn)(void *);
typedef struct {
    uint64_t tick, calls, script_hash, pc_before, pc_after, rng_before, rng_after;
    char script[96];
} ai_sample;

typedef struct ai_origin_frame {
    struct ai_origin_frame *previous;
    void *exec;
    uintptr_t value;
    uint64_t id;
    unsigned valid;
} ai_origin_frame;
typedef struct ai_origin_dispatch {
    struct ai_origin_dispatch *previous;
    ai_origin_frame *owner;
    unsigned consumed;
} ai_origin_dispatch;

typedef int (*ai_script_reader)(const void *, void *, size_t);
