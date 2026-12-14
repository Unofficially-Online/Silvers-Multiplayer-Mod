/* ---- Tuning ---- */

#define RAHEAD_SHIPS 256u
#define RAHEAD_NEAR 10000.0
#define RAHEAD_FAR 12000.0
#define RAHEAD_LEAD 250.0
#define RAHEAD_TAU 0.1 /* s */
#define RAHEAD_SNAP 60.0 /* m; a larger surprise is shown at once */
#define RAHEAD_SNAP_ANGLE 0.6
#define RAHEAD_RAMP 30.0 /* steps from off to on */
#define RAHEAD_REST 0.02 /* m a step: slower, it's drawn where it is (unless it was drawn ahead) */

/* ---- The table of ships drawn ahead, and the state ---- */

typedef struct {
    uint64_t id, tick;
    unsigned char *object, *parent; /* id 0: free */
    double h; /* steps ahead */
    rdisp_xf g; /* where it will be */
    double dp[3], w[3]; /* its motion a step there; the turn now and there */
    double cp[3], cr[3]; /* the surprise still to be taken */
    double at[3], step[3], body[3]; /* simulated: its place, its motion a step, that in its own axes */
} rahead_ship;

#define RAHEAD_GRAVES 16u
#define RAHEAD_KINDS 12u
#define RAHEAD_HUD 64u
