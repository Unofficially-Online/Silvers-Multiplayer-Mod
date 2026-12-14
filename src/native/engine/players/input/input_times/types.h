/* Input times, part: the module's types and constants; it defines no variable and no function.
 * Included first by input_times.h. */

#define ITIME_RING 64u
#define ITIME_BINS 1600u
enum {
    ITIME_KEYS,
    ITIME_MOUSE,
    ITIME_CAPTURE,
    ITIME_SEND,
    ITIME_PERMIT,
    ITIME_STAGES
};
enum {
    ITIME_PERIOD,
    ITIME_KEYS_CAPTURE,
    ITIME_MOUSE_CAPTURE,
    ITIME_CAPTURE_SEND,
    ITIME_SEND_PERMIT,
    ITIME_PERMIT_START,
    ITIME_START_APPLY,
    ITIME_ALL,
    ITIME_SPANS
};
typedef struct {
    uint64_t tick;
    int64_t at[ITIME_STAGES];
} itime_row;
