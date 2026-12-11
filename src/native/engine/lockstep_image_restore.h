/* A second session in the same X4 (native_gate_again, test only): X4's read-only sections put back as they were before
 * this copy of the gate patched them.
 *
 * Measured (E0, 10 Dec, hotfix X4, 2 clients, both by Exit to main menu): after the stop an X4 at its start menu still
 * differs from its X4.exe in 24 ranges, 105 bytes, the same on both clients, for minutes: 11 call/jump sites (KillRecursive,
 * the four Player::*MemoryType flushes of player_gone, the pilot slots' UniverseFrameUpdate and control-end sites, Macro
 * vfunc0, the timed sweep's entry) and 13 vtable slots pointing into the gate (Room/Cockpit/ControlRoom slot 703, the
 * FlightControl events' Dispatch, four UI::ICom sources' slots 114/118). Several are kept on purpose through X4's own world
 * teardown, which runs after the gate's stop (player_gone; the pilot slots left seated). The next copy's pins hash X4's
 * bytes, so they must be X4's again before it starts (E1a, 10 Dec: copy 2 refused "pilot stock refused: pins_slots:9fe2d7").
 *
 * imr_take (once per DLL, before this copy patches anything; the probe calls gate.image_take() right after it chose the
 * copy, at X4's first start menu for copy 1): a copy of every section without IMAGE_SCN_MEM_WRITE except .reloc (about
 * 49 MB on 9.00 and the hotfix).
 * imr_restore (gate.unhook(), once, only when this copy's session is over AND X4 is at its start menu: the world those
 * kept hooks served is gone, because X4 enters the "startmenu" game start only after its world teardown 0x9ec1d0 has run
 * (the player_gone guard's last use). The probe asks at its start-menu UI init; the gate checks X4's own export
 * GetGameStartName() itself as well): every aligned 16-byte block that differs from the copy goes back by one 16-byte
 * compare-and-swap (an instruction inside one block is never seen torn; E0's 11 code sites each lie inside one block; a
 * range that crosses a block edge is counted as split=), then the whole copy is compared again. The stubs the old sites
 * pointed at stay loaded (the DLL is pinned), so a thread still inside one returns to X4 as before. Answers the ranges
 * still differing after (0: clean), and frees the copy.
 * imr_status: the stage, the counts before/after, and the RVAs of the ranges restored (was=) and still differing (left=). */
