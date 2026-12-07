/* lockstep_status_row.h: a status row that does not fit its buffer is cut, marked and counted; it is never nil.
 *
 * Why (4 Dec 2026). A status method builds its row in a fixed buffer and its builder answers 0 when the row does not fit;
 * the method then gave Lua nil. The probe asks most rows through ticklog.status with a 'missing' text, an assert: nil
 * there is an error in the probe's frame, and the probe stops the session ("the session stopped"). So a row that grew
 * past its buffer (one more player, one more counter after a merge, a long game's digits) was a stop of that client on
 * its next status tick, for a line of the log. Found when the merged release's C tests failed on a 512-byte test buffer
 * for the pilot death row (the live buffers were larger: no stop in play). The rows nearest their buffers in live logs
 * were WEAPON_FIRE_RNG (455 of 512 bytes), UI_LAZY (252 of 384) and REGION_CAMERA (2,026 of 3,072).
 *
 * The rule, at the method (the Lua side stays as it is): the buffer's first byte is cleared before the builder runs, and
 * srow_done takes the builder's answer.
 *   - 1..capacity-1: the row, as before.
 *   - The buffer is used up (the builder wrote to its last byte: snprintf cut the text there; or it answered a length that
 *     does not fit, as the builders that return snprintf's own count do): the row is cut. What stands is kept, its end is
 *     SROW_MARK, the cut is counted by method name, and the method gives that text. The probe writes one ERROR row per
 *     name (STATUS_ROW_CUT): loud in a test's log, and nothing a player's game stops for.
 *   - Anything else that is 0 (nothing written: the module is not armed, not the UI thread; or a part failed with room
 *     left): nil, as before. That is not a size question, and what the probe does with it is not changed here.
 * A cut row's front holds what the tools read first (stage, why, failures); the fields behind the cut are missing, so a
 * tool reading one of them finds none, as with nil.
 *
 * Also closed by this: the methods whose builders return snprintf's own count pushed that many bytes without a look at
 * the buffer's size (worker_layout_status, anim_listeners_status: a read past the stack buffer had the row outgrown it).
 * speech_local_status appended the input feedback's part behind the speech part and gave nil when that part did not
 * fit: the rule now comes after both parts. scan_long_status and scan_mode_status appended a text per player to a
 * local buffer without a look at its end (a write past it at the formats' widest values): both appends are bounded.
 *
 * The buffers. Every method the probe asks holds its row with every integer of its formats at its type's widest value
 * and eight pilot slots (test_lockstep_status_row.h); 34 buffers grew for that, most of them four times. The limit of
 * that test: the lists are as the test program starts them (the weapon shot list and the aim joints are filled; a list
 * that is empty there adds nothing to its row), so a row with a long list in a real game can still be cut. That is what
 * the rule above is for. The modules whose rows are nil while they are not armed are armed for that pass, and the test
 * fails on a row it could not measure (a nil row is named).
 *
 * Synthetic tests: test_lockstep_status_row.h (the rule; every probed row at its formats' widest values, eight slots).
 * tests/test_native_gate_status_rows.py: every method the probe asks through ticklog.status goes through srow_done, and
 * the probe's row for a cut. Not tested in a running game: no live row has been cut yet. */
#ifndef LOCKSTEP_STATUS_ROW_H
#define LOCKSTEP_STATUS_ROW_H
#define SROW_MARK " ...CUT"
#define SROW_NAMES 16u
#define SROW_NAME 48u
static volatile LONG64 srow_cuts;                 /* rows cut, all methods */
static char srow_names[SROW_NAMES][SROW_NAME];    /* the methods cut, in the order of their first cut */
static uint64_t srow_name_cuts[SROW_NAMES];
static unsigned srow_name_count;
static uint64_t srow_unnamed;                     /* cuts of methods beyond SROW_NAMES */
static void srow_count(const char *name) {
    InterlockedIncrement64(&srow_cuts);
    for(unsigned i=0;i<srow_name_count;i++) if(!strncmp(srow_names[i],name,SROW_NAME-1)) {++srow_name_cuts[i];return;}
    if(srow_name_count==SROW_NAMES) {++srow_unnamed;return;}
    snprintf(srow_names[srow_name_count],SROW_NAME,"%s",name);srow_name_cuts[srow_name_count++]=1;
}
/* The length a method gives Lua for its row (0: nil). out[0] was 0 before the builder ran; n is the builder's answer. */
static int srow_done(const char *name,char *out,size_t capacity,int n) {
    if(n>0 && (size_t)n<capacity) return n;
    if(capacity<sizeof(SROW_MARK)+1 || !out[0]) return 0;
    out[capacity-1]=0;
    size_t have=strlen(out);
    if(have!=capacity-1 && !(n>0 && (size_t)n>=capacity)) return 0;   /* room left: not a size question */
    if(have>capacity-sizeof(SROW_MARK)) have=capacity-sizeof(SROW_MARK);
    memcpy(out+have,SROW_MARK,sizeof(SROW_MARK));
    srow_count(name);
    return (int)(have+sizeof(SROW_MARK)-1);
}
/* gate.status_rows_status(): cuts=<all> names=<method>:<cuts>,... (- when none) more=<cuts of methods beyond the list>. */
static int srow_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"cuts=%lld names=%s",(long long)InterlockedCompareExchange64(&srow_cuts,0,0),srow_name_count?"":"-");
    for(unsigned i=0;n>0 && (size_t)n<capacity && i<srow_name_count;i++)
        n+=snprintf(out+n,capacity-(size_t)n,"%s%s:%llu",i?",":"",srow_names[i],(unsigned long long)srow_name_cuts[i]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," more=%llu",(unsigned long long)srow_unnamed);
    return n>0 && (size_t)n<capacity?n:0;
}
#endif
