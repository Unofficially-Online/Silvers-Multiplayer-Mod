/* View points in Rust (src/native/rust/determinism/attention/view_points; --rust-view-points): the C side.
 * core/gate.c includes this instead of view_points.h. The module's state is defined in Rust with the C
 * module's names and types (declared extern here). Its functions are static wrappers of the Rust exports, so
 * every caller and every other declaration in the unit stays as it was. The x4vp_c_* functions at the end are
 * what the Rust module asks of its neighbours. The C module remains the default and the reference. */
#ifndef X4_RUST_BRIDGE
#error "the Rust view points need the Rust bridge (-DX4_RUST_BRIDGE)"
#endif
#ifndef X4_API
#define X4_API __attribute__((used))
#endif
#if defined(VIEW_ROW_RING) && VIEW_ROW_RING != 8192u
#error "the Rust view points keep 8192 rows"
#endif
#if defined(VIEW_ROW_CHAIN) && VIEW_ROW_CHAIN != 4u
#error "the Rust view points keep chains of 4"
#endif

/* ---- The module's types and constants: the C module's own (one layout for C and Rust) ---- */

#include "determinism/attention/view_points/types.h"

/* ---- State (Rust: view_points/src/state.rs): the C module's loose names and its structs (types.h) ---- */

extern int view_mode, view_installed;
extern volatile LONG view_active;
extern volatile LONG64 view_failures;
extern view_set_attention_fn view_set_attention_override;
extern struct view_points_arming view_points_arming;
extern CRITICAL_SECTION view_lock;
extern int view_lock_ready;
extern x4_component view_points[VIEW_MAX];
extern unsigned view_count, view_latched;
extern uint64_t view_ids[VIEW_MAX];
extern struct view_points_latched view_points_latched;
extern struct view_points_phantom_set view_points_phantom_set;
extern uint64_t view_tick;
extern unsigned view_depth;
extern struct view_points_counts view_points_counts;
extern unsigned char *view_page;
extern struct view_points_sites view_points_sites;
extern int view_rows_armed;
extern struct view_points_rows view_points_rows;
extern int view_trigger_mode;
extern uint64_t view_trigger_blocked;
extern struct view_points_filter_counts view_points_filter_counts;
extern int view_ui_mode;
extern unsigned (*view_ui_stack_override)(uint32_t *frames, unsigned capacity);
extern void (*view_before_refresh)(uint64_t tick);
extern int (*view_refresh_hold)(void);
extern uint64_t view_refresh_holds;
extern struct view_points_refresh view_points_refresh;
extern void (*view_after_connect)(void *object);
extern uint64_t view_point_floors;
extern struct view_points_phantoms view_points_phantoms;
extern struct view_points_source view_points_source;
extern unsigned char view_slots[VIEW_MAX];
extern const uint32_t x4vp_layout[8];

/* ---- Entry points (Rust: view_points/src/exports.rs) ---- */

