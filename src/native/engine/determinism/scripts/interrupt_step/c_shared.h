/* Interrupt step, kept C in both builds: the two row pointers the neighbours read and write (interrupt.h sets
 * interrupt_current around X4's run; npc_trigger.h, nested_action.h and npc_action.h reach the step row
 * through interrupt_step_active). The Rust module reaches them through imports. */

static interrupt_sample *interrupt_current;
static interrupt_step_sample *interrupt_step_active;
