/* Pilot foot people, part: the module's types and constants (no variable, no function). */

/* ---- The patched test in NPC::Move ---- */

#define PFPPL_TEST 0x6bc494u /* cmp [rcx+0x6ab8],eax; sete al; test al,al; je; the attention test, its jl */
#define PFPPL_TEST_SIZE 0x2eu
#define PFPPL_TEST_SHA "66cf43bd1a4ca94d5e53c851796ffd2b5617c6f8b2038120f450f408023595d7"
#define PFPPL_SITE 0x6bc49au
#define PFPPL_STUB_SIZE 16u

/* Read-only person and room inspection for gate.person_look. */
#define PFPPL_NPC_VTABLE X4_RVA_NPC_VTABLE
#define PFPPL_ID X4_OFF_COMPONENT_RUNTIME_ID
#define PFPPL_PARENT X4_OFF_COMPONENT_PARENT
#define PFPPL_ATTENTION X4_OFF_COMPONENT_ATTENTION
#define PFPPL_FLAGS X4_OFF_ENTITY_FLAGS
#define PFPPL_FLAG_NO_BODY X4_ENTITY_FLAG_NO_TRIGGER
#define PFPPL_ANIM X4_OFF_NPC_ANIMATION_STATE
#define PFPPL_BODY X4_OFF_NPC_PHYSICS_BODY
#define PFPPL_POSITION X4_OFF_PLAYER_CONTROL_POSITION
#define PFPPL_POSITION_NONE X4_RVA_PLAYER_CONTROL_POSITION_NONE
#define PFPPL_DEPTH 32u
