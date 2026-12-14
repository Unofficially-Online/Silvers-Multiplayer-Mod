/* Cue name, types: the reader, the cue fields and limits, the pins of the code that writes the fields, the
 * checks and the path record, shared by the C module, its Rust shell, the modules that name cues and the
 * tests (determinism/scripts/md/cue_name.h). */

#ifndef LOCKSTEP_CUE_NAME_TYPES_H
#define LOCKSTEP_CUE_NAME_TYPES_H
#include <stddef.h>
#include <stdint.h>

/* ---- Field layout and pins ---- */

typedef int (*npc_reader)(const void *, void *, size_t);
#define CUE_PATH_NAME X4_OFF_CUE_OWN_NAME /* a static cue's own name (std::string) */
#define CUE_PATH_SCRIPT X4_OFF_CUE_MD_SCRIPT /* its MD script */
#define CUE_PATH_PARENT X4_OFF_CUE_PARENT /* its parent, 0 for a root */
#define CUE_PATH_DEF X4_OFF_CUE_DEFINITION /* its static cue: itself */
#define CUE_PATH_SLOTS X4_OFF_CUE_SUB_CUES /* its sub-cues by slot {begin, end, capacity} */
#define CUE_PATH_SCRIPT_NAME X4_OFF_SCRIPT_MD_SCRIPT_NAME /* the MD script's name (std::string) */
#define CUE_PATH_NAME_MAX 512u /* a name of 512 bytes or more is refused (static_string) */
#define CUE_PATH_LEVELS 64u /* more levels than this: a cycle (static_depth) */
#define CUE_PATH_SLOT_MAX 1000000u
#define CUE_PATH_TEXT 1024u /* the script RNG's text buffer; a longer encoded path is refused (static_long) */
#ifndef CUE_PATH_VT
/* MD::Cue::vftable, image relative (SCRIPT_RNG_CUE_VT, JOIN_CUE_VTABLE) */
#define CUE_PATH_VT X4_RVA_CUE_VTABLE
#endif
#ifndef NPC_STRING_LIBSTDCXX
/* Windows: the code that writes the fields (rva, size, SHA-256 of X4.exe's bytes). The hot join's file pins hold the same
 * ranges (join_pin_table), the modules check them live (npc_layout_pinned); the layout bytes inside them are checked
 * against the image in test_join_native_image and test_cue_path_native_image. */
/* static cue from XML */
#define CUE_PATH_PIN_XML \
    {0x1111170, 0x8ca, "27a2dc5c33ef1f48abda7e838b94698be140ef08b3536b1504d78db485f0f3d6"}
/* library sub-cue copy */
#define CUE_PATH_PIN_COPY \
    {0x1111dd0, 0x38a, "f4daaad92a9ee79f0c0e0b2adfccd1aab91b6590717dd6ba89ecf92e1438f07f"}
/* MD cue import */
#define CUE_PATH_PIN_IMPORT \
    {0x11121d0, 0x1724, "36b70b49de75b47b5e6f6d13a17131fa48184588abb8a8159074c605e1a5799f"}
/* MD import, second pass */
#define CUE_PATH_PIN_SECOND \
    {0x1118d70, 0x14f0, "ecd69fcb764f7fcd7fa98091707b20ba4e885723dfaa3436ce3cf52da31529aa"}
/* MD script from XML */
#define CUE_PATH_PIN_SCRIPT_XML \
    {0x110dff0, 0x183, "9a09124c464ec585596f69c29ff3c001f7ee3d21f73a21b19fd0d073759e1388"}
/* MD script from a save */
#define CUE_PATH_PIN_SCRIPT_SAVE \
    {0x110e180, 0x6af, "5b3ef5a387eb8d87e21466b9748786274530c56a7a44c3e1ce180785f3da4e60"}
#define CUE_PATH_PINS                                                                                       \
    CUE_PATH_PIN_XML, CUE_PATH_PIN_COPY, CUE_PATH_PIN_IMPORT, CUE_PATH_PIN_SECOND, CUE_PATH_PIN_SCRIPT_XML, \
            CUE_PATH_PIN_SCRIPT_SAVE
#endif

/* ---- The path record ---- */

enum {
    CUE_PATH_OK,
    CUE_PATH_BAD_SCRIPT,
    CUE_PATH_BAD_LEVEL,
    CUE_PATH_TOO_DEEP,
    CUE_PATH_BAD_STRING,
    CUE_PATH_NAMELESS_ROOT,
    CUE_PATH_BAD_SLOT,
    CUE_PATH_TOO_LONG
};
/* The path of static cue cue, or the check it was refused with and the fields that check read. */
typedef struct {
    uint64_t key;
    size_t length; /* FNV-1a 64 of the raw text; the encoded text's length */
    unsigned check, depth;
    uintptr_t cue, script, at, parent, vtable, def, own;
    uint64_t size;
    uint32_t slots;
    int why;
} cue_path;
#define CUE_FNV_BASIS 14695981039346656037ULL
#define CUE_P(p) ((unsigned long long)(uintptr_t)(p))
#endif
