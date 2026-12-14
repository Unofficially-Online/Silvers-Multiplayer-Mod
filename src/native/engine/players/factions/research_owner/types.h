/* Research owner, part: the module's types and constants (no variable, no function). */

/* ---- The X4 facts ---- */

#define RSCH_LIBRARY 0x7320u /* the blueprints' vector, then the research's */
#define RSCH_LIBRARY_SIZE 48u
#define RSCH_BLUEPRINTS 0x7320u
#define RSCH_BLUEPRINT_ENTRY 0x40u
#define RSCH_LIST 0x7338u
#define RSCH_ENTRY 0x38u
#define RSCH_ENTRIES_MAX 16384u
#define RSCH_REGION 0x76241du /* the four owner questions and what follows each */
#define RSCH_REGION_SIZE 2700u
#define RSCH_REGION_SHA "feb5eac2726bf2bd3ad79eddd0803f709cf258e166c3810e2464efc96b9c6860"
#define RSCH_CANCEL_REGION 0x763ca9u /* the owner question of a cancelled item and its notice */
#define RSCH_CANCEL_REGION_SIZE 160u
#define RSCH_CANCEL_REGION_SHA "07e4beebbda8f6ef0b874317d52edc523d368c86fb2e4854357782cb1dfb045b"
#define RSCH_ADD 0x154840u /* (player, ware, time x3) */
#define RSCH_ADD_SIZE 105u
#define RSCH_ADD_SHA "95e840fa226e9185718ab74929238ce4730f16f86cd3aa0a200e45448e32cef3"
#define RSCH_HAS 0x7224a0u /* pins the research list's place and its entry size */
#define RSCH_HAS_SIZE 77u
#define RSCH_HAS_SHA "d53a98ef1a96b0fb1e028a4770b56cad382cdf6889b4830c60fd60f5fab2ea5c"
#define RSCH_FIND_BLUEPRINT 0x721c00u /* pins the blueprint list's place and its entry size */
#define RSCH_FIND_BLUEPRINT_SIZE 104u
#define RSCH_FIND_BLUEPRINT_SHA "420e6e51bc90fa8f65a227bcae486604fe824ecf7dfb5517f2952c761ccc9493"
#define RSCH_KNOWS 0x7224f0u /* (player, key): is the item known */
#define RSCH_KNOWS_SIZE 80u
#define RSCH_KNOWS_SHA "2416b1251318405fe1ad4d8fada62c2ddf03f8fa92b3d1bd5a2364fc92fb1caa"
#define RSCH_POST 0x99a3f0u /* EventSource::PostEvent(source, event, time, immediate) */
#define RSCH_POST_SIZE 807u
#define RSCH_POST_SHA "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"
#define RSCH_OWNER_VSLOT (0x1620u / 8u)
#define RSCH_STUB 32u
enum {
    RSCH_UNKNOWN = 0,
    RSCH_OWN,
    RSCH_SHARED
};
enum {
    RSCH_USE_POST = 0,
    RSCH_USE_KNOWS,
    RSCH_USE_ADD,
    RSCH_USES
};
#define RSCH_SITES 5u

typedef void (*rsch_add_fn)(void *, void *, double, double, double);
typedef uint64_t (*rsch_post_fn)(void *, void *, double, unsigned char);
typedef uint64_t (*rsch_knows_fn)(void *, void *);

/* The five notice types about a library (the table in c_shared.h). */
#define RSCH_NOTICES 5u
