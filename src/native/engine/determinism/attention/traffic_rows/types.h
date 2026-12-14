/* Traffic rows, part: the call sites, modes, view and native signatures. */

/* ---- X4's code, and the region camera's call slots of these groups ---- */

/* 0x834c95 in Zone::Move: 0x82d680(network, zone) */
#define TQ_SIM_CALL 44u
#define TQ_CHECK_CALL 45u /* 0x834ca9 in Zone::Move: 0x831390(network), rdx = zone (r14) */
#define TQ_LATE_CALL 46u /* 0x8ac5af in 0x8aba40: 0x91eec0(tree, out, record) */
/* 0x8be72a in 0x8be450: GetTransformRelativeTo 0x3db8a0(ship, out, time, space, 0) */
#define TQ_ARRIVE_CALL 55u
#define TQ_EARLY_SITE 0x8abf2du
#define TQ_EARLY_TRACKED 0x8abf46u
#define TQ_EARLY_UNTRACKED 0x8abf34u
#define TQ_TABLE 4096u
#define TP_RELATIVE_CALL 47u /* 47, 48, 49: 0x8abbb4, 0x8ac0da, 0x8ac6a3 in 0x8aba40: 0x3dde10 */
#define TP_PLACE_CALL 50u /* 50, 51: 0x8ac354, 0x8ac8fc: 0x6e59b0 */
#define TP_FILTER_CALL 52u /* 0x8ac642: 0x8c0180 */
#define TP_DRAW_CALL 53u /* 0x8acc2c: 0xfb36d0 */
#define TP_TRAFFIC 0x82f1e0u
#define TP_HOOK_SITE 0x8abd6fu /* movaps xmm2,xmm12; mov rdx,rsi; then call [rax+0x80] at 0x8abd76 */
#define TP_HOOK_CALL 0x8abd76u
#define TP_HOOK_AFTER 0x8abd7cu

/* ---- The pass's state ---- */

enum {
    TP_OFF,
    TP_OBSERVE,
    TP_VIEW
};
typedef struct {
    void *slot[0x13];
} tp_view_t;
typedef void (*tp_traffic_fn)(void *, void *, void *);
typedef void *(*tp_relative_fn)(void *, float *, void *, unsigned char);
typedef void (*tp_place_fn)(void *, void *, void *, void *);
typedef void *(*tp_filter_fn)(void *, void *, double, double, double, void *);
typedef void (*tp_draw_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*tq_sim_fn)(void *, void *);
typedef char (*tq_check_fn)(void *);
typedef void **(*tq_late_fn)(void *, void **, void *);
typedef char (*tq_member_fn)(void *);
typedef void (*tq_arrive_fn)(void *, float *, double, void *, unsigned char);
#define TP_WATCH_OBJECTS 4u
#define TP_WATCH_EVENTS 48u
typedef struct {
    uint64_t tick;
    uint32_t thread;
    uint8_t stage, on, marked, ready;
} tp_watch_event;
typedef void (*tp_network_off_fn)(void *);
typedef void (*tp_switch_on_fn)(void *);
#define TP_ACTIVE_SLOTS 2048u
#define TP_ACTIVE_RX 1024u
typedef struct {
    uintptr_t network;
    uint64_t zone, mask;
    uint32_t count, used;
} tp_active_note;
typedef struct {
    uint64_t zone, mask;
    uint32_t count;
} tp_active_rec;
