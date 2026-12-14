static int thunk_emit_slot_at(unsigned char *out, const thunk_recipe *r, unsigned char *entry) {
    if (!out || !thunk_recipe_valid(r)) {
        return 0;
    }
    memset(out, 0, r->size);
    switch (r->kind) {
        case THUNK_JUMP:
            thunk_absolute_jump(out, r->target);
            break;
        case THUNK_POINTER:
            memcpy(out, &r->target, 8);
            break;
        case THUNK_TRAMPOLINE:
        case THUNK_PAIR:
            memcpy(out, r->prefix, r->prefix_size);
            thunk_absolute_jump(out + r->prefix_size, entry + r->prefix_size);
            if (r->kind == THUNK_PAIR) {
                thunk_absolute_jump(out + r->dispatch, r->target);
            }
            break;
        case THUNK_UNWIND_TRAMPOLINE:
        case THUNK_UNWIND_PAIR: {
            const thunk_unwind_recipe *u = thunk_unwind_at(r->offset);
            memcpy(out, r->prefix, r->prefix_size);
            thunk_r11_jump(out + r->prefix_size, entry + r->prefix_size);
            memcpy(out + u->info_offset, u->info, u->info_size);
            if (r->kind == THUNK_UNWIND_PAIR) {
                thunk_absolute_jump(out + r->dispatch, r->target);
            }
            break;
        }
        case THUNK_NESTED:
            out[0] = 0x48;
            out[1] = 0x8b;
            out[2] = 0xcf;
            thunk_absolute_jump(out + 3, r->target);
            break;
        case THUNK_ROTATION_FORWARD:
            out[0] = 0x4c;
            out[1] = 0x8b;
            out[2] = 0xc7; /* R8 = Agent RDI. */
            out[3] = 0x4d;
            out[4] = 0x8b;
            out[5] = 0xcd; /* R9 = movement XML R13. */
            thunk_absolute_jump(out + 6, r->target);
            break;
        case THUNK_DEADLINE:
            return npc_deadline_stub(out, r->size, r->target, X4P(0x563e93), X4P(0x563f71), X4P(0x563f58)) ==
                   247;
        case THUNK_READY:
            return npc_ready_stub(out, r->size, r->target, X4P(0x563fbc)) == 144;
        default:
            return 0;
    }
    return 1;
}
static int thunk_emit_slot(unsigned char *out, const thunk_recipe *r) {
    return thunk_emit_slot_at(out, r, X4P(r->entry));
}
