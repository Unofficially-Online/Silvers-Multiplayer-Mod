/* Timer resolution part: the power throttling record SetProcessInformation takes (test_gate reads it back
 * with GetProcessInformation). Included first by core/timer_resolution.h and by the generated rust.h. */

typedef struct {
    ULONG Version, ControlMask, StateMask;
} full_speed_state;
