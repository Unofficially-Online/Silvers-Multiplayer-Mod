/* Local audio, part: the constants, pins and types the module, its kept C parts and its tests share. */

#define LAUD_STOP_REASON 256u
#define LAUD_MUSIC 0x14f2cd0u /* the music call (state, mode, &hash) */
#define LAUD_MUSIC_SIZE 0x914u
#define LAUD_MUSIC_SHA "4d385aaaf0435ce4c0341ab83896306463b8da846958dba1dc4701ebf4b3d21e"
#define LAUD_MUSIC_STATE 0x6cf2218u /* the music state's pointer */
#define LAUD_MODE_SPACE 2u /* vfunc113's mode: the space's music */
#define LAUD_SPACE_CLASS 0x57u
/* StaticComponentCheckerByHasMusic (an object: its vtable, slot 3 the test) */
#define LAUD_SPACE_FILTER 0x31b4bd8u
#define LAUD_SPACE_DATA 0x7aeaa0u /* a macro's data (the space's +0x60) */
#define LAUD_SPACE_DATA_SIZE 0xc1u
#define LAUD_SPACE_DATA_SHA "bc6f9fdb7f8744bd7ef3138c7bba8cd652f0ecb81eee82be310695e05fd52e5a"
#define LAUD_SPACE_MUSIC 0x328u /* the data's music id (FNV hash; empty = LAUD_EMPTY) */
#define LAUD_IS_CLASS 0x11e8u /* component vtable: IsClass (slot 573) */
#define LAUD_EMPTY 0x811c9dc5ull
#define LAUD_DEPTH 16u
#define LAUD_COLLECT 0x3cbba0u /* Collectable::vfunc539 */
#define LAUD_COLLECT_SIZE 0x262u
#define LAUD_COLLECT_SHA "2f2796380ce96e0e6d900e5e929b84271ce5f18fa134704810b17f70b9e1dbf6"
#define LAUD_COLLECT_SOUND 0x3cbdc3u /* call 0x14e8ec0: "collect_drop" for X4's player's ship */
#define LAUD_COLLECT_TAKE 0x3cbdd1u /* call [rax+0x2168]: the take (rcx the drop, rdx the collector) */
#define LAUD_TAKE_SLOT 0x2168u
#define LAUD_SOUND 0x14e8ec0u /* the sound start (players/slots/pilot_present.h PRES_SOURCE) */
#define LAUD_SOUND_MANAGER 0x6cf15b8u
#define LAUD_SOUND_NONE 0x6b63b90u /* the collect sound's third argument (stock) */
#define LAUD_COLLECT_NAME 0x2a19290u /* "collect_drop" */
#define LAUD_PLAYER_SHIP 0x9f9250u /* X4's player's controlled ship (rcx unused, out) */
#define LAUD_PLAYER_SHIP_SIZE 0x3du
#define LAUD_PLAYER_SHIP_SHA "fa2ba1dc9f3212678efa99513b09b8ef37c5d3ee9e4ba6d428fd2b0cae18410c"
#define LAUD_PAGE_MUSIC 0x00u /* on this module's near page: jmp to laud_music_entry */
#define LAUD_PAGE_MUSIC_TRAMP 0x40u /* mov [rsp+8],rbx; jmp music+5 */
#define LAUD_PAGE_SOUND 0x80u /* jmp to laud_collect_sound */
#define LAUD_PAGE_TAKE 0xc0u /* jmp to laud_collect_take */
/* The music call's Player sites (their return addresses): the call is about the player X4 moves there. */
static const uint32_t laud_player_sites[] = {0x703e43u, 0x70d09eu, 0x70d1b7u, 0x70d23eu, 0x70da03u, 0x70db25u,
                                             0x711f20u, 0x711ffdu, 0x713187u, 0x7131c3u, 0x702c31u};
#define LAUD_PLAYER_SITES (sizeof(laud_player_sites) / sizeof(*laud_player_sites))
static const unsigned char laud_music_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
static const unsigned char laud_take_call[6] = {0xff, 0x90, 0x68, 0x21, 0x00, 0x00}; /* call [rax+0x2168] */
typedef void (*laud_music_fn)(void *state, uint32_t mode, const uint64_t *hash);
typedef uint64_t (*laud_sound_fn)(void *, void *, void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                  uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void *(*laud_take_fn)(void *drop, void *collector);
typedef void **(*laud_out_fn)(void *, void **);
typedef unsigned char (*laud_class_fn)(const void *object, uint32_t class_id);
typedef unsigned char (*laud_filter_fn)(const void *filter, const void *object);
typedef const unsigned char *(*laud_data_fn)(const void *macro);
/* X4's functions (laud_pins), or a test's. */
typedef struct {
    laud_music_fn music;
    laud_sound_fn sound;
    laud_out_fn player_ship;
    laud_class_fn is_class;
    laud_filter_fn has_music;
    laud_data_fn space_data;
    const void *filter;
    void **music_state;
    void **sound_manager;
    const void *sound_none;
} laud_fns;