void x4vp_roll(void);
int x4vp_evaluate(view_attention_fn native, x4_component object);
uint32_t x4vp_row_trigger_depth(uint32_t *chain, unsigned depth);
uint32_t x4vp_row_trigger_chain(uint32_t *chain);
uint32_t x4vp_row_trigger(void);
int x4vp_trigger_sites_ok(void);
int x4vp_trigger_match(uint32_t trigger);
int x4vp_trigger_apply(x4_component object, int index, int *result);
int x4vp_triggers_arm(int mode);
unsigned x4vp_ui_rvas(void *const *raw, USHORT got, uint32_t *frames);
unsigned x4vp_ui_stack(uint32_t *frames, unsigned capacity);
unsigned x4vp_ui_scope_of(const uint32_t *frames, unsigned n);
unsigned x4vp_ui_scope(void);
int x4vp_ui_apply(x4_component object, int *result);
int x4vp_ui_camera_ok(void);
int x4vp_ui_arm(int mode);
void x4vp_row_note(x4_component object, int level, int camera);
int x4vp_row(uint64_t index, char *out, size_t cap);
void x4vp_caller_add(uint32_t trigger, uint32_t caller);
void x4vp_caller_note(void);
void x4vp_callers_text(char *out, size_t cap);
int x4vp_rows_arm(void);
int x4vp_attention_locked(view_attention_fn native, x4_component object);
int x4vp_attention(x4_component object);
int x4vp_arm(int mode);
int x4vp_owned(void);
int x4vp_check(void);
void x4vp_restore(void);
x4_component x4vp_class_of(x4_component component, int wanted);
x4_component x4vp_zone_of(x4_component component);
void x4vp_refresh_chain(x4_component component);
int x4vp_point_chain_has(x4_component component);
void x4vp_raise_chain(x4_component parent);
void x4vp_connect_attention(x4_component object, int level);
unsigned char *x4vp_stub_near(void);
unsigned char *x4vp_occupied(unsigned char *player);
int x4vp_source_arm(const char *name);
int x4vp_present_arm(double mode);
int x4vp_index_of_slot(unsigned slot);
int x4vp_mask_arm(double mask);
x4_component x4vp_extra_engine_lookup(uint64_t saved, uint64_t *runtime);
int x4vp_extra_arm(double hop, double stagger);
int x4vp_extra_route(const uint64_t *saved, unsigned stops);
int x4vp_extra_latch(uint64_t tick, x4_component *prev, uint64_t *prev_ids, unsigned *prev_n);
int x4vp_frame(uint64_t tick);
int x4vp_frame_latch(uint64_t tick, int refresh);
int x4vp_frame_locked(uint64_t tick);
int x4vp_status(char *out, size_t capacity);

/* ---- The X4 code it patches: the C module's own sites.h ---- */
/* The x4 library's patch sites, the needs lists, x4_require, the page, install and restore stay C; the Rust
 * module calls them through its neighbours. */

