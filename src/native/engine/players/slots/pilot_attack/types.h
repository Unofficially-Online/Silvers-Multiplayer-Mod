/* Pilot attack, types: X4's code and data the module patches and calls, the original bytes of its sites, the
 * pins and the function types tests replace, shared by the C module, its Rust shell and its kept C part
 * (players/slots/pilot_attack.h).
 * History: docs/native/history/pilot_attack.md */

#ifndef LOCKSTEP_PILOT_ATTACK_TYPES_H
#define LOCKSTEP_PILOT_ATTACK_TYPES_H

/* ---- X4 code: the sites, their bytes and the page layout ---- */

#define PATK_STOP_REASON 240u
#define PATK_FN 0x51ff10u
#define PATK_SITE 0x520172u /* test rbp,rbp; je 5201c1; cmp rsi,rdi; jne 5201c1 */
#define PATK_PLAYER_PATH 0x52017cu /* the AttackedComponentEvent posted on rbp */
#define PATK_GROUP_PATH 0x5201c1u /* the attacked object's vfunc +0x1d48 */
#define PATK_CONTROLLING 0x1c50u /* the player's vfunc: controls something (with 0: yes) */
#define PATK_IS_CLASS 0x11e8u /* component vtable: IsClass */
#define PATK_CLASS_CONTROLLED 0x70
#define PATK_DEPTH 16u
#define PATK_STUB_HANDLER 0x30u /* the stub's data: handler, player path, attacked-by path */
#define PATK_POST_SITE 0x5201bau /* call 99a3f0: the player path's post on rbp */
#define PATK_POST 0x99a3f0u /* EventSource::PostEvent(source, event, time, immediate) */
#define PATK_POST_STUB 0x60u /* on the page: jmp [rip]; patk_post */
#define PATK_OWNER_FN 0x6d0b80u /* Object::vfunc126: a player-owned object attacked something */
/* its call 99a3f0: the PlayerOwnedObjectAttackedObjectEvent on the universe player */
#define PATK_OWNER_SITE 0x6d0cd4u
#define PATK_OWNER_STUB 0x70u /* on the page: jmp [rip]; patk_owner_post */
#define PATK_BOOST_FN 0x5203f0u /* Destructible: attacked by (method, attacker, weapon, victim, time, ...) */
#define PATK_BOOST_FN_SIZE 0x3d3u
/* mov rcx,[rsi+0x318]: the weapon's controller (rsi weapon, rbx attacker) */
#define PATK_BOOST_SITE 0x520628u
#define PATK_BOOST_FULL 0x52066eu /* the boost at X4's full weight */
#define PATK_BOOST_STRAY 0x520641u /* the stray-shot test (0.01 unless the attacker fights the victim) */
#define PATK_BOOST_STUB 0x80u /* on the page: the question's stub, its three addresses at +0xa8 */
#define PATK_BOOST_STUB_CODE 0x24u
#define PATK_WEAPON_CONTROLLER 0x318u
#define PATK_CONTROLLER_PLAYERS 0x80u /* controller vfunc: the player's (PlayerShootController yes) */
/* Object::vfunc126: call [rax+0x1620], the attacker's true owner (rcx the attacker) */
#define PATK_OWNER_CALL 0x6d0b99u
#define PATK_OWNER_ANSWER_STUB 0xc0u /* on the page: jmp [rip]; patk_owner_answer */
/* Scripts::FactionRelationAction::Execute: add_faction_relation / set_faction_relation */
#define PATK_REL_FN 0xbdacc0u
#define PATK_REL_FN_SIZE 0x11fu
/* call 0x9da850(faction, otherfaction, value, reason): add_faction_relation */
#define PATK_REL_ADD_SITE 0xbdad9du
/* call 0x9da580(faction, otherfaction, value, reason, 1): set_faction_relation */
#define PATK_REL_SET_SITE 0xbdadbdu
#define PATK_REL_ADD 0x9da850u
#define PATK_REL_SET 0x9da580u
#define PATK_REL_ADD_STUB 0xd0u /* on the page: jmp [rip]; patk_rel_add */
#define PATK_REL_SET_STUB 0xe0u /* on the page: jmp [rip]; patk_rel_set */
#define PATK_CLAIM_FN 0xbbdf30u /* Scripts::ClaimShipAction::Execute: claim_ship target= pilot= faction= */
#define PATK_CLAIM_FN_SIZE 0x565u
/* call [rax+0x1f40]: the target's Claim(pilot, faction) (rcx ship, rdx pilot, r8 faction) */
#define PATK_CLAIM_SITE 0xbbe38du
#define PATK_CLAIM_SLOT 0x1f40u
/* the pilot= path: mov rcx,[rdi]; mov r9,[rcx+0x1f40] (then rcx ship, rdx pilot, r8 faction; call r9) */
#define PATK_CLAIM_PILOT_SITE 0xbbe301u
#define PATK_CLAIM_STUB 0xf0u /* on the page: jmp [rip]; patk_claim */
#define PATK_STUB_SIZE 0x100u
static const unsigned char patk_site_original[10] = {0x48, 0x85, 0xed, 0x74, 0x4a,
                                                     0x48, 0x3b, 0xf7, 0x75, 0x45};
