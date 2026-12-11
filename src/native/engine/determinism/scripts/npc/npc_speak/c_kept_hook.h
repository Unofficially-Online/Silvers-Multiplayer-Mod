/* NPC speech, Rust build: the entries of SpeakNextLine and OnSpeakFinished are Rust's
 * (x4::return_address_hook!, one and two arguments; they hand the observers X4's return address). Their C
 * names for x4/thunk_emit.h. */

void x4npcs_npc_speak_run(void *self);
#define npc_speak_run x4npcs_npc_speak_run
void x4npcs_npc_finish_run(void *self, unsigned char interrupted);
#define npc_finish_run x4npcs_npc_finish_run