#include "determinism/attention/view_points/sites.h"
static inline void view_roll(void) {
    x4vp_roll();
}
static inline void view_refresh_chain(x4_component component) {
    x4vp_refresh_chain(component);
}
#include "determinism/attention/view_cameras.h" /* the simulation's own cutscene cameras as viewers (C) */
static int hyb_point_counts(unsigned i, const void *object);
static int hyb_latch_skip(unsigned slot_index);
static int hyb_latch_own(unsigned slot_index);
static int hyb_latch_begin(uint64_t tick);
static void hyb_latch_check(void);
static void hyb_view_index_set(int index);
static inline int view_evaluate(view_attention_fn native, x4_component object) {
    return x4vp_evaluate(native, object);
}
static inline uint32_t view_row_trigger_depth(uint32_t *chain, unsigned depth) {
    return x4vp_row_trigger_depth(chain, depth);
}
static inline uint32_t view_row_trigger_chain(uint32_t *chain) {
    return x4vp_row_trigger_chain(chain);
}
static inline uint32_t view_row_trigger(void) {
    return x4vp_row_trigger();
}
static inline int view_trigger_sites_ok(void) {
    return x4vp_trigger_sites_ok();
}
static inline int view_trigger_match(uint32_t trigger) {
    return x4vp_trigger_match(trigger);
}
static inline int view_trigger_apply(x4_component object, int index, int *result) {
    return x4vp_trigger_apply(object, index, result);
}
static inline int view_triggers_arm(int mode) {
    return x4vp_triggers_arm(mode);
}
static inline unsigned view_ui_rvas(void *const *raw, USHORT got, uint32_t *frames) {
    return x4vp_ui_rvas(raw, got, frames);
}
static inline unsigned view_ui_stack(uint32_t *frames, unsigned capacity) {
    return x4vp_ui_stack(frames, capacity);
}
static inline unsigned view_ui_scope_of(const uint32_t *frames, unsigned n) {
    return x4vp_ui_scope_of(frames, n);
}
static unsigned scf_quick(unsigned query);
static void scf_compare(unsigned query, unsigned walk, unsigned flags);
static inline unsigned view_ui_scope(void) {
    return x4vp_ui_scope();
}
static inline int view_ui_apply(x4_component object, int *result) {
    return x4vp_ui_apply(object, result);
}
static inline int view_ui_camera_ok(void) {
    return x4vp_ui_camera_ok();
}
static inline int view_ui_arm(int mode) {
    return x4vp_ui_arm(mode);
}
static inline void view_row_note(x4_component object, int level, int camera) {
    x4vp_row_note(object, level, camera);
}
static inline int view_row(uint64_t index, char *out, size_t cap) {
    return x4vp_row(index, out, cap);
}
static inline void view_caller_add(uint32_t trigger, uint32_t caller) {
    x4vp_caller_add(trigger, caller);
}
static inline void view_caller_note(void) {
    x4vp_caller_note();
}
static inline void view_callers_text(char *out, size_t cap) {
    x4vp_callers_text(out, cap);
}
static inline int view_rows_arm(void) {
    return x4vp_rows_arm();
}
static inline int view_attention_locked(view_attention_fn native, x4_component object) {
    return x4vp_attention_locked(native, object);
}
static inline int view_attention(x4_component object) {
    return x4vp_attention(object);
}
static inline int view_arm(int mode) {
    return x4vp_arm(mode);
}
static inline int view_owned(void) {
    return x4vp_owned();
}
static inline int view_check(void) {
    return x4vp_check();
}
static inline void view_restore(void) {
    x4vp_restore();
}
static inline x4_component view_class_of(x4_component component, int wanted) {
    return x4vp_class_of(component, wanted);
}
static inline x4_component view_zone_of(x4_component component) {
    return x4vp_zone_of(component);
}
static inline int view_point_chain_has(x4_component component) {
    return x4vp_point_chain_has(component);
}
static inline void view_recompute(x4_component component) {
    ++view_points_counts.refreshing;
    if (view_set_attention_override) {
        view_set_attention_override(component, 1);
    } else {
        x4_component_set_attention(component, 1);
    }
    --view_points_counts.refreshing;
}
static inline void view_raise_chain(x4_component parent) {
    x4vp_raise_chain(parent);
}
static inline void view_connect_attention(x4_component object, int level) {
    x4vp_connect_attention(object, level);
}
static inline unsigned char *view_stub_near(void) {
    return x4vp_stub_near();
}
static inline unsigned char *view_occupied(unsigned char *player) {
    return x4vp_occupied(player);
}
static inline int view_source_arm(const char *name) {
    return x4vp_source_arm(name);
}
static inline int view_present_arm(double mode) {
    return x4vp_present_arm(mode);
}
static inline int view_index_of_slot(unsigned slot) {
    return x4vp_index_of_slot(slot);
}
static inline int view_mask_arm(double mask) {
    return x4vp_mask_arm(mask);
}
static inline x4_component view_extra_engine_lookup(uint64_t saved, uint64_t *runtime) {
    return x4vp_extra_engine_lookup(saved, runtime);
}
static inline int view_extra_arm(double hop, double stagger) {
    return x4vp_extra_arm(hop, stagger);
}
static inline int view_extra_route(const uint64_t *saved, unsigned stops) {
    return x4vp_extra_route(saved, stops);
}
static inline int view_extra_latch(uint64_t tick, x4_component *prev, uint64_t *prev_ids, unsigned *prev_n) {
    return x4vp_extra_latch(tick, prev, prev_ids, prev_n);
}
static inline int view_frame(uint64_t tick) {
    return x4vp_frame(tick);
}
static inline int view_frame_latch(uint64_t tick, int refresh) {
    return x4vp_frame_latch(tick, refresh);
}
static inline int view_frame_locked(uint64_t tick) {
    return x4vp_frame_locked(tick);
}
static inline int view_status(char *out, size_t capacity) {
    return x4vp_status(out, capacity);
}
/* A dead slot 2..N seated in its own spacesuit has that suit as its view point (the death and seat modules'
 * state). */
