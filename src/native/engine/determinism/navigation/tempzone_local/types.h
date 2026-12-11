/* Temporary zones local, part: the X4 sites, the callers and finders, X4's entry bytes and the function types
 * the tests, the C module and the Rust port share (included first by the umbrella and by the Rust shell). */

/* ---- X4 sites ---- */

/* U::Sector::CreateTempZone(sector, &zone, pose) */
#define TZL_CREATE X4_RVA_SECTOR_CREATE_TEMP_ZONE_POST_NOW
#define TZL_CREATE_PIN 0x70u
#define TZL_CREATE_SHA "33e567ec0ed1b7f86f9de65358454bd98ce855a3dac07e5de1f3dbe682f30f10"
#define TZL_ZONE_AT 0x1afb70u /* the GetZoneAt export */
#define TZL_ZONE_AT_SIZE 0x197u
#define TZL_ZONE_AT_SHA "a6a6801cf6c2b20b290f8d043c9339ad5dfaf55d11647b59672cbb2ee2efda51"
#define TZL_ZONE_AT_RET 0x1afc77u /* its call of CreateTempZone returns here */
/* its call of FindZoneAt returns here (then: no zone -> CreateTempZone) */
#define TZL_ZONE_AT_FIND_RET 0x1afc1du
/* U::Sector::FindZoneAt(sector, &zone, pose): rdi = &zone throughout */
#define TZL_FIND X4_RVA_SECTOR_FIND_ZONE_AT
#define TZL_FIND_SLOT X4_SECTOR_FIND_ZONE_AT_SLOT_LOAD /* mov rdi,rdx: the zone's slot */
#define TZL_FIND_STAMP_CALL 0x785ab7u /* mov rcx,[rdi]; call stamp: the found zone is the slot's */
#define TZL_FIND_SIZE 0x1ebu
#define TZL_FIND_SHA "53cc4c1a65844791e9e04f9fa0f71514601ed48f308fb97d3053141753de17d6"
#define TZL_FIND_STAMP_RET 0x785abfu /* its call of the stamp returns here */
#define TZL_STAMP X4_RVA_ZONE_REGISTRY_TOUCH /* the zone reference table: a zone's use, time = now */
#define TZL_STAMP_SIZE 0xe5u
#define TZL_STAMP_SHA "beb9456dc0f87efc8dab9374bb0001f5e64ec121b20d15c39b472f2cbddef950"
/* the map's order display, the route search and the build placement (counted apart) */
#define TZL_MAP_RET 0xded500u
#define TZL_ROUTE_RET 0x5cae72u
#define TZL_PLOT_RET 0xe032ebu
#define TZL_FINDMAKE 0x785ad0u /* find-or-create a zone at a place (FindZoneAt, then CreateTempZone) */
#define TZL_FINDMAKE_SIZE 0xb6u
#define TZL_FINDMAKE_SHA "56214456479bfed5ae7e728d8ad1857fc4ecf0c614c6b63e89b080f3d15aed1f"
#define TZL_FINDMAKE_RET 0x785b53u /* its call of CreateTempZone returns here */
/* its call of FindZoneAt returns here (then: no zone and create=1 -> CreateTempZone) */
#define TZL_FINDMAKE_FIND_RET 0x785b02u
/* the objective route's call of 0x785ad0 returns here (in the caller's stack) */
#define TZL_OBJECTIVE_RET 0x11495c1u
#define TZL_OBJECTIVE_PIN 0x1149597u /* that call's chunk: create=1, no flag pointer, the zone used at once */
#define TZL_OBJECTIVE_PIN_SIZE 0x2du
#define TZL_OBJECTIVE_PIN_SHA "0e203a11072b971ab3e45ea16b9e6408bea51db87ebc87b40f65a13b085ba6b6"
#define TZL_PAGE 0x1000u
#define TZL_CREATE_STUB 0x00u /* jmp [rip] -> tzl_create_hook */
#define TZL_CREATE_TRAMPOLINE 0x20u /* CreateTempZone's first two instructions, then on at +7 */
/* mov rdx,rdi (FindZoneAt's slot, read only from that caller); jmp [rip] -> tzl_stamp_hook */
#define TZL_STAMP_STUB 0x40u
#define TZL_STAMP_TRAMPOLINE 0x60u

/* ---- Callers, finders and X4's entry bytes ---- */

enum {
    TZL_SITE_ZONE_AT = 0,
    TZL_SITE_MAP,
    TZL_SITE_ROUTE,
    TZL_SITE_PLOT,
    TZL_SITE_OTHER,
    TZL_SITE_OBJECTIVE,
    TZL_SITE_FINDMAKE,
    TZL_SITES
};
/* Who called FindZoneAt, by the frame above the stamp's return: GetZoneAt, the find-or-create, another. */
enum {
    TZL_FINDER_OTHER = 0,
    TZL_FINDER_ZONE_AT,
    TZL_FINDER_FINDMAKE,
    TZL_FINDERS
};
static const unsigned char tzl_stamp_stub_head[3] = {0x48, 0x89, 0xfa}; /* mov rdx,rdi */
static const unsigned char tzl_create_head[7] = {0x4c, 0x8b, 0xdc, 0x49,
                                                 0x89, 0x5b, 0x08}; /* mov r11,rsp; mov [r11+8],rbx */
static const unsigned char tzl_stamp_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x18}; /* mov [rsp+0x18],rbx */
typedef int64_t *(*tzl_create_fn)(void *sector, int64_t *zone, const void *pose);
typedef uint64_t (*tzl_stamp_fn)(void *zone);

#ifdef X4MP_RUST_TEMPZONE_LOCAL /* the C module keeps them where they stood */
#include "determinism/navigation/tempzone_local/find_bytes.h"
#endif
