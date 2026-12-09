/* View events, part: the numbers, pins and types tests and neighbours use (outside the Rust switch). */

#define VEV_POST X4_RVA_EVENT_SOURCE_POST_EVENT
#define VEV_POST_SIZE 807u
#define VEV_POST_SHA "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"
#define VEV_DTOR 0xf04b0u /* the four events' vtable slot 0: their deleting destructor (this, flags) */
#define VEV_STUB 0xfc0u /* on the slots' near page, after the door trampoline (0xfa0 + 19) */
#define VEV_KINDS 4u
/* each site's pinned window: 0x70 bytes before the call to 0x10 after its start */
#define VEV_PIN_BEFORE 0x70u
#define VEV_PIN_SIZE 0x80u
static const struct {
    uint32_t site, vtable;
    const char *sha, *name;
} vev_sites[VEV_KINDS] = {{0x9fa361u, 0x2baf538u,
                           "f38c6f23589c3e27a1759e08233775f0eec27e6db40ab6760f78b1ac3dcabe16", "cockpit"},
                          {0x9fa8d8u, 0x2baf420u,
                           "3d0d2e9a398971dcbfeaa2e80fb8ec73b25d305a23ae9005388c14c44d2e233c", "external"},
                          {0x9fafc1u, 0x2baf3e8u,
                           "5d1abfb14d091b387e74cbb25d2a08e2178ed46b65ff57b16a85274ab5c20c6f",
                           "external_target"},
                          {0x9fb636u, 0x2baf490u,
                           "ab21b35a48344086cb549844cb2245d516f234d65a7516d10332ec65fc540b27", "floating"}};

/* X4's PostEvent and the events' destructor (vev_native_post, vev_native_dtor). */
typedef uintptr_t (*vev_post_fn)(unsigned char *, unsigned char *, double, unsigned char);
typedef void *(*vev_dtor_fn)(void *, unsigned);
