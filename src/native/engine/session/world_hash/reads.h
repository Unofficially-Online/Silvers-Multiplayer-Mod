/* World census part: one object's class bitmap, references, vectors and motion. Included by
 * session/world_hash.h only. */

/* Class bitmap of a vtable: two bits per class ID (component 22, destructible
 * 36, object 73, positional 77, ...). 1 only for a verified pure stub. */
static int world_class_words(uintptr_t vtable, uint32_t words[8]) {
    uintptr_t function = 0, bitmap;
    unsigned char code[36];
    int32_t relative;
    if (vtable >= (uintptr_t)image && vtable <= (uintptr_t)(X4P(0x6fa9000) - 0x11e8) &&
        world_hash_reader((void *)(vtable + 0x11e0), &function, 8) && function >= (uintptr_t)image &&
        function <= (uintptr_t)(X4P(0x6fa9000) - sizeof(code)) &&
        world_hash_reader((void *)function, code, sizeof(code))) {
        /* All verified pure IsRealClass stubs share this normalized body.
         * Decode its bitmap instead of invoking any engine getter. */
        memcpy(&relative, code + 6, 4);
        memset(code + 6, 0, 4);
        bitmap = function + 10 + relative;
        if (hash_ok(code, sizeof(code), "95552e650460a140f624748f17306613061330a17be9794f9e1e1d21abfb2fa0") &&
            bitmap >= (uintptr_t)image && bitmap <= (uintptr_t)(X4P(0x6fa9000) - 32)) {
            return world_hash_reader((void *)bitmap, words, 8 * sizeof(*words));
        }
    }
    return 0;
}
static int world_class_has(const uint32_t words[8], unsigned klass) {
    return klass < 128 && ((words[klass / 16] >> (2 * (klass % 16))) & 3);
}
static unsigned world_class_flags(uintptr_t vtable) {
    for (unsigned i = 0; i < world_class_count; i++) {
        if (world_classes[i].vtable == vtable) {
            return world_classes[i].flags;
        }
    }
    unsigned flags = 0x80000000u;
    uint32_t words[8];
    if (world_class_words(vtable, words)) {
        const unsigned classes[3] = {36, 77, 73};
        flags = 0;
        for (unsigned i = 0; i < 3; i++) {
            if (world_class_has(words, classes[i])) {
                flags |= 1u << i;
            }
        }
    }
    if (world_class_count < 512) {
        world_classes[world_class_count++] = (world_class_cache){vtable, flags};
    }
    return flags;
}
static uint64_t world_hash_reference(uint64_t runtime, unsigned *flags) {
    uint64_t saved = world_identity_portable(runtime);
    if (runtime && !saved) {
        *flags |= 16;
    }
    return saved;
}
static int world_hash_vectors(world_hash_data *b, const void *source, unsigned vectors) {
    uint32_t words[24];
    if (vectors > 6 || !world_hash_reader(source, words, vectors * 16)) {
        return 0;
    }
    for (unsigned i = 0; i < vectors; i++) {
        if (!world_hash_add(b, words + i * 4, 12)) {
            return 0;
        }
    }
    return 1;
}
static int world_hash_motion(void *object, unsigned char *controller, world_hash_data *motion,
                             world_hash_data *timing, unsigned *flags, world_hash_item *item) {
    world_hash_stage = "controller";
    if (!controller) {
        unsigned zero = 0;
        *flags |= 8;
        return world_hash_add(motion, &zero, 4);
    }
    uintptr_t vtable;
    unsigned kind;
    if (!world_hash_reader(controller, &vtable, 8)) {
        return 0;
    }
    vtable = pslot_canonical_vtable(vtable); /* a stock slot's PlayerController is a PlayerController */
    if (vtable < (uintptr_t)image || vtable >= (uintptr_t)(X4P(0x6fa9000))) {
        return 0;
    }
    kind = (unsigned)(X4R(vtable));
    if (!world_hash_add(motion, &kind, 4)) {
        return 0;
    }
    if (item) {
        item->ctl = kind;
    }
    if (kind == 0x2c51158) {
        if (world_hash_schema == 2) {
            world_nav_snapshot captured;
            unsigned char canonical[WORLD_NAV_TIMING_BYTES], movement[WORLD_NAV_MOTION_BYTES];
            world_hash_stage = "nav_identity_missing";
            if (!item) {
                return 0;
            }
            if (!world_nav_capture(world_hash_reader, world_identity_portable, (uintptr_t)image,
                                   (uintptr_t)object, (uintptr_t)controller, item->runtime, &captured,
                                   &world_hash_stage)) {
                return 0;
            }
            world_hash_stage = "nav_census_phase_changed";
            if (captured.links.read != world_banks_before.read ||
                captured.links.write != world_banks_before.write) {
                return 0;
            }
            world_hash_stage = "nav_attention_changed";
            if (timing->length != 4 || memcmp(timing->data, &captured.links.attention, 4)) {
                return 0;
            }
            world_hash_stage = "nav_object_type_changed";
            if (captured.links.object_vtable != (uintptr_t)X4P(item->type)) {
                return 0;
            }
            world_nav_encode(&captured, canonical, movement, item->nav_raw, flags);
            item->nav_raw_length = WORLD_NAV_RAW_BYTES;
            return world_hash_add(timing, canonical + 4, sizeof(canonical) - 4) &&
                   world_hash_add(motion, movement + 4, sizeof(movement) - 4);
        }
        world_hash_stage = "navigation";
        unsigned char *slots;
        unsigned index;
        if (!world_hash_reader(controller + 0x30, &slots, 8) || !slots ||
            !world_hash_reader(X4P(0x38f4ee4), &index, 4) || index > 1 ||
            !world_hash_read(timing, controller + 0xc0, 12) ||
            !world_hash_read(timing, controller + 0xd0, 9)) {
            return 0;
        }
        for (unsigned i = 0; i < 2; i++) {
            unsigned char *state = slots + (i ? 1 - index : index) * 0x1a0;
            uint64_t refs[2];
            if (!world_hash_vectors(motion, state, 6) || !world_hash_reader(state + 0xb0, refs, 16)) {
                return 0;
            }
            for (unsigned j = 0; j < 2; j++) {
                refs[j] = world_hash_reference(refs[j], flags);
            }
            if (!world_hash_add(motion, refs, 16) || !world_hash_read(motion, state + 0xcc, 4) ||
                !world_hash_read(motion, state + 0x15b, 1) || !world_hash_read(timing, state + 0x150, 8) ||
                !world_hash_read(timing, state + 0x159, 2)) {
                return 0;
            }
        }
        return 1;
    }
    if (kind == DOCK_CONTROLLER_VTABLE || kind == UNDOCK_CONTROLLER_VTABLE) {
        world_hash_stage = "dock_controller";
        char dock[512];
        return dock_controller_state(controller, object, dock) &&
               world_hash_add(motion, dock, (unsigned)strlen(dock));
    }
    uintptr_t getter;
    if (!world_hash_reader((void *)(vtable + 0x30), &getter, 8)) {
        return 0;
    }
    if (getter == (uintptr_t)(X4P(0x10ba20))) {
        return world_hash_vectors(motion, controller + 0x10, 4);
    }
    if (getter == (uintptr_t)(X4P(0x46ff70))) {
        return world_hash_vectors(motion, controller + 0x20, 4);
    }
    /* Unknown controller identity is still visible; its state is not claimed. */
    *flags |= 8;
    return 1;
}