static inline x4_component view_dead_suit(unsigned k, uint64_t *runtime) {
    if (!pdeath_armed || k < 2 || k > PILOT_SLOTS) {
        return x4_component_none();
    }
    const pdeath_slot *d = &pdeath_slots[k - 1];
    const pslot_slot *x = &pslots[k];
    if (d->state != PDEATH_DEAD || !d->in_suit || !x->seated || !x->ship || !x->runtime) {
        return x4_component_none();
    }
    *runtime = x->runtime;
    return x4_component_from_pointer(x->ship);
}

/* ---- What the Rust module asks of its neighbours (Rust: view_points/src/neighbours.rs) ---- */

X4_API int x4vp_c_pins(void);
X4_API int x4vp_c_pins(void) {
    return view_pins();
}
X4_API int x4vp_c_site_state(unsigned i);
X4_API int x4vp_c_site_state(unsigned i) {
    return view_site_state(i);
}
X4_API int x4vp_c_call_state(void);
X4_API int x4vp_c_call_state(void) {
    return view_call_state();
}
X4_API int x4vp_c_connect_state(void);
X4_API int x4vp_c_connect_state(void) {
    return view_connect_state();
}
X4_API int x4vp_c_connect_installed(void);
X4_API int x4vp_c_connect_installed(void) {
    return view_connect_call.installed;
}
X4_API unsigned char *x4vp_c_page_near(void);
X4_API unsigned char *x4vp_c_page_near(void) {
    return view_page_near();
}
X4_API int x4vp_c_install_patches(void);
X4_API int x4vp_c_install_patches(void) {
    return view_install_patches();
}
X4_API int x4vp_c_remove_patches(void);
X4_API int x4vp_c_remove_patches(void) {
    return view_remove_patches();
}

