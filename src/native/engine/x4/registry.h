/* X4's component registry: the live component of a runtime ID. */

typedef void *(*x4_registry_find_fn)(void *map, uint64_t runtime_id, unsigned kind);

/* The component with this runtime ID, through X4's registry lookup; none when there is none, or when the
 * object found holds another ID (a slot reused since). */
static inline x4_component x4_registry_find(uint64_t runtime_id) {
    void *map = NULL;
    if (!runtime_id || !read_local(X4P(X4_RVA_UNIVERSE_ID_MAP), &map, 8) || !map) {
        return x4_component_none();
    }
    unsigned char *object =
            ((x4_registry_find_fn)(void *)(X4P(X4_RVA_UNIVERSE_ID_MAP_FIND)))(map, runtime_id, 4);
    uint64_t id = 0;
    if (!object || !read_local(object + X4_OFF_COMPONENT_RUNTIME_ID, &id, 8) || id != runtime_id) {
        return x4_component_none();
    }
    return x4_component_from_pointer(object);
}
