/* World census part: the navigation index buffers and the item lookup. Included by session/world_hash.h
 * only. */

/* Nav-only hash (diagnostic, native_gate_world_nav_stride = N; schema 2 only): every N ticks the navigation
 * parts the last capture read are read again with the same checks and encoding and hashed per item: saved
 * key, a marker (0 gone, 1 another controller, 2 navigation), the timing and motion tuples and the encoding's
 * flags. Nothing is written and no engine function but the object find is called. */
static unsigned *world_nav_index, world_nav_index_count, world_nav_index_capacity;
static uint64_t world_nav_hashes, world_nav_gone, world_nav_moved, world_nav_last_us, world_nav_max_us;
static const char *world_nav_stage = "idle";
static BCRYPT_HASH_HANDLE world_sha_nav;
static int world_nav_index_rebuild(unsigned total);
/* The index a capture builds as it reads its items, in item order, so the close need not walk every item
 * again; without its buffer the close rebuilds it as before. */
static unsigned *world_nav_build, world_nav_build_count, world_nav_build_capacity;
static int world_nav_build_ok;
static void world_nav_build_open(unsigned total) {
    world_nav_build_ok = 0;
    world_nav_build_count = 0;
    if (total > world_nav_build_capacity) {
        if (world_nav_build) {
            VirtualFree(world_nav_build, 0, MEM_RELEASE);
        }
        world_nav_build_capacity = total + WORLD_HASH_CREATED_MAX;
        world_nav_build = VirtualAlloc(NULL, sizeof(*world_nav_build) * world_nav_build_capacity,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!world_nav_build) {
            world_nav_build_capacity = 0;
            return;
        }
        SESSION_BUFFER(world_nav_build);
        SESSION_BUFFER(world_nav_index);
    }
    world_nav_build_ok = world_nav_build != NULL;
}
static void world_nav_build_publish(void) {
    unsigned *index = world_nav_index, capacity = world_nav_index_capacity;
    world_nav_index = world_nav_build;
    world_nav_index_capacity = world_nav_build_capacity;
    world_nav_index_count = world_nav_build_count;
    world_nav_build = index;
    world_nav_build_capacity = index ? capacity : 0;
    world_nav_build_count = 0;
    world_nav_build_ok = 0;
}
static world_hash_item *world_hash_item_at(unsigned index) {
    return world_hash_created_count && index >= world_hash_count
                   ? &world_hash_created[index - world_hash_count]
                   : &world_hash_items[index];
}
