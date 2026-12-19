/* A mission offer's interaction descriptor in test memory, as X4's CreateInteractionDescriptor2 lays it out
 * (x4/md_media/actor.h mdv_offer_parameter reads it): its ID at +8, at +0x10 the text value 'missionoffer
 * interaction' (kind 0x54: a counted string object, its characters behind a pointer at +0x20, its length at
 * +0x30, its room at +0x38), at +0x18 a cue value (kind 0x12) with the offer cue's ID. Used by the tests of
 * presentation/ui/menus/md_media.h and players/missions/ui_missions.h. */
#ifndef X4_MD_MEDIA_TEST_OFFER_H
#define X4_MD_MEDIA_TEST_OFFER_H
typedef struct {
    unsigned char descriptor[0x20], name[0x10], cue[0x10], text[0x40], chars[32];
} mdv_test_offer_t;
/* The offer's interaction `id` naming cue `cue`. */
static void mdv_test_offer(mdv_test_offer_t *o, int id, uint64_t cue) {
    unsigned char *const pn = o->name, *const pc = o->cue, *const pt = o->text, *const pch = o->chars;
    const uint32_t text_kind = 0x54u, cue_kind = 0x12u;
    const uint64_t length = 24u, room = sizeof(o->chars) - 1u;
    memset(o, 0, sizeof(*o));
    memcpy(o->chars, "missionoffer interaction", 24);
    memcpy(o->text + 0x20, &pch, 8);
    memcpy(o->text + 0x30, &length, 8);
    memcpy(o->text + 0x38, &room, 8);
    memcpy(o->name, &text_kind, 4);
    memcpy(o->name + 8, &pt, 8);
    memcpy(o->cue, &cue_kind, 4);
    memcpy(o->cue + 8, &cue, 8);
    memcpy(o->descriptor + 8, &id, 4);
    memcpy(o->descriptor + 0x10, &pn, 8);
    memcpy(o->descriptor + 0x18, &pc, 8);
}
/* Its second value a component's (an actor's, kind 10) when `component`, else the cue's again. */
static void mdv_test_offer_component(mdv_test_offer_t *o, int component) {
    const uint32_t kind = component ? 10u : 0x12u;
    memcpy(o->cue, &kind, 4);
}
/* Its second value's ID. */
static void mdv_test_offer_cue(mdv_test_offer_t *o, uint64_t cue) {
    memcpy(o->cue + 8, &cue, 8);
}
#endif
