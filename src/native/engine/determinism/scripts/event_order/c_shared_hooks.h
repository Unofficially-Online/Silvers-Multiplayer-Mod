/* A due event whose source is a slot's own player is delivered inside that slot's scope. pilot_death.h sets
 * these; none: as before. What enter returns is what leave gets; 0: no scope was opened. */
static int (*event_order_scope_enter)(void *source);
static void (*event_order_scope_leave)(int scope);
/* Inside that scope, after the delivery. */
static void (*event_order_scope_forward)(int scope, void *event, double time);
/* Before a delivery, outside every scope (presentation/render/anim_clock.h: the owner's units). */
static void (*event_order_catch_up)(void *source);
