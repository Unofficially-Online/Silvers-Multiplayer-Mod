/* Temporary zones local, part: FindZoneAt's bytes the pins compare (the tests read them too). */

/* FindZoneAt's slot as the stamp stub reads it: rdi = &zone from its entry, the stamp's zone loaded from
 * [rdi]. */
static const unsigned char tzl_find_slot[3] = {0x48, 0x8b, 0xfa},
                           tzl_find_stamp_load[3] = {0x48, 0x8b, 0x0f}; /* mov rdi,rdx; mov rcx,[rdi] */
