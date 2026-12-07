/* The steering cursor read again right before the report that carries it is sealed (native_gate_pilot_fresh, on unless false;
 * protocol 5). This client's own record only, every slot.
 *
 * X4 reads the mouse for cursor steering early in a step (d88a10, inside the ship's update); the record is built in slot 6 and
 * leaves when the step is over (lockstep_input_times.h measures both gaps). The window procedure keeps the cursor's place up to
 * date all the while, so where it is at the end is known and was not used. Here, on the main thread, at the gate's tick (the
 * step over, the MoveWorker parked, every pass joined), d88a10 runs once more as pstk_cursor runs it and its three outputs
 * replace the record's: in the proposal about to be sealed and in this client's own copy of it (the prediction's, the echo's).
 *   only    cursor steering (the states 0xdd200 asks for and the mode +0x9053), whose outputs come from the cursor alone.
 *           Direct mouse steering adds up the mouse's way and clears it as it reads: left as it was.
 *   only    a record that has a cursor already, this client's controls active (no menu, no map) and its window in front.
 * What the step left in the three outputs and the flight control byte is put back; no other engine byte changes and d88a10
 * draws no random number. Every client applies what the permit carries, so nothing else in the session can tell.
 * Not read again: keys (X4's slot 4 turns them into actions, menus' too), pads, the gun's aim.
 * Row INPUT_TIMES, fresh=read again/changed/refused. A fault ends it (fresh=.../fault). */
static int pfresh_on=1;
static void *pfresh_controller,*pfresh_vtable;static uint64_t pfresh_tick;   /* d88a10's last call in a step */
static uint64_t pfresh_read,pfresh_changed,pfresh_refused;
static const char *pfresh_why="-";
static void pfresh_note(void *controller) {
    pfresh_controller=read_local(controller,&pfresh_vtable,8)?controller:NULL;pfresh_tick=stats.issued;
}
static int pfresh_mode(void) {
    unsigned char *input=NULL,b[0x10],over=0;   /* b: +0x9053..+0x9062 */
    if(!read_local(X4B(pnat_base,PNAT_INPUT),&input,8) || !input || !read_local(input+0x9053,b,sizeof(b)) || !read_local(input+0x9128,&over,1)) return 0;
    return b[0] && (b[3] || b[4]) && b[0xf] && (!b[6] || over);
}
static int pfresh_cursor(float fresh[3]) {
    void *vtable=NULL;volatile float *out=PNAT_F32(0x2f4b738);float kept[3];volatile int ok=0;
    if(!pfresh_controller || !read_local(pfresh_controller,&vtable,8) || vtable!=pfresh_vtable || !pfresh_mode()) return 0;
    for(unsigned i=0;i<3;i++) kept[i]=out[i];
    __try {pstk_cursor_run(pfresh_controller,0);for(unsigned i=0;i<3;i++) fresh[i]=out[i];ok=1;}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {pfresh_on=0;pfresh_why="fault";}
    for(unsigned i=0;i<3;i++) out[i]=kept[i];
    return ok && isfinite(fresh[0]) && isfinite(fresh[1]) && isfinite(fresh[2]);
}
/* The stock section's bytes in a mux proposal (hex), or 0. */
static size_t pfresh_section(const char *blob,size_t length,unsigned size) {
    unsigned char b[2];unsigned n=0;
    if(length<4 || length%2 || !pearly_unhex(blob,4,b,2,&n) || b[0]!=0x4d || b[1]!=1) return 0;
    for(size_t at=4;at+4<=length;) {
        if(!pearly_unhex(blob+at,4,b,2,&n) || !b[1] || 2u*b[1]>length-at-4) return 0;
        if(b[0]==0x53) return b[1]==size?at+4:0;
        at+=4+2u*b[1];
    }
    return 0;
}
/* Right before the report of tick is written: blob is its proposal. */
static void pfresh_seal(uint64_t tick,char *blob) {
    static const char digits[]="0123456789abcdef";
    if(!pfresh_on || !wire_adaptive || !tick || !pstk_capturing || !pnat_is_live() || pfresh_tick!=tick || pstk_local_active!=1) return;
    pstk_local *l=&pstk_locals[tick%PSTK_RING];float fresh[3];unsigned char bytes[12],there[PSTK_BYTES_MAX];unsigned n=0;
    if(!l->used || l->capture!=tick || !(l->bytes[1]&PSTK_FLAG_CURSOR)) return;
    const size_t at=pfresh_section(blob,strlen(blob),l->length);
    if(!at || !pearly_unhex(blob+at,2u*l->length,there,sizeof(there),&n) || memcmp(there,l->bytes,l->length)) {++pfresh_refused;return;}
    if(!pstk_focused() || !pfresh_cursor(fresh)) {++pfresh_refused;return;}
    ++pfresh_read;
    for(unsigned i=0;i<3;i++) {uint32_t v;memcpy(&v,&fresh[i],4);for(unsigned b=0;b<4;b++) bytes[4*i+b]=(unsigned char)(v>>(8*b));}   /* as pstk_encode */
    if(!memcmp(bytes,l->bytes+4,sizeof(bytes))) return;
    memcpy(l->bytes+4,bytes,sizeof(bytes));
    for(unsigned i=0;i<sizeof(bytes);i++) {blob[at+8+2*i]=digits[bytes[i]>>4];blob[at+9+2*i]=digits[bytes[i]&15];}
    ++pfresh_changed;
}
static int pfresh_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity," fresh=%d/%llu/%llu/%llu/%s",pfresh_on,(unsigned long long)pfresh_read,(unsigned long long)pfresh_changed,
        (unsigned long long)pfresh_refused,pfresh_why);
    return n>0 && (size_t)n<capacity?n:0;
}
