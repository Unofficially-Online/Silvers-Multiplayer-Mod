/* Pick body, room and stance against the walking player. */
static int pfppl_look(const unsigned char *npc, const unsigned char *own, uintptr_t npc_vtable,
                      const void *none, char *out, size_t capacity) {
    uintptr_t vt = 0;
    int32_t attention = -1, position = -1, nobody = -1;
    uint32_t flags = 0;
    unsigned char *body = NULL, *anim = NULL, *parent = NULL, *at = NULL;
    uint64_t parent_id = 0, player_parent_id = 0;
    int in_tree = 0, foot = -1;
    if (!npc || !read_local(npc, &vt, 8) || !x4_component_read_attention_at(npc, &attention, 4) ||
        !x4_entity_read_flags_at(npc, &flags, 4) || !x4_npc_read_physics_body_at(npc, &body, 8) ||
        !x4_npc_read_animation_state_at(npc, &anim, 8) || !x4_component_read_parent_at(npc, &parent, 8)) {
        return 0;
    }
    if (parent) {
        (void)x4_component_read_runtime_id_at(parent, &parent_id, 8);
    }
    if (own) {
        unsigned char *own_parent = NULL;
        if (x4_component_read_parent_at(own, &own_parent, 8) && own_parent) {
            (void)x4_component_read_runtime_id_at(own_parent, &player_parent_id, 8);
        }
        for (unsigned d = 0, ok = x4_component_read_parent_at(own, &at, 8); ok && at && d < PFPPL_DEPTH;
             d++) {
            if (at == parent) {
                in_tree = 1;
                break;
            }
            if (!x4_component_read_parent_at(at, &at, 8)) {
                break;
            }
        }
        if (none && x4_player_read_control_position_at(own, &position, 4) && read_local(none, &nobody, 4)) {
            foot = position == nobody;
        }
    }
    const int n = snprintf(
            out, capacity,
            "npc=%d attention=%d body=%d flags=0x%x nobody_flag=%d anim=%d parent=0x%llx player_parent=0x%llx "
            "same_parent=%d in_player_tree=%d foot=%d",
            vt == npc_vtable, (int)attention, body != NULL, (unsigned)flags,
            (flags & PFPPL_FLAG_NO_BODY) != 0, anim != NULL, (unsigned long long)parent_id,
            (unsigned long long)player_parent_id, parent && parent_id == player_parent_id && player_parent_id,
            in_tree, foot);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
