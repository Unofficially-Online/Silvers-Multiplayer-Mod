/* Render RNG, part: the neighbours the slot-10 wrapper calls, declared here in both builds (pilot_present
 * calls rsm_frame by this declaration; each is defined by its own module, C or Rust). Included by the
 * umbrella here. */

/* ---- Hooks the wrapper calls (each display module enters in order and leaves in reverse) ---- */

/* Presentation prediction (players/input/pilot_predict.h): a scoped, render-only
 * pose substitution around the original slot 10; inert unless armed. */
static int predict_present_enter(void);
static void predict_present_leave(int entered);
/* Display transforms between two steps (presentation/render/render_display.h): the step's sample first, then
 * after the predictor's entry the frame's offsets; undone before the predictor's exit. */
static void rdisp_sample(void);
static int rdisp_enter(void);
static void rdisp_leave(int entered);
/* The camera's view bank follows the presented own ship (render_display.h). */
static int rdisp_follow_enter(int displayed);
static void rdisp_follow_leave(int entered);
/* The other cameras (a cutscene's, the comm monitor's) follow a displaced object they hang from. */
static int rdisp_others_enter(void);
static void fxc_render(void); /* diagnostics/watches/fx_clock.h */
static void dclk_frame_enter(void);
static void dclk_frame_leave(void); /* presentation/render/display_clock.h */
static void mwatch_render(void); /* diagnostics/watches/map_watch.h */
static void rdisp_others_leave(int entered);
/* Bullets drawn moving between the steps (render_shots.h): the step's sample after rdisp_sample, the swaps
 * after the other cameras; the HUD radar's camera turned with the drawn own ship (render_radar.h). */
static void rshot_sample(void);
static int rshot_enter(void);
static void rshot_leave(int entered);
static int rradar_enter(void);
static void rradar_leave(int entered);
/* This client's own guns at its latest aim, not the replayed one (pilot_aim_present.h): last in, first
 * out. */
static int paimp_enter(void);
static void paimp_leave(int entered);
/* People on foot drawn moving between the steps, and the per-frame walk trace (render_foot.h): the sample
 * after rshot_sample, the swaps after rshot_enter, the frame's row after the original. */
static void rfoot_sample(void);
static int rfoot_enter(void);
static void rfoot_leave(int entered);
static void rfoot_frame(void);
/* What moves on screen frame by frame (render_smooth.h, a diagnostic): the sample before rshot_sample takes
 * the bullet notes; the frame's reading right before the original. Reads only. */
static void rsm_sample(void);
static void rsm_frame(void);
/* Slot 10 inside the presentation scope (players/slots/pilot_present.h); the original alone when off. */
static void pres_render_call(render_rng_fn original, void *self);
static int scl_ring_enter(void);
static void
scl_ring_leave(int entered); /* presentation/ui/scan_long.h: slot 1's charge ring by the display clock */
/* The map and the fullscreen menus in an extra frame, and the measurement of every call (ui_frames.h). */
static void uif_frame(volatile uint64_t *word);
