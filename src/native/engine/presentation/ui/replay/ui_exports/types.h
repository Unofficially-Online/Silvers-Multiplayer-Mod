/* UI exports, the limits, the census row and the modes (tests and core/gate.c read them; both builds). */

/* ---- Limits and the captured call's record ---- */

#define UX_STOP_REASON 195u /* docs/LOCKSTEP-REGISTRY.txt */
#define UX_MAX 4096u
#define UX_STUB 16u
#define UX_RING 8192u
#define UX_ROWS_PER_EXPORT 4u
#define UX_ROWS_PER_TICK 64u
#define UX_PAGE_BYTES (UX_MAX * UX_STUB + 0x1000u)
#define UX_KINDS 12u      /* arguments per relayed export */
#define UX_STRING 64u
#define UX_RECORD 200u    /* encoded bytes per captured call */
#define UX_QUEUE 64u
/* One census row: written by ux_record on any thread, read by ux_row_text. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick;
    uint32_t index;
    uint8_t thread, blocked;
} ux_row_t;
enum {
    UX_OFF = 0,
    UX_OBSERVE = 1,
    UX_BLOCK = 2
};
