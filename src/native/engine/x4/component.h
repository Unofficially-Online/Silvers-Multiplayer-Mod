/* U::Component: every object in X4's universe tree (ships, zones, sectors, people, rooms).
 * Its runtime ID, its parent, its attention level, its class test, and X4's own SetAttention. */

/* ---- Fields ---- */

/* A number that identifies the object while it lives, for our own tables (a hash key). */
static inline uint64_t x4_component_identity(x4_component component) {
    return component.raw;
}

/* The 9.00 RVA of the component's vtable when it lies in X4's image (it says which class's functions run). */
static inline x4_u32 x4_component_vtable_rva(x4_component component) {
    x4_u32 result = {0, 0};
    unsigned char *vtable = NULL;
    if (read_local((const void *)component.raw, &vtable, 8) && vtable >= image &&
        vtable < X4P(X4_RVA_IMAGE_END)) {
        result.ok = 1;
        result.value = (uint32_t)(X4R(vtable));
    }
    return result;
}

/* ---- Virtual functions ---- */

/* Whether the component is of an X4 class (X4_CLASS_ZONE, X4_CLASS_SECTOR, ...), by its vtable's test. */
static inline x4_bool x4_component_is_class(x4_component component, int class_id) {
    x4_bool result = {0, 0};
    void **vtable = NULL;
    if (!read_local((const void *)component.raw, &vtable, 8) || !vtable) {
        return result;
    }
    int (*is_class)(x4_component, int) = NULL;
    if (!read_local((unsigned char *)vtable + 8u * X4_SLOT_COMPONENT_IS_CLASS, &is_class, 8) || !is_class) {
        return result;
    }
    result.ok = 1;
    result.value = is_class(component, class_id);
    return result;
}
/* The component's own level computation (vtable slot 703), as a function to call with the component. */
typedef int (*x4_attention_compute_fn)(x4_component component);
static inline x4_attention_compute_fn x4_component_attention_compute(x4_component component) {
    return (x4_attention_compute_fn)(*(void ***)component.raw)[X4_SLOT_COMPONENT_COMPUTE_ATTENTION];
}

/* ---- X4's functions ---- */

/* SetAttention(component, level): level 1 recomputes the component's level through slot 703, then its
 * children's. */
typedef void (*x4_set_attention_fn)(x4_component component, int level);
static inline x4_set_attention_fn x4_component_set_attention_function(void) {
    return (x4_set_attention_fn)(X4P(X4_RVA_COMPONENT_SET_ATTENTION));
}
static inline void x4_component_set_attention(x4_component component, int level) {
    x4_component_set_attention_function()(component, level);
}