/* The C wrappers' addresses: the page and the stub point at them, as the tests compare. */
X4_API uintptr_t x4vp_c_attention_entry(void);
X4_API uintptr_t x4vp_c_attention_entry(void) {
    return (uintptr_t)view_attention;
}
X4_API uintptr_t x4vp_c_connect_entry(void);
X4_API uintptr_t x4vp_c_connect_entry(void) {
    return (uintptr_t)view_connect_attention;
}
X4_API unsigned x4vp_c_vcam_shown(void);
X4_API unsigned x4vp_c_vcam_shown(void) {
    return vcam_shown;
}
X4_API void x4vp_c_vcam_anchors(void);
X4_API void x4vp_c_vcam_anchors(void) {
    vcam_anchors();
}
X4_API void x4vp_c_vcam_note(uint32_t site);
X4_API void x4vp_c_vcam_note(uint32_t site) {
    vcam_note(site);
}
X4_API void x4vp_c_vcam_stop(void);
X4_API void x4vp_c_vcam_stop(void) {
    vcam_stop();
}
X4_API void x4vp_c_vcam_latch(void);
X4_API void x4vp_c_vcam_latch(void) {
    vcam_latch();
}
X4_API int x4vp_c_hyb_point_counts(unsigned i, x4_component object);
X4_API int x4vp_c_hyb_point_counts(unsigned i, x4_component object) {
    return hyb_point_counts(i, x4_component_pointer(object));
}
X4_API int x4vp_c_hyb_latch_skip(unsigned slot_index);
X4_API int x4vp_c_hyb_latch_skip(unsigned slot_index) {
    return hyb_latch_skip(slot_index);
}
X4_API int x4vp_c_hyb_latch_own(unsigned slot_index);
X4_API int x4vp_c_hyb_latch_own(unsigned slot_index) {
    return hyb_latch_own(slot_index);
}
X4_API int x4vp_c_hyb_latch_begin(uint64_t tick);
X4_API int x4vp_c_hyb_latch_begin(uint64_t tick) {
    return hyb_latch_begin(tick);
}
X4_API void x4vp_c_hyb_latch_check(void);
X4_API void x4vp_c_hyb_latch_check(void) {
    hyb_latch_check();
}
X4_API void x4vp_c_hyb_view_index_set(int index);
X4_API void x4vp_c_hyb_view_index_set(int index) {
    hyb_view_index_set(index);
}
X4_API unsigned x4vp_c_scf_quick(unsigned query);
X4_API unsigned x4vp_c_scf_quick(unsigned query) {
    return scf_quick(query);
}
X4_API void x4vp_c_scf_compare(unsigned query, unsigned walk, unsigned flags);
X4_API void x4vp_c_scf_compare(unsigned query, unsigned walk, unsigned flags) {
    scf_compare(query, walk, flags);
}
X4_API int x4vp_c_probe_frame(void);
X4_API int x4vp_c_probe_frame(void) {
    return InterlockedCompareExchange(&rid_probe_frame, 0, 0);
}
X4_API int x4vp_c_ui_depth(void);
X4_API int x4vp_c_ui_depth(void) {
    return InterlockedCompareExchange(&uirep_ui_depth, 0, 0);
}
X4_API int x4vp_c_pres_open(void);
X4_API int x4vp_c_pres_open(void) {
    return InterlockedCompareExchange(&pres_open, 0, 0);
}
X4_API uint32_t x4vp_c_scope_thread(void);
X4_API uint32_t x4vp_c_scope_thread(void) {
    return rid_scope_thread;
}
X4_API int x4vp_c_dispatch_depth(void);
X4_API int x4vp_c_dispatch_depth(void) {
    return InterlockedCompareExchange(&uirep_dispatch_depth, 0, 0);
}
X4_API int x4vp_c_render_in_slot(void);
X4_API int x4vp_c_render_in_slot(void) {
    return InterlockedCompareExchange(&render_rng_in_slot, 0, 0);
}
X4_API int x4vp_c_unwind_compare_on(void);
X4_API int x4vp_c_unwind_compare_on(void) {
    return InterlockedCompareExchange(&unwind_compare_on, 0, 0);
}
X4_API void x4vp_c_unwind_compare_note(int longer, uint32_t old_answer, uint32_t new_answer, uint64_t tick);
X4_API void x4vp_c_unwind_compare_note(int longer, uint32_t old_answer, uint32_t new_answer, uint64_t tick) {
    unwind_compare_note(UNWIND_TEST_VIEW_UI, longer, old_answer, new_answer, tick);
}
X4_API int x4vp_c_rid_local(uint32_t slot);
X4_API int x4vp_c_rid_local(uint32_t slot) {
    return rid_local_of(slot) != NULL;
}
X4_API uint64_t x4vp_c_identity_key(uint64_t runtime, unsigned *klass);
X4_API uint64_t x4vp_c_identity_key(uint64_t runtime, unsigned *klass) {
    return world_identity_key(runtime, klass);
}
X4_API unsigned x4vp_c_key_none(void);
X4_API unsigned x4vp_c_key_none(void) {
    return WORLD_KEY_NONE;
}
X4_API unsigned x4vp_c_slot_count(void);
X4_API unsigned x4vp_c_slot_count(void) {
    return pilot_slot_count;
}
X4_API int x4vp_c_slot(unsigned i, unsigned char **object, uint64_t *runtime);
X4_API int x4vp_c_slot(unsigned i, unsigned char **object, uint64_t *runtime) {
    const pilot_slot *s = &pilot_slots[i];
    *object = s->resolved ? s->object : NULL;
    *runtime = s->runtime;
    return s->resolved;
}
X4_API int x4vp_c_slot_someone(unsigned slot, uint64_t tick);
X4_API int x4vp_c_slot_someone(unsigned slot, uint64_t tick) {
    return pilot_slot_someone(slot, tick);
}
X4_API x4_component x4vp_c_dead_suit(unsigned k, uint64_t *runtime);
X4_API x4_component x4vp_c_dead_suit(unsigned k, uint64_t *runtime) {
    return view_dead_suit(k, runtime);
}
X4_API int x4vp_c_view_present(void);
X4_API int x4vp_c_view_present(void) {
    return pilot_view_present;
}
X4_API void x4vp_c_view_present_set(int mode);
X4_API void x4vp_c_view_present_set(int mode) {
    pilot_view_present = mode;
}
X4_API uint64_t x4vp_c_reverse(uint64_t saved);
X4_API uint64_t x4vp_c_reverse(uint64_t saved) {
    return pilot_reverse(saved);
}
