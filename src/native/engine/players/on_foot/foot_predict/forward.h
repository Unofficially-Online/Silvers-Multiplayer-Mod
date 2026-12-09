/* Foot predict, part: what render_display (included before this module) declares of it: the step's
 * sample, the frame's shown camera, the switch. Included at that spot:
 * presentation/render/render_display/sample.h. */

static void fpred_sample(unsigned char *anchor, unsigned char *room, const rdisp_xf *m2, int landed, int air);
static void fpred_frame(double s_cam, double s_time);
static int fpred_leads(void);
static int fpred_pose(rdisp_xf *out);
#ifndef X4MP_RUST_FOOT_PREDICT
static int fpred_armed;
#else
extern int fpred_armed; /* the Rust hub (src/native/rust/engine/players/on_foot/foot_predict/state.rs) */
#endif
