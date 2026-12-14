/* Floating-point modes, thread hook, sampling limits and restore record. */

#define FPENV_STOP_REASON 158u
#define FPENV_HOOK_PTR X4_RVA_THREAD_START_HOOK_POINTER
#define FPENV_HOOK_FN 0x96350u
#define FPENV_TARGET 0x1f80u
#define FPENV_CONTROL 0xffc0u
#define FPENV_SAMPLE_TICKS 600u
#define FPENV_MAX_RECORDS 1024u
enum {
    FPENV_OFF,
    FPENV_DEFAULT,
    FPENV_OBSERVE
};

/* ---- State ---- */

typedef void (*fpenv_hook_fn)(void);
typedef struct {
    DWORD id;
    unsigned before;
} fpenv_record;
