/* Gate, part: the original-byte view: every module's code patch undone in a copy (fp_patch_overlaps,
 * fp_patch_view). */
static int pcol_overlaps(const void *source, size_t bytes);
static void pcol_unpatch_copy(const void *source, void *copy, size_t bytes); /* players/player_colours.h */
/* Every site the unpatchers put back is in X4's code: a read outside its executable sections needs none.
 * Only the coverage marks keep their own test. An image without section headers (a test's) keeps it all. */
#define FP_VIEW_IMAGE_SPAN 0x6fa9000u
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (originals_restore, sections_read) */
static int fp_patch_overlaps(const void *source, size_t bytes) {
    return osolv_overlaps(source, bytes) || nsolv_overlaps(source, bytes) || xrcp_overlaps(source, bytes) ||
           pcol_overlaps(source, bytes) || pmath_overlaps(source, bytes) || spo_overlaps(source, bytes) ||
           nrw_overlaps(source, bytes) || wai_overlaps(source, bytes) || scw_overlaps(source, bytes) ||
           navs_overlaps(source, bytes) || pdec_overlaps(source, bytes) || pbud_overlaps(source, bytes) ||
           ptf_overlaps(source, bytes) || bpose_overlaps(source, bytes) || stc_overlaps(source, bytes) ||
           fr_len_overlaps(source, bytes) || cov_overlaps(source, bytes) || sinit_overlaps(source, bytes) ||
           ppar_overlaps(source, bytes) || ppass_overlaps(source, bytes) || travel_overlaps(source, bytes) ||
           seta_overlaps(source, bytes) || park_overlaps(source, bytes) || gshadow_overlaps(source, bytes) ||
           gplay_overlaps(source, bytes) || gturn_overlaps(source, bytes) ||
           pvehk_now_overlaps(source, bytes) || fnot_overlaps(source, bytes) || scf_overlaps(source, bytes) ||
           tsig_overlaps(source, bytes) || phyc_overlaps(source, bytes) || rwalk_overlaps(source, bytes) ||
           txf_overlaps(source, bytes);
}
/* [lo, hi): the RVAs of base's executable sections, from its headers; 0 when it has none. */
static int fp_view_exec_span(const unsigned char *base, uint32_t *lo, uint32_t *hi) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[96];
    SIZE_T got = 0;
    const HANDLE self = GetCurrentProcess();
    if (!base || !ReadProcessMemory(self, base, &dos, sizeof(dos), &got) || got != sizeof(dos) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || dos.e_lfanew > 0x10000) {
        return 0;
    }
    if (!ReadProcessMemory(self, base + dos.e_lfanew, &nt, sizeof(nt), &got) || got != sizeof(nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return 0;
    }
    const unsigned count = nt.FileHeader.NumberOfSections;
    if (!count || count > sizeof(sections) / sizeof(*sections)) {
        return 0;
    }
    const unsigned char *first = base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                                 nt.FileHeader.SizeOfOptionalHeader;
    if (!ReadProcessMemory(self, first, sections, count * sizeof(*sections), &got) ||
        got != count * sizeof(*sections)) {
        return 0;
    }
    uint32_t a = UINT32_MAX, b = 0;
    for (unsigned i = 0; i < count; i++) {
        if (!(sections[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            continue;
        }
        const uint32_t start = sections[i].VirtualAddress, size = sections[i].Misc.VirtualSize
                                                                          ? sections[i].Misc.VirtualSize
                                                                          : sections[i].SizeOfRawData;
        if (start < a) {
            a = start;
        }
        if (start + size > b) {
            b = start + size;
        }
    }
    if (!b || b <= a || b > nt.OptionalHeader.SizeOfImage) {
        return 0;
    }
    *lo = a;
    *hi = b;
    return 1;
}
/* The span is read once per image and published after its bounds. */
static void fp_view_span(const unsigned char **lo, const unsigned char **hi) {
    const unsigned char *base = image;
    if (base && fp_view_image == base) {
        *lo = fp_view_lo;
        *hi = fp_view_hi;
        return;
    }
    uint32_t a = 0, b = 0;
    if (fp_view_exec_span(base, &a, &b)) {
        *lo = base + a;
        *hi = base + b;
    } else {
        *lo = base;
        *hi = X4P(FP_VIEW_IMAGE_SPAN);
    }
    fp_view_lo = *lo;
    fp_view_hi = *hi;
    MemoryBarrier();
    fp_view_image = base;
}
/* copy holds bytes read at source: every module's patch in place is undone in it. */
static void fp_patch_view(const void *source, void *copy, size_t bytes) {
    if (image) {
        const unsigned char *lo, *hi;
        fp_view_span(&lo, &hi);
        if ((const unsigned char *)source >= hi || (const unsigned char *)source + bytes <= lo) {
            cov_unpatch_copy(source, copy, bytes);
            return;
        }
    }
    osolv_unpatch_copy(source, copy, bytes);
    nsolv_unpatch_copy(source, copy, bytes);
    xrcp_unpatch_copy(source, copy, bytes);
    pcol_unpatch_copy(source, copy, bytes);
    pmath_unpatch_copy(source, copy, bytes);
    spo_unpatch_copy(source, copy, bytes);
    nrw_unpatch_copy(source, copy, bytes);
    wai_unpatch_copy(source, copy, bytes);
    scw_unpatch_copy(source, copy, bytes);
    navs_unpatch_copy(source, copy, bytes);
    pdec_unpatch_copy(source, copy, bytes);
    pbud_unpatch_copy(source, copy, bytes);
    ptf_unpatch_copy(source, copy, bytes);
    bpose_unpatch_copy(source, copy, bytes);
    stc_unpatch_copy(source, copy, bytes);
    fr_len_unpatch_copy(source, copy, bytes);
    cov_unpatch_copy(source, copy, bytes);
    sinit_unpatch_copy(source, copy, bytes);
    ppar_unpatch_copy(source, copy, bytes);
    ppass_unpatch_copy(source, copy, bytes);
    travel_unpatch_copy(source, copy, bytes);
    seta_unpatch_copy(source, copy, bytes);
    park_unpatch_copy(source, copy, bytes);
    gshadow_unpatch_copy(source, copy, bytes);
    gplay_unpatch_copy(source, copy, bytes);
    gturn_unpatch_copy(source, copy, bytes);
    pvehk_now_unpatch_copy(source, copy, bytes);
    fnot_unpatch_copy(source, copy, bytes);
    scf_unpatch_copy(source, copy, bytes);
    tsig_unpatch_copy(source, copy, bytes);
    phyc_unpatch_copy(source, copy, bytes);
    rwalk_unpatch_copy(source, copy, bytes);
    txf_unpatch_copy(source, copy, bytes);
}
#endif
