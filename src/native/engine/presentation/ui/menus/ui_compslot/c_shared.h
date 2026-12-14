/* UI compslot, part: the variable that stays C while the module is in Rust (a core need: a Rust state
 * entry of type uint64_t *, RESHAPE CORE-REQUESTS.md). Included at its old place in classes.h and by
 * rust.h. */
static uint64_t *uics_shadow_vtable; /* the action's own vtable while it points at the shadow */
