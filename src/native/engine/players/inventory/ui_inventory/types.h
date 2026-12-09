/* UI inventory family, part: the module's constants and types; it defines no variable and no function.
 * Included first by ui_inventory.h. The Rust port's shell (rust.h) includes it too: C and Rust read one
 * layout. */

/* ---- The event codec's limits and tags (native_gate_ui_replay_core.lua) ---- */

#define UIINV_KIND_DROP 3u
#define UIINV_WARE_MAX 64u /* the codec's STRING_MAX */
#define UIINV_DROP_WARES 15u /* 1 + 2 * wares values stay inside the codec's ITEMS_MAX (32) */
#define UIINV_TAG_NIL 0u /* native_gate_ui_replay_core.lua TAG */
#define UIINV_TAG_NUMBER 3u
#define UIINV_TAG_STRING 4u
typedef struct {
    const char *ware;
    int32_t amount;
} uiinv_ware_amount; /* the stock UIWareAmount (16 bytes) */
_Static_assert(sizeof(uiinv_ware_amount) == 16, "UIWareAmount");

/* ---- The recorded exports ---- */

/* Argument letters (native_gate_ui_inventory_core.lua K.FFI): I a UniverseID, s a string, q an int64, Q a
 * 64-bit ID that is no component (this client's trade deal; the Lua half makes it portable), b a bool. */
#define UIINV_CALLS 7u

/* ---- State ---- */

#define UIINV_RECORD_MAX 2048u
