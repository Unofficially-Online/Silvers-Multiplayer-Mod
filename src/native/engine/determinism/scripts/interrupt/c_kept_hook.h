/* Interrupt, Rust build: the run-range entry and the event slot's hook are Rust's (x4::return_address_hook!,
 * five arguments and one; they hand the observers X4's return address). Their C names for x4/thunk_emit.h,
 * core/gate.c and the tests. */

uintptr_t x4irq_interrupt_run(void *exec, void *program, uint64_t begin, uint64_t end, unsigned char mode);
#define interrupt_run x4irq_interrupt_run
void x4irq_interrupt_event(void *context);
#define interrupt_event x4irq_interrupt_event
