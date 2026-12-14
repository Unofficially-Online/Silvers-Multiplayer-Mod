/* Nav meshes, part. Watch buffers and callbacks shared by C and Rust. */

#define NMESH_REQ_STUB 0x400u /* on the stubs page: jmp [rip] to the request entry */
#define NMESH_BOUNDS_STUB 0x420u /* jmp [rip] to the bounds entry */
#define NMESH_REQ_RING 4096u
#define NMESH_GEOM_RING 16384u
#define NMESH_WATCH_OWNERS 512u /* components noted per gather */
#define NMESH_WATCH_PARTS 2048u /* geometries noted per gather */
#define NMESH_NAME 40u
/* The request's first two instructions (mov rax,rsp; mov [rax+0x18],rbx) go on the watch's trampoline. */
static const unsigned char nmesh_req_head[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18};
#define NMESH_REQ_PIN_SIZE 0x40u
#define NMESH_REQ_PIN_SHA "062420351f4cf2bdef308e4216adc78576e5991ffaca7d87fa8b4bd7dc2e4eb7"
/* The bounds call (ff 90 c0 14 00 00): the watch's five bytes are a call to its stub, the sixth stays. */
static const unsigned char nmesh_bounds_original[6] = {0xff, 0x90, 0xc0, 0x14, 0x00, 0x00};
typedef struct {
    uint64_t tick, owner, listener_id;
    float box[4];
    uint32_t thread, scope, site, listener_class, frames[8];
} nmesh_req_row;
typedef struct {
    uint64_t take, id, owner, hash;
    uint32_t index, count, owner_class, kind, source, children, live_children;
    float pose_diff, link_diff;
    char name[NMESH_NAME];
    uint8_t gkind;
} nmesh_geom_row;
enum {
    NMESH_SRC_NONE,
    NMESH_SRC_BANK,
    NMESH_SRC_OWN
}; /* an animated part's stock pose: the published bank, the part's own +0xf0 */
/* The watch's state: the UI thread installs it. The rings' counts are interlocked: any thread writes rows. */
static int nmesh_watch_on, nmesh_req_installed, nmesh_bounds_installed;
static unsigned char nmesh_req_patched[5], nmesh_bounds_patched[5];
static nmesh_req_row *nmesh_req_ring;
static nmesh_geom_row *nmesh_geom_ring;
static volatile LONG64 nmesh_req_rows, nmesh_geom_rows;
/* Per gather (one at a time, on the thread that runs it): the owners in loop order, each with the entry count
 * before it, and per entry the animated part's notes. */
typedef struct {
    void *component;
    uint32_t start;
    float link_diff;
} nmesh_owner_note;
typedef struct {
    uint8_t source;
    float diff;
} nmesh_part_note;
static nmesh_owner_note nmesh_owners[NMESH_WATCH_OWNERS];
static unsigned nmesh_nowners;
static nmesh_part_note nmesh_parts[NMESH_WATCH_PARTS];
static const unsigned char *nmesh_watch_list; /* the gather's parts vector while it runs */
static volatile DWORD nmesh_watch_thread; /* the thread running the noted gather */
#define NMESH_WATCH_JOIN 0xffffffffu /* handed over: the join's thread takes the notes */
