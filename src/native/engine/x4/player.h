/* The local player object: the containers it occupies. */

#define X4_PLAYER_OCCUPIED_SCAN 64u /* entries of the occupied list looked at */
#define X4_TREE_DEPTH_MAX 17u       /* parents followed up the universe tree */

/* The container (ship or station) the player occupies, read-only as U::GetPlayerOccupiedShip does: the first
 * non-null entry of its occupied list that is also one of its ancestors. None when there is none. */
static inline x4_component x4_player_occupied_container(x4_component player) {
    unsigned char *begin = NULL, *end = NULL, *entry = NULL, *a = NULL;
    unsigned char *p = (unsigned char *)player.raw;
    if (!p || !read_local(p + X4_OFF_ENTITY_OCCUPIED_BEGIN, &begin, 8) ||
        !read_local(p + X4_OFF_ENTITY_OCCUPIED_END, &end, 8) || !begin || end < begin) {
        return x4_component_none();
    }
    for (unsigned i = 0; !entry && i < X4_PLAYER_OCCUPIED_SCAN && begin + i * 8 < end; i++) {
        if (!read_local(begin + i * 8, &entry, 8)) {
            return x4_component_none();
        }
    }
    if (!entry || !read_local(p + X4_OFF_COMPONENT_PARENT, &a, 8)) {
        return x4_component_none();
    }
    for (unsigned depth = 0; a && depth < X4_TREE_DEPTH_MAX; depth++) {
        if (a == entry) {
            return x4_component_from_pointer(entry);
        }
        if (!read_local(a + X4_OFF_COMPONENT_PARENT, &a, 8)) {
            return x4_component_none();
        }
    }
    return x4_component_none();
}
