/* Event order, types: X4's facts (the Windows site, thunk and words; the Linux gate defines its
 * own), the native delivery's type, a pass's run, entry and mark, the census row, the run classes and
 * the rows' tick limit, shared by the C module, its Rust shell, the Linux gate and the tests
 * (determinism/scripts/event_order.h). */

#ifndef LOCKSTEP_EVENT_ORDER_TYPES_H
#define LOCKSTEP_EVENT_ORDER_TYPES_H
#include <stdint.h>

/* ---- X4 facts ---- */

#define EVENT_ORDER_STRIDE X4_EVENT_SYSTEM_DUE_EVENT_SLOT_SIZE
#define EVENT_ORDER_CAPACITY X4_EVENT_SYSTEM_DUE_EVENT_BATCH_CAPACITY
/* The Linux gate (linux/gate_event_order.h) defines these for its executable, and its own patch. */
#ifndef EVENT_ORDER_OWN_PLATFORM
#define EVENT_ORDER_SITE X4_RVA_EVENT_SYSTEM_PROCESS_DUE_EVENTS_DELIVER_WORD
#define EVENT_ORDER_RETURN X4_EVENT_SYSTEM_PROCESS_DUE_EVENTS_DELIVER_RETURN
#define EVENT_ORDER_DELIVER X4_RVA_EVENT_SOURCE_DELIVER_EVENT
#define EVENT_ORDER_BATCH X4_RVA_EVENT_SYSTEM_DUE_EVENT_BATCH
#define EVENT_ORDER_COUNT X4_RVA_EVENT_SYSTEM_DUE_EVENT_BATCH_COUNT
#define EVENT_ORDER_THUNK 1984u
/* 10 | e8 rel32(DeliverEvent) | 48 8d: the call and its neighbours' bytes. */
#define EVENT_ORDER_NATIVE_WORD 0x8d480000009ae810ULL
#define EVENT_ORDER_VIEW_LOCAL X4_RVA_UI_ELEMENT_VTABLE /* U::UIElement::vftable */
#endif

/* ---- State types ---- */

typedef void (*event_order_deliver_fn)(void *, void *, double);
/* One pass: its runs, its entries, and a mark per ordered slot (the delivering thread only). */
typedef struct {
    uint64_t time, id;
    unsigned char *source;
    unsigned first, length, klass;
    uint32_t type;
} event_order_run;
typedef struct {
    unsigned char *source, *event;
    uint64_t time;
} event_order_entry;
typedef struct {
    void *event;
    uint64_t time, end;
} event_order_mark;

/* Census rows (native_gate_event_rows): one per collected batch entry, written when its pass is ordered. */
#define EVENT_ORDER_ROWS 65536u
typedef struct {
    uint64_t id, due, now;
    uint32_t pass, slot, tick, source_type, event_type;
    uint8_t phase, klass;
} event_order_row_t;

/* Run classes: saved 0, runtime 1, cleared 2 (as before), created 3. */
enum {
    EVENT_ORDER_SAVED = 0,
    EVENT_ORDER_RUNTIME = 1,
    EVENT_ORDER_NONE = 2,
    EVENT_ORDER_CREATED = 3
};

#ifndef EVENT_ORDER_ROW_TICKS_MAX
#define EVENT_ORDER_ROW_TICKS_MAX 600
#endif
#endif
