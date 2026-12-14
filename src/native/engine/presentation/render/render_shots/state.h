/* Render shots state shared with the Rust implementation. */
#include "presentation/render/render_shots/c_shared.h"

static int rshot_pins(void) {
    if (!rshot_pins_checked) {
        int ok = image != NULL;
        unsigned char *at = NULL;
        for (unsigned i = 0; ok && i < sizeof(rshot_pin_table) / sizeof(*rshot_pin_table); i++) {
            ok = hash_ok(X4P(rshot_pin_table[i].rva), rshot_pin_table[i].size, rshot_pin_table[i].sha);
        }
        ok = ok && sample_read(X4P(RSHOT_VTABLE) + RSHOT_RENDER_SLOT, &at, 8) && at == X4P(RSHOT_RENDER);
        rshot_pins_checked = ok ? 1 : -1;
    }
    return rshot_pins_checked == 1;
}
static int rshot_fail(const char *why) {
    if (!strcmp(rshot_why, "-")) {
        rshot_why = why;
    }
    rshot_stage = "failed";
    InterlockedIncrement64(&rshot_failures);
    return 0;
}
/* The Move wrapper (bullet.h bullet_move, the MoveWorker in slot 3): this bullet moves in this step. */
static void rshot_note(void *bullet) {
    if (!rshot_armed || !bullet) {
        return;
    }
    if (rshot_note_count >= RSHOT_NOTES) {
        ++rshot_notes_capped;
        return;
    }
    rshot_notes[rshot_note_count++] = (unsigned char *)bullet;
    ++rshot_noted;
}
/* X4's Find by guarded reads: the object of a live runtime ID; NULL when there is none. */
static unsigned char *rshot_live(uint64_t id) {
    unsigned char *map = NULL, *block = NULL, *object = NULL, bucket[32];
    uint32_t flags;
    uint16_t generation;
    const uint32_t slot = (uint32_t)(id & 0x1ffffffu);
    if (!slot || !image || !sample_read(X4P(RSHOT_REGISTRY), &map, 8) || !map) {
        return NULL;
    }
    const uint32_t index = slot - 1u, b = index >> 20, i = index & 0xfffffu, k = i / 3u, e = i % 3u;
    if (b >= 32u || !sample_read(map + RSHOT_REGISTRY_BLOCKS + 8u * b, &block, 8) || !block ||
        !sample_read(block + (size_t)k * 32u, bucket, 32)) {
        return NULL;
    }
    memcpy(&flags, bucket + 0x1c, 4);
    memcpy(&generation, bucket + 0x18 + 2u * e, 2);
    if (((flags >> (16u + 4u * e)) & 5u) != 5u || generation != (uint16_t)(id >> 25)) {
        return NULL;
    }
    memcpy(&object, bucket + 8u * e, 8);
    return object;
}
