/* A player's ship is open to its pilot, DEFAULT ON in play (native_gate_ship_sound_open; presentation only, every
 * client; stop reason 221 with the player sound package, lockstep_pilot_death.h psnd_check).
 *
 * X4 9.00 muffles a sound between its emitter and the listener room (the sound manager [0x6cf15b8]+0x88, the cockpit
 * of the player's ship): XSfx's placement 0x14f1120 asks the emitter's interface slot 7 (0x3e89b0) for a factor, the
 * product of every component's transmission on the way from the emitter and from the listener up to their common
 * ancestor (slots 790/791 of each, U::Positional 0x34fe60/0x34fe80: its macro's +0x250/+0x254). Below 1 the voice
 * takes the manager's occlusion curve and its low-pass filter (0x14f1af0, 0x14f9450). A ship's and a cockpit's own
 * slots (U::Ship 0x7dca80/0x7dcac0, U::Cockpit 0x3ca5d0/0x3ca650, its class-0x75 ancestor) answer 1 when ship slot 1147
 * (0x7dcb00, +0x23d8 in the six ship vtables; the space suit has its own) says the ship is open: its pilot post holds
 * an entity that controls it (0x44d680: the ship's control entities +0x418 at the pilot post's index, an entity of
 * class 0x2c whose controlled-object vector names the ship there). X4's own player sits at slot 1's post; a slot
 * player P_k (k = 2..N) is no child of its ship (lockstep_pilot_slots.h: upward pointers only), so slot k's ship was
 * closed. On client k every sound outside its own cockpit came through slot k's closed hull and cockpit: muffled and
 * quieter (render_parity, --solo 2 run of 2 Dec: the battle's weapon loops, boosts and engines low-passed at every
 * reading on client 2, never on client 1 at the same spot; a player's ship heard from another client the same).
 * The four calls of slot 1147 in the image are those four transmission slots (0x3ca630, 0x3ca6b0, 0x7dca8c, 0x7dcacc),
 * so the slot is the sound's alone. Here the six vtable entries are ours (data CAS, as lockstep_ship_sound.h's slot
 * 1143): a seated slot's ship (pslots[k], k = 2..N, seated) answers open, as a ship whose pilot sits at its post does;
 * every other ship X4's own answer. The same on every client, presentation only: the answer reaches the sound's
 * occlusion and nothing else. Pinned: 0x7dcb00, the four transmission slots and their calls, the six entries. Status
 * open=on/installed/calls/slot_answers. */
#define SOPEN_FN 0x7dcb00u
#define SOPEN_FN_SIZE 0x94u
#define SOPEN_FN_SHA "b624e50a4fe7876ef5023b4d3ab12826765603bc749efcaa58bfd5bd0eef0f80"
#define SOPEN_SLOT 0x23d8u                /* ship vtable slot 1147 */
#define SOPEN_VTABLES 6u
static const unsigned sopen_vtables[SOPEN_VTABLES]={0x2b84a98u,0x2b7d738u,0x2b7feb8u,0x2b82440u,0x2b9bff8u,0x2b99a88u};
static const unsigned sopen_calls_at[4]={0x3ca630u,0x3ca6b0u,0x7dca8cu,0x7dcaccu};   /* call qword [rax+0x23d8] */
static const unsigned char sopen_call_bytes[6]={0xff,0x90,0xd8,0x23,0x00,0x00};
static const struct {unsigned rva,size;const char *sha;} sopen_users[4]={
    {0x7dca80u,0x3bu,"08668aed4302ec64a71779a85f3adb4402fbae89ae7a73b14051269f44fbf7c1"},    /* U::Ship slot 790 */
    {0x7dcac0u,0x3bu,"e9b98cb8602a246b4ba5943d4e8a098fa18dd1528fa9c27f48a4fdea149cd970"},    /* U::Ship slot 791 */
    {0x3ca5d0u,0x7du,"69aed8ae4d74505cc45fd4f87015b986dbd20596bc08b83597890fed39c2a348"},    /* U::Cockpit slot 790 */
    {0x3ca650u,0x7du,"3255755dbd631a94c715471747c79bb1dc7611d41dda23d74037c11a242c32ff"}};   /* U::Cockpit slot 791 */
typedef unsigned char (*sopen_fn)(void *);
static int sopen_on,sopen_installed;
static unsigned char sopen_swapped[SOPEN_VTABLES];
static volatile LONG64 sopen_calls,sopen_slot_answers;
static sopen_fn sopen_original_override;   /* tests: in place of 0x7dcb00 */
static int sopen_pins(void) {
    if(!hash_ok(X4P(SOPEN_FN),SOPEN_FN_SIZE,SOPEN_FN_SHA)) return 0;
    for(unsigned i=0;i<4;i++) {
        if(!hash_ok(X4P(sopen_users[i].rva),sopen_users[i].size,sopen_users[i].sha) || memcmp(X4P(sopen_calls_at[i]),sopen_call_bytes,6)) return 0;
    }
    return 1;
}
/* The slot (2..N) whose player sits in this ship now; 0 none. */
static unsigned sopen_slot_of(const void *ship) {
    if(!ship) return 0;
    for(unsigned k=2;k<=PILOT_SLOTS;k++) if(pslots[k].seated && pslots[k].ship==ship) return k;
    return 0;
}
static __attribute__((noinline)) unsigned char sopen_wrapper(void *ship) {
    InterlockedIncrement64(&sopen_calls);
    if(sopen_slot_of(ship)) {InterlockedIncrement64(&sopen_slot_answers);return 1;}
    return (sopen_original_override?sopen_original_override:(sopen_fn)(void *)(X4P(SOPEN_FN)))(ship);
}
static int sopen_owned(void) {
    for(unsigned i=0;i<SOPEN_VTABLES;i++) if(sopen_swapped[i] && *(void *volatile *)(X4P(sopen_vtables[i])+SOPEN_SLOT)!=(void *)sopen_wrapper) return 0;
    return 1;
}
static int sopen_unswap(void) {
    int all=1;
    for(unsigned i=0;i<SOPEN_VTABLES;i++) if(sopen_swapped[i]) {
        if(script_rng_slot_swap(sopen_vtables[i]+SOPEN_SLOT,(void *)sopen_wrapper,X4P(SOPEN_FN))) sopen_swapped[i]=0;else all=0;
    }
    return all;
}
/* The six entries ours (gate.ship_sound_open(1), every client, before the session runs); 0 when an entry is not X4's. */
static int sopen_install(void) {
    if(sopen_installed) return 1;
    for(unsigned i=0;i<SOPEN_VTABLES;i++) {
        void *entry=NULL;
        if(!read_local(X4P(sopen_vtables[i])+SOPEN_SLOT,&entry,8) || entry!=(void *)(X4P(SOPEN_FN))) {sopen_unswap();return 0;}
        if(!script_rng_slot_swap(sopen_vtables[i]+SOPEN_SLOT,X4P(SOPEN_FN),(void *)sopen_wrapper)) {sopen_unswap();return 0;}
        sopen_swapped[i]=1;
    }
    sopen_installed=1;return 1;
}
static void sopen_restore(void) {
    if(!sopen_installed) return;
    if(sopen_unswap()) sopen_installed=0;   /* a foreign value stays: the tick check names it */
}
static int sopen_intact(void) {return !sopen_installed || sopen_owned();}
static int sopen_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity," open=%d/%d/%lld/%lld",sopen_on,sopen_installed,(long long)sopen_calls,(long long)sopen_slot_answers);
    return n>0 && (size_t)n<capacity?n:0;
}
