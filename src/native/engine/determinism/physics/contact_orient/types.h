/* Contact orient: the places' count and layout numbers, the modes, the registers and the place record
 * the C body, its Rust twin and the tests share (determinism/physics/contact_orient.h). */

#define CORIENT_SITES 5u
#define CORIENT_STUB 0x180u
#define CORIENT_PAGE 0x1000u
#define CORIENT_STOP_REASON 219u
enum {
    CORIENT_OFF,
    CORIENT_OBSERVE,
    CORIENT_ON,
    CORIENT_REVERSE
};
enum {
    CR_RAX = 0,
    CR_RCX = 1,
    CR_RDX = 2,
    CR_RSI = 6,
    CR_RDI = 7,
    CR_R8 = 8,
    CR_R9 = 9,
    CR_R10 = 10,
    CR_R11 = 11,
    CR_R14 = 14,
    CR_R15 = 15
};
typedef struct {
    const char *name;
    unsigned rva, resume,
            taken; /* the jump's 5 bytes at rva; back at resume; a branch place's jae target (0: cmov) */
    unsigned char x, y; /* the native code's carry = x.ID < y.ID; the stub's = corient_cf(x, y) */
    unsigned char pre_n, post_n; /* replayed before the call (pre) and after the carry is set (post) */
    unsigned char pre[8], post[24], orig[5];
    unsigned pin, pin_size;
    const char *pin_sha;
} corient_site;
