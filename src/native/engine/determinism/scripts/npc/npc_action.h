/* NPC action: names each script action's MD cue, and rows of the NPC use-case lifecycle.
 * Every action from the nested action hook passes here. When rows are wanted, an action of the NPC use cases
 * gets a row with its static cue's path, and the speech action marks the row that owns its speech request.
 * Also holds the cue-name layout pins that the script RNG checks.
 * Turn on rows: native_gate_npc_lifecycle or native_gate_npc_diag (diagnostic, off); none in play mode.
 * Limits: UI thread only; NPC_ACTION_LIMIT rows between drains, then counted as dropped.
 * History: docs/native/history/npc_action.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/npc_action_lua.h.
 *   npc_action_observe(...)       npc/nested_action.h: every script action, at the end of the chain
 *   npc_cue_name(exec, out)       npc_rng, npc_trigger, npc_pilot, npc_provenance: an execution's cue path
 *   npc_layout_pinned()           nested_action.h, md/script_rng_hooks.h, npc_provenance.h: before installing
 *   npc_speech_owner              npc/npc_enqueue.h: the action that asked for speech
 *   lua_npc_action, _clear        the NPC_ACTION rows (native_gate_npc_lifecycle drains them) */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_npc_lifecycle   diagnostic: something drains the rows (sets npc_action_rows)
 *   native_gate_npc_diag        diagnostic: the speech observers need the rows (boot option bit 48)
 *   native_gate_play_mode       play sessions: no rows at all */

/* ---- Samples and the speech owner ---- */

#define NPC_ACTION_LIMIT 16384u
#define NPC_NAME_LIMIT 512u
typedef struct {
    nested_action_sample state;
    unsigned named;
    char cue[256];
} npc_action_sample;
typedef struct {
    uintptr_t definition;
    char cue[256];
} npc_name_entry;
static npc_action_sample npc_actions[NPC_ACTION_LIMIT], *npc_current, *npc_speech_owner;
static npc_name_entry npc_names[NPC_NAME_LIMIT];
static unsigned npc_action_count;
static uint64_t npc_action_calls;
/* 1: something drains the rows. Rows nobody drains fill the table and stop the gate. */
static int npc_action_rows;
static int npc_action_wanted(void) {
    return !gate_play_mode && (npc_action_rows || (boot_options & 281474976710656ULL));
}

/* ---- Cue names and layout pins ---- */

#include "determinism/scripts/md/cue_name.h"
static int npc_cue_name_ex(void *exec, char out[256], int npc_only) {
    return npc_cue_name_with(read_local, exec, out, npc_only);
}
static int npc_cue_name(void *exec, char out[256]) {
    return npc_cue_name_ex(exec, out, 1);
}
/* The code that writes a static cue's path fields (md/cue_name.h CUE_PATH_PINS; the hot join's pins too). */
static int cue_path_pinned(void) {
    static const struct {
        unsigned rva, size;
        const char *sha;
    } pins[] = {CUE_PATH_PINS};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(*pins); i++) {
        if (!hash_ok(X4P(pins[i].rva), pins[i].size, pins[i].sha)) {
            return 0;
        }
    }
    return 1;
}
/* The cue-name layout: the path fields, and X4's own name getter with the code it calls (the older proof). */
static int npc_layout_pinned(void) {
    return cue_path_pinned() &&
           hash_ok(X4P(X4_RVA_CUE_GET_NAME), 575,
                   "848956991261f520dc498d466994425ccaee4e413188a70a1244db31b5b7c5bf") &&
           hash_ok(X4P(0x1110bf0), 113, "8c2d5d728f4c7d2d68f2d95b0aa54b2c1f1089f10452cedfa80154256f2f84c1") &&
           hash_ok(X4P(X4_RVA_MD_SCRIPT_FORMAT_MODULE_NAME), 472,
                   "67e8b01827bdcb48266391cab6c13218fd49477c2df46e8c1f0b8eae1dba0046") &&
           hash_ok(X4P(X4_RVA_VALUE_SCRIPT_VALUE_FORMAT_NAME), 523,
                   "96aefc74eb0a44e1e87407d86e80dab0648cf94197f8b06c7e88dd3cf56185d6");
}

/* ---- Lifecycle rows ---- */

static void npc_action_observe(nested_action_fn original, void *node, void *exec, void *frame,
                               uint64_t *rng) {
    if (!npc_action_wanted() || !stats.active || boot_phase != 3 || GetCurrentThreadId() != ui_thread) {
        nested_action_observe(original, node, exec, frame, rng);
        return;
    }
    npc_action_sample *previous_speech_owner = npc_speech_owner, *previous = npc_current;
    npc_speech_owner = NULL; /* A nested foreign action cannot inherit an ancestor's speech ownership. */
    __try {
        char cue[256] = "unreadable";
        int named = npc_cue_name(exec, cue);
        if (named == 2) {
            nested_action_observe(original, node, exec, frame, rng);
            goto done;
        }
        if (npc_action_count == NPC_ACTION_LIMIT) {
            ++npc_action_dropped;
            nested_action_observe(original, node, exec, frame, rng);
            goto done;
        }
        if (!rng) {
            interrupt_fault(IFAULT_NPC_RNG, 0, 0, 0, cue);
            nested_action_observe(original, node, exec, frame, rng);
            goto done;
        }
        npc_action_sample *record = &npc_actions[npc_action_count++];
        memset(record, 0, sizeof(*record));
        nested_action_sample *s = &record->state;
        record->named = (unsigned)named;
        strcpy(record->cue, cue);
        s->tick = stats.issued;
        s->ordinal = ++npc_action_calls;
        s->parent = npc_current ? npc_current->state.ordinal : 0;
        s->depth = npc_current ? npc_current->state.depth + 1 : 1;
        if (interrupt_step_active) {
            s->interrupt = interrupt_step_active->parent;
            s->step = interrupt_step_active->ordinal;
            s->actor = interrupt_step_active->actor;
        }
        if (!named) {
            interrupt_fault(IFAULT_NPC_NAME, s->actor, 0, s->depth, cue);
        } else if (s->depth > 64) {
            interrupt_fault(IFAULT_NPC_DEPTH, s->actor, 0, s->depth, cue);
        } else if (frame != (unsigned char *)exec + X4_OFF_EXEC_STATE_CONTEXT_VALUE) {
            interrupt_fault(IFAULT_NPC_FRAME, s->actor, 0, s->depth, cue);
        } else if (!nested_action_read(node, exec, s)) {
            interrupt_fault(IFAULT_NPC_READ, s->actor, s->pc, s->depth, cue);
        }
        s->before = *rng;
        npc_current = record;
        if (named && s->action == X4_RVA_SPEAK_ACTION_EXECUTE) {
            npc_speech_owner = record;
        }
        nested_action_observe(original, node, exec, frame, rng);
        npc_current = previous;
        npc_speech_owner = previous_speech_owner;
        s->after = *rng;
        uint16_t flags;
        if (!x4_exec_state_read_program_counter_at((unsigned char *)exec, &s->next, 8) ||
            !x4_exec_state_read_flags_at((unsigned char *)exec, &flags, 2)) {
            interrupt_fault(IFAULT_NPC_AFTER, s->actor, s->pc, s->depth, record->cue);
        } else {
            s->flags_after = flags;
        }
    done:;
    } __finally {
        npc_current = previous;
        npc_speech_owner = previous_speech_owner;
        if (AbnormalTermination()) {
            interrupt_fault(IFAULT_NPC_UNWIND, 0, 0, 0, NULL);
        }
    }
}