#pragma once
#define IMR_SECTIONS 12u
#define IMR_GAP 8u      /* differing bytes this close are one range (as tools/dev/x4_image_diff.py) */
#define IMR_LISTED 32u  /* range RVAs kept for the status row */
typedef struct {uint32_t rva,size;} imr_section_t;
typedef struct {uint32_t ranges,bytes,split,listed;uint32_t rva[IMR_LISTED];uint16_t len[IMR_LISTED];} imr_diff_t;
static imr_section_t imr_sections[IMR_SECTIONS];
static unsigned imr_count;
static unsigned char *imr_copy,*imr_base;
static size_t imr_bytes;
static const char *imr_stage="idle";
static imr_diff_t imr_before,imr_after;
static uint64_t imr_blocks_restored,imr_blocks_failed;
static int imr_done;
/* The read-only sections of the image at base (its in-memory headers), .reloc left out. */
static unsigned imr_sections_of(const unsigned char *base,imr_section_t *out,unsigned max) {
    if(!base || base[0]!='M' || base[1]!='Z') return 0;
    uint32_t pe;memcpy(&pe,base+0x3c,4);
    if(memcmp(base+pe,"PE\0\0",4)) return 0;
    uint16_t sections,optional;memcpy(&sections,base+pe+6,2);memcpy(&optional,base+pe+20,2);
    const unsigned char *s=base+pe+24+optional;unsigned n=0;
    for(unsigned i=0;i<sections && n<max;i++,s+=40) {
        uint32_t size,rva,flags;memcpy(&size,s+8,4);memcpy(&rva,s+12,4);memcpy(&flags,s+36,4);
        if((flags&0x80000000u) || !size || !memcmp(s,".reloc",6)) continue;
        out[n].rva=rva;out[n].size=size;n++;
    }
    return n;
}
static int imr_take(unsigned char *base) {
    if(imr_copy || imr_done) return 2;   /* once per copy of the DLL */
    imr_stage="sections";imr_count=imr_sections_of(base,imr_sections,IMR_SECTIONS);if(!imr_count) return 0;
    size_t total=0;for(unsigned i=0;i<imr_count;i++) total+=imr_sections[i].size;
    imr_stage="alloc";imr_copy=VirtualAlloc(NULL,total,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!imr_copy) return 0;
    size_t at=0;
    for(unsigned i=0;i<imr_count;i++) {memcpy(imr_copy+at,base+imr_sections[i].rva,imr_sections[i].size);at+=imr_sections[i].size;}
    imr_base=base;imr_bytes=total;imr_stage="taken";return 1;
}
static void imr_range_end(imr_diff_t *d,uint32_t first,uint32_t last) {
    if((first>>4)!=(last>>4)) ++d->split;   /* across a 16-byte block edge: put back by two writes */
    if(d->listed<IMR_LISTED) {d->rva[d->listed]=first;d->len[d->listed]=(uint16_t)(last-first+1u);d->listed++;}
}
/* The ranges and bytes where the image differs from the copy now, with the first IMR_LISTED ranges' RVAs. */
static void imr_diff(imr_diff_t *d) {
    memset(d,0,sizeof(*d));if(!imr_copy) return;
    size_t at=0;
    for(unsigned i=0;i<imr_count;i++) {
        const unsigned char *now=imr_base+imr_sections[i].rva,*was=imr_copy+at;size_t first=(size_t)-1,last=(size_t)-1;
        for(size_t k=0;k<imr_sections[i].size;k++) if(now[k]!=was[k]) {
            if(last==(size_t)-1 || k-last>IMR_GAP) {
                if(last!=(size_t)-1) imr_range_end(d,imr_sections[i].rva+(uint32_t)first,imr_sections[i].rva+(uint32_t)last);
                ++d->ranges;first=k;
            }
            ++d->bytes;last=k;
        }
        if(last!=(size_t)-1) imr_range_end(d,imr_sections[i].rva+(uint32_t)first,imr_sections[i].rva+(uint32_t)last);
        at+=imr_sections[i].size;
    }
}
static int imr_put_block(unsigned char *block,const unsigned char *was) {
    DWORD old,ignored;
    if(!VirtualProtect(block,16,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned __int128 current,desired;memcpy(&current,(const void*)block,16);memcpy(&desired,was,16);
    int ok=current==desired || __sync_val_compare_and_swap((unsigned __int128*)block,current,desired)==current;
    VirtualProtect(block,16,old,&ignored);FlushInstructionCache(GetCurrentProcess(),block,16);
    return ok;
}
static int imr_restore(void) {
    if(imr_done) return (int)imr_after.ranges;
    if(!imr_copy) {imr_stage="no_copy";return -1;}
    imr_diff(&imr_before);
    size_t at=0;
    for(unsigned i=0;i<imr_count;i++) {
        unsigned char *now=imr_base+imr_sections[i].rva;const unsigned char *was=imr_copy+at;
        for(size_t k=0;k+16u<=imr_sections[i].size;k+=16u)   /* sections are page aligned: blocks are aligned */
            if(memcmp(now+k,was+k,16)) {if(imr_put_block(now+k,was+k)) ++imr_blocks_restored;else ++imr_blocks_failed;}
        const size_t tail=imr_sections[i].size&~(size_t)15;   /* a section's last partial block: byte by byte */
        if(tail<imr_sections[i].size && memcmp(now+tail,was+tail,imr_sections[i].size-tail)) {
            DWORD old,ignored;
            if(VirtualProtect(now+tail,imr_sections[i].size-tail,PAGE_EXECUTE_READWRITE,&old)) {
                memcpy(now+tail,was+tail,imr_sections[i].size-tail);VirtualProtect(now+tail,imr_sections[i].size-tail,old,&ignored);++imr_blocks_restored;
            } else ++imr_blocks_failed;
        }
        at+=imr_sections[i].size;
    }
    imr_diff(&imr_after);
    imr_done=1;imr_stage=imr_after.ranges?"left":"clean";
    VirtualFree(imr_copy,0,MEM_RELEASE);imr_copy=NULL;
    return (int)imr_after.ranges;
}
/* X4 at its start menu: its own export GetGameStartName() (a PE export of X4.exe, read on the UI's thread) names
 * "startmenu". -1 without the export. */
static int imr_at_start_menu(void) {
    typedef const char *(*name_fn)(void);
    const name_fn name=(name_fn)(void*)GetProcAddress(GetModuleHandleW(NULL),"GetGameStartName");
    if(!name) return -1;
    const char *now=name();
    return now && !strcmp(now,"startmenu");
}
/* gate.unhook(): -2 a session plays or none was played; -3 X4 is not at its start menu (its world may still be torn
 * down, the kept hooks still serve it); else imr_restore(). */
static int imr_unhook(int used_now,int active_now,int menu) {
    if(!used_now || active_now) return -2;
    if(menu!=1) {if(!imr_done) imr_stage="not_menu";return -3;}
    return imr_restore();
}
static int imr_list(char *out,size_t capacity,const imr_diff_t *d) {
    if(!d->listed) return snprintf(out,capacity,"-");
    size_t n=0;
    for(uint32_t i=0;i<d->listed && n<capacity;i++) {
        const int w=snprintf(out+n,capacity-n,"%s%x+%u",i?",":"",d->rva[i],(unsigned)d->len[i]);
        if(w<0) break;
        n+=(size_t)w;
    }
    if(d->listed<d->ranges && n<capacity) n+=(size_t)snprintf(out+n,capacity-n,",...");
    return (int)(n<capacity?n:capacity-1);
}
static int imr_status(char *out,size_t capacity) {
    char was[IMR_LISTED*16+8],left[IMR_LISTED*16+8];imr_list(was,sizeof(was),&imr_before);imr_list(left,sizeof(left),&imr_after);
    const int n=snprintf(out,capacity,"image=%s sections=%u copy_mb=%.1f before=%u/%u after=%u/%u split=%u blocks=%llu failed=%llu was=%s left=%s",
        imr_stage,imr_count,(double)imr_bytes/1048576.0,imr_before.ranges,imr_before.bytes,imr_after.ranges,imr_after.bytes,imr_before.split,
        (unsigned long long)imr_blocks_restored,(unsigned long long)imr_blocks_failed,was,left);
    return n>0 && (size_t)n<capacity?n:0;
}
