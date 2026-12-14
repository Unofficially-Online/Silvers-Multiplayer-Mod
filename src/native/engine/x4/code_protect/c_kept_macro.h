/* ---- The macro ---- */

/* Every later VirtualProtect is the wrapper. A test's own hook, a macro defined before the gate's source,
 * stays under it: the calls above reach that hook. */
#undef VirtualProtect
#define VirtualProtect code_protect