static const unsigned char patk_boost_original[7] = {0x48, 0x8b, 0x8e, 0x18, 0x03, 0x00, 0x00};
static const unsigned char patk_owner_call_original[6] = {0xff, 0x90, 0x20, 0x16, 0x00, 0x00};
static const unsigned char patk_rel_add_original[5] = {0xe8, 0xae, 0xfa, 0xdf, 0xff},
                           patk_rel_set_original[5] = {0xe8, 0xbe, 0xf7, 0xdf, 0xff};
static const unsigned char patk_claim_original[6] = {0xff, 0x90, 0x40, 0x1f, 0x00, 0x00};
static const unsigned char patk_claim_pilot_original[10] = {0x48, 0x8b, 0x0f, 0x4c, 0x8b,
                                                            0x89, 0x40, 0x1f, 0x00, 0x00};
/* The sites besides the decision and the two posts: the boost question (a jump to its stub), vfunc126's owner
 * call and the two relation calls of FactionRelationAction (calls of their stubs). Each but the relation
 * calls inside one 16-byte block (CAS); those cross one and are written whole at arm and at stop (crossing
 * 1), before the first tick and after the last. */
static const struct {
    unsigned rva, size, stub;
    unsigned char opcode, crossing;
    const unsigned char *original;
} patk_extra[] = {{PATK_BOOST_SITE, 7u, PATK_BOOST_STUB, 0xe9, 0, patk_boost_original},
                  {PATK_OWNER_CALL, 6u, PATK_OWNER_ANSWER_STUB, 0xe8, 0, patk_owner_call_original},
                  {PATK_REL_ADD_SITE, 5u, PATK_REL_ADD_STUB, 0xe8, 1, patk_rel_add_original},
                  {PATK_REL_SET_SITE, 5u, PATK_REL_SET_STUB, 0xe8, 1, patk_rel_set_original},
                  {PATK_CLAIM_SITE, 6u, PATK_CLAIM_STUB, 0xe8, 1, patk_claim_original},
                  {PATK_CLAIM_PILOT_SITE, 10u, PATK_CLAIM_STUB, 0x49, 0, patk_claim_pilot_original}};
#define PATK_EXTRA (sizeof(patk_extra) / sizeof(*patk_extra))
static const struct {
    unsigned rva, size;
    const char *sha;
} patk_pins_list[] = {
        {PATK_FN, 0x262u, "0bfb19c54e1ced3b5b4bb7ad3de337a7fc8768973700ebeefe816b8734d1a223"},
        {PATK_PLAYER_PATH, 0x159u, "d01378f842e98d830963b5a217c8eb84bd1bb4f8a9eb883c1593779ad868752a"},
        {PATK_POST, 807u, "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"},
        {PATK_OWNER_FN, 0x170u, "f5c7a43bd378fe80652506886775e7ee8b56aee7c80f8079d68561bfa80cc8ae"},
        {PATK_BOOST_FN, PATK_BOOST_FN_SIZE,
         "89817c1d6b49bd47aa6a17962ba4fcb74380ee3b5b02f6858d4b2541c4a2b027"},
        {PATK_REL_FN, PATK_REL_FN_SIZE, "bdf2be81e0d2151fc192d5ac3ef02f00867b9f3a2d3daad9582b0b478e82280c"},
        {PATK_CLAIM_FN, PATK_CLAIM_FN_SIZE,
         "c06426ce3a900f2ece019e8c83e30a47f3bebfd0c605f287b6bb6f0e5d13047f"}};

/* ---- Function types (X4's, tests replace them) ---- */

typedef uint64_t (*patk_rel_add_fn)(void *, void *, float, int);
typedef uint64_t (*patk_rel_set_fn)(void *, void *, float, int, unsigned char);
typedef uint64_t (*patk_claim_fn)(void *, void *, void *);

#endif
