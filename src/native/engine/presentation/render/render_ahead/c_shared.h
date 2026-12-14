/* The table and the counters: the MoveWorker, once a step; read per frame and by the UI thread without a
 * lock. */
static rahead_ship rahead_ships[RAHEAD_SHIPS];
static int rahead_armed, rahead_on;
static double rahead_ramp;
#ifndef X4MP_RUST_RENDER_AHEAD
static unsigned rahead_count_max;
static uint64_t rahead_steps, rahead_drawn;
#endif
static uint64_t rahead_snaps;
#ifndef X4MP_RUST_RENDER_AHEAD
static uint64_t rahead_full;
#endif
static uint64_t rahead_carried;
#ifndef X4MP_RUST_RENDER_AHEAD
static uint64_t rahead_us_sum, rahead_us_max;
static double rahead_lead_max, rahead_jump_max;
#endif
static double (*rahead_test_h)(void);
static unsigned char *rshot_live(uint64_t id);
static void (*ophud_more_enter)(void),
        (*ophud_more_leave)(void); /* in presentation/ui/own_predict_hud.h's scope */
static unsigned char *paim_slot_target(unsigned slot);
