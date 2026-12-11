/* Texture find, part: X4's code the module relies on, the stub data's layout and the two sites (the tests use
 * them; both builds). */

#define TXF_FN 0xfef2f0u /* the search */
#define TXF_LOOK 0xfef4c7u /* mov ebp,[r15+0x104350] (7 bytes) */
#define TXF_LOOP 0xfef4d0u /* the search from the start */
#define TXF_HIT 0xfef522u /* an entry with the hash: rcx the entry, ebx its place */
#define TXF_NOTE 0xfef558u /* the names agree: cmp ebx,0xffffff (6 bytes); je */
#define TXF_NONE 0xfef4f5u
#define TXF_FOUND 0xfef560u
#define TXF_PLACES 4096u /* power of two */
#define TXF_PAGE 0x1000u
#define TXF_PAGES 8u /* the stubs; then the places, the counters and the ways back */
/* The code relied on, the same bytes in both X4 builds: the look to the end of the loop, the hit's start,
 * the names' disagreement and the note. */
static const unsigned char txf_code_look[46] = {
        0x41, 0x8b, 0xaf, 0x50, 0x43, 0x10, 0x00, 0x90, 0x90, 0x41, 0x8b, 0xdd, 0x85, 0xed, 0x74, 0x1e,
        0x49, 0x8b, 0x97, 0x20, 0x42, 0x10, 0x00, 0x66, 0x90, 0x8b, 0xc3, 0x48, 0x6b, 0xc8, 0x58, 0x48,
        0x03, 0xca, 0x48, 0x39, 0x79, 0x10, 0x74, 0x33, 0xff, 0xc3, 0x3b, 0xdd, 0x72, 0xeb};
static const unsigned char txf_code_hit[7] = {0x48, 0x83, 0xc1, 0x28, 0x48, 0x8b, 0xd6};
static const unsigned char txf_code_note[16] = {0x48, 0xff, 0xc7, 0xe9, 0x78, 0xff, 0xff, 0xff,
                                                0x81, 0xfb, 0xff, 0xff, 0xff, 0x00, 0x74, 0x95};

static const unsigned char txf_look_head[7] = {0x41, 0x8b, 0xaf, 0x50, 0x43, 0x10, 0x00};
static const unsigned char txf_note_head[6] = {0x81, 0xfb, 0xff, 0xff, 0xff, 0x00};

/* The places, the counters and the ways back, on our page after the stubs (the stubs write places and
 * counts). */
typedef struct {
    uint32_t place[TXF_PLACES];
    volatile uint64_t hits, misses;
    void *hit, *loop, *none, *found;
} txf_data;
static const struct {
    unsigned rva, size;
    const unsigned char *head;
} txf_sites[2] = {{TXF_LOOK, 7, txf_look_head}, {TXF_NOTE, 6, txf_note_head}};
