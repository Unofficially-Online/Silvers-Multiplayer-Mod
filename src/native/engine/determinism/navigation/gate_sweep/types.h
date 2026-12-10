/* Gate sweep, part: X4's gate, its two entries and the transform call, the constants, the records; it
 * defines no variable and no function. Included first by gate_sweep.h. */

#define GSW_GATE_VT 0x2b13b50u /* U::Gate::vftable */
#define GSW_UPDATE_SLOT 674u
#define GSW_TRIGGER_SLOT 1068u
#define GSW_UPDATE 0x5cd320u /* U::Gate::vfunc674: the gate's frame update */
/* first 0x40 bytes */
#define GSW_UPDATE_SHA "ef502bd01afb0ce035769ee5982ae7bb784e76f46f5ce7a750015e7f10321bc9"
#define GSW_TRIGGER 0x5cf940u /* U::Gate::vfunc1068: an object entered the trigger -> the gate pass */
#define GSW_TRIGGER_SIZE 0xd1u
#define GSW_TRIGGER_SHA "75c52273273071230d2e7527f709bd9743c0837e26c59d4ebf144bf193f641a6"
#define GSW_GTR 0x3db8a0u /* U::Component::GetTransformRelativeTo */
#define GSW_GTR_SHA "bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521" /* first 0x40 bytes */
typedef void (*gsw_update_fn)(void *gate);
typedef void (*gsw_trigger_fn)(void *gate, void *object);
typedef void (*gsw_gtr_fn)(void *component, float *inout, double time, void *space, unsigned char flag);

#define GSW_STOP_REASON 229u
#define GSW_ENTRIES 64u
#define GSW_DELAY 3u /* ticks between a noted crossing and its hand-over */
#define GSW_GAP 4u /* the most ticks between two updates of a gate that still make a pair */
#define GSW_NEAR 20000.0f /* a ship farther from a gate is not measured */
typedef struct {
    uint64_t gate_id, ship_id, tick, noted;
    void *gate, *ship;
    float x, y, z; /* the ship's last point outside the slab, on side `side` */
    signed char side; /* +1 / -1: that side; 0: none yet (or a gap in the updates) */
    unsigned char used, pending, taken, touched;
} gsw_entry;
/* X4's functions (gsw_pins), or a test's. */
typedef struct {
    gsw_update_fn update;
    gsw_trigger_fn trigger;
    gsw_gtr_fn gtr;
    double *(*now)(void);
    uint64_t (*tick)(void);
    int (*is_class)(void *component, int cls);
    int (*disc)(void *gate, float *radius, float *half);
} gsw_fns;
