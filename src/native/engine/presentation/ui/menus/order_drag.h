/* Order drag: an order dragged on the map is drawn under its player's mouse, on that player's client only.
 * In a session the order's new place takes effect an input delay later, so X4's marker trailed the mouse.
 * X4's order location function (UI callers only) answers the dragged order with the place under the mouse.
 * On in every session with the UI replay's drag (native_gate_ui_replay, K.order_drag); presentation only.
 * Limits: the function and its five calls are pinned, else the drag sends a place every 0.2 s instead.
 * History: docs/native/history/order_drag.md */

/* Entry points (callers in core/gate.c unless named;
 * the Lua surface is presentation/ui/menus/lua/order_drag_lua.h).
 *   odrag_arm()                          gate.order_drag_arm: the UI replay core, when a drag first needs it
 *   odrag_set(ship, index, at, place)    gate.order_drag: every frame of a drag, UI thread
 *   odrag_clear()                        gate.order_drag without an order: the drag is over
 *   odrag_location(...)                  called by X4 through the entry jump (the map and two UI exports)
 *   odrag_restore()                      players/input/pilot_native.h at the stop
 * gate.order_drag_arm also returns odrag_why: the arming step that failed, or "-". */

/* ---- X4 facts ---- */

#define ODRAG_LOCATION 0x1083990u
#define ODRAG_LOCATION_SIZE 0x7c0u
#define ODRAG_LOCATION_SHA "3cdb1f307fbb7414b6a1b4d99554e897306251b47f653c72d684ea7b3d19024d"
static const unsigned char odrag_head[5] = {0x4c, 0x89, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9 */
static const uint32_t odrag_callers[5] = {0x1f72abu, 0x1f8347u, 0xdbf08fu, 0xded1aeu, 0x1077533u};
#define ODRAG_SHIP_CLASS 0x70 /* GetOrderLocationData's test of the controllable (vtable +0x11e0) */
#define ODRAG_QUEUE 0x4b0u /* ...its orders: begin, end (+8) */
#define ODRAG_DEFAULT 0x4f8u /* ...its default order */
#define ODRAG_ORDER_ID 8u /* an order: what its script value holds */
#define ODRAG_VALUE_ORDER 0x11u /* that script value's type */
#define ODRAG_STUB 0x00u /* on this module's own near page */
#define ODRAG_TRAMPOLINE 0x20u
typedef unsigned char (*odrag_fn)(void *definition, void ***components, float *position, float *radius,
                                  unsigned char planned, const uint32_t *order);

/* ---- State ---- */

static unsigned char *odrag_page;
static int odrag_installed;
static unsigned char odrag_patched[5];
static const char *odrag_why = "-";
static volatile uint64_t odrag_order,
        odrag_at; /* the dragged order's id (0 none) and the component its place is in */
static float odrag_place[3];
static volatile LONG64 odrag_drawn;
static odrag_fn odrag_original_test; /* tests: X4's function, the component of an ID, the class test */
static unsigned char *(*odrag_component_test)(uint64_t);
static int (*odrag_ship_test)(unsigned char *);

/* ---- The answer ---- */

static unsigned char *odrag_component(uint64_t id) {
    return odrag_component_test ? odrag_component_test(id) : uirep_component(id);
}
static int odrag_is_ship(unsigned char *component) {
    void **vtable = NULL;
    if (odrag_ship_test) {
        return odrag_ship_test(component);
    }
    if (!read_local(component, &vtable, 8) || !vtable) {
        return 0;
    }
    return ((unsigned char (*)(void *, int))vtable[0x11e0u / 8u])(component, ODRAG_SHIP_CLASS) != 0;
}
static __attribute__((noinline)) unsigned char odrag_location(void *definition, void ***components,
                                                              float *position, float *radius,
                                                              unsigned char planned, const uint32_t *order) {
    const odrag_fn original =
            odrag_original_test ? odrag_original_test : (odrag_fn)(void *)(odrag_page + ODRAG_TRAMPOLINE);
    const uint64_t mine = odrag_order;
    uint64_t id = 0;
    /* the order is read before the call: what X4 leaves of its value is X4's */
    if (mine && order && order[0] == ODRAG_VALUE_ORDER) {
        memcpy(&id, (const unsigned char *)order + 8, 8);
    }
    const unsigned char answer = original(definition, components, position, radius, planned, order);
    if (!answer || !id || id != mine || !components || components[0] == components[1]) {
        return answer;
    }
    unsigned char *const at = odrag_component(odrag_at);
    if (!at) {
        return answer;
    }
    components[0][0] = at;
    for (unsigned i = 0; i < 3; i++) {
        position[i] = odrag_place[i];
    }
    InterlockedIncrement64(&odrag_drawn);
    return answer;
}

/* ---- The dragged order ---- */

static void odrag_clear(void) {
    odrag_order = 0;
}
/* The order drawn at that place from now on: 1, or 0 (no such ship, order or component) with nothing drawn elsewhere. */
static int odrag_set(uint64_t ship, unsigned index, uint64_t at, const float place[3]) {
    unsigned char *const component = ship ? odrag_component(ship) : NULL, *order = NULL;
    uint64_t id = 0;
    odrag_clear();
    if (!odrag_installed || !component || !at || !odrag_component(at) || !odrag_is_ship(component)) {
        return 0;
    }
    if (!index) {
        if (!read_local(component + ODRAG_DEFAULT, &order, 8)) {
            return 0;
        }
    } else {
        unsigned char **begin = NULL, **end = NULL;
        if (!read_local(component + ODRAG_QUEUE, &begin, 8) ||
            !read_local(component + ODRAG_QUEUE + 8u, &end, 8) || !begin || end < begin ||
            (size_t)(end - begin) < index || !read_local(begin + (index - 1u), &order, 8)) {
            return 0;
        }
    }
    if (!order || !read_local(order + ODRAG_ORDER_ID, &id, 8) || !id) {
        return 0;
    }
    memcpy(odrag_place, place, sizeof(odrag_place));
    odrag_at = at;
    odrag_order = id;
    return 1;
}

/* ---- Install and restore ---- */

/* The pinned function and its five calls. */
static int odrag_pins(void) {
    if (!pnat_base || !hash_ok(X4B(pnat_base, ODRAG_LOCATION), ODRAG_LOCATION_SIZE, ODRAG_LOCATION_SHA) ||
        memcmp(X4B(pnat_base, ODRAG_LOCATION), odrag_head, sizeof(odrag_head))) {
        return 0;
    }
    for (unsigned i = 0; i < 5; i++) {
        int32_t rel;
        memcpy(&rel, X4B(pnat_base, odrag_callers[i]) + 1, 4);
        if (X4B(pnat_base, odrag_callers[i])[0] != 0xe8 ||
            X4REL(odrag_callers[i] + 5u, rel) != ODRAG_LOCATION) {
            return 0;
        }
    }
    return ((x4_rva(ODRAG_LOCATION) + 4) & ~(size_t)15) == (x4_rva(ODRAG_LOCATION) & ~(size_t)15);
}
static void odrag_restore(void) {
    odrag_clear();
    if (odrag_installed && pview_cas(ODRAG_LOCATION, odrag_patched, odrag_head, 5)) {
        odrag_installed = 0;
    }
}
/* gate.order_drag_arm(). 1: the entry is hooked (or was). */
static int odrag_arm(void) {
    DWORD old, ignored;
    int32_t rel;
    if (odrag_installed) {
        return 1;
    }
    if (!odrag_pins()) {
        odrag_why = "pins";
        return 0;
    }
    if (!odrag_page && !(odrag_page = pslot_alloc_page())) {
        odrag_why = "page";
        return 0;
    }
    if (!VirtualProtect(odrag_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        odrag_why = "protect";
        return 0;
    }
    memset(odrag_page, 0xcc, 0x40);
    pview_abs_jump(odrag_page + ODRAG_STUB, (void *)odrag_location);
    memcpy(odrag_page + ODRAG_TRAMPOLINE, odrag_head, sizeof(odrag_head));
    pview_abs_jump(odrag_page + ODRAG_TRAMPOLINE + sizeof(odrag_head),
                   X4B(pnat_base, ODRAG_LOCATION) + sizeof(odrag_head));
    if (!VirtualProtect(odrag_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        odrag_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), odrag_page, PVIEW_PAGE);
    odrag_clear();
    odrag_drawn = 0;
    rel = (int32_t)((intptr_t)(odrag_page + ODRAG_STUB) - (intptr_t)(X4B(pnat_base, ODRAG_LOCATION) + 5));
    odrag_patched[0] = 0xe9;
    memcpy(odrag_patched + 1, &rel, 4);
    if (!pview_cas(ODRAG_LOCATION, odrag_head, odrag_patched, 5)) {
        odrag_why = "entry";
        return 0;
    }
    odrag_installed = 1;
    odrag_why = "-";
    return 1;
}
