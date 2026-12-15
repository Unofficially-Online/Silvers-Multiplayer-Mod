/* Step watch part, kept C: the Windows functions the watch calls through pointers (resolved at arming; tests
 * set their own), the arming that resolves them and starts the watch's thread, and the buffers of the other
 * kept parts (the module table, a stack's context and frames, the system call's buffer). Included by
 * diagnostics/watches/step_watch.h and (Rust build) its c_kept.h. */

/* The module table (the watch thread, at arming and at each gate start). */
static swatch_module swatch_modules[SWATCH_MODULES];
static unsigned swatch_module_count;
/* One stack being taken (the watch thread). */
static CONTEXT swatch_context; /* 16-byte aligned by its type */
static uintptr_t swatch_pcs[SWATCH_DEPTH];
static swatch_memory_fn swatch_memory;
static swatch_query_fn swatch_query;
static swatch_system_fn swatch_system;
/* SystemProcessInformation's buffer: VirtualAlloc, no heap lock; grown when Windows asks for more. */
static unsigned char *swatch_sysbuf;
static ULONG swatch_sysbuf_size;
/* gate.step_watch(ms): process-wide, binds to no thread (armed by the probe at load, like the crash note).
 * Again with another threshold (a reloaded UI): the new threshold. Tests take thresholds from
 * SWATCH_PERIOD_MS. */
static int swatch_arm(unsigned threshold_ms) {
    if (threshold_ms < SWATCH_PERIOD_MS || threshold_ms > 600000u) {
        return 0;
    }
    swatch_threshold_ms = threshold_ms;
    if (swatch_armed) {
        return 1;
    }
    if (!gate_pin_module()) {
        swatch_stage = "pin";
        return 0;
    }
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    swatch_memory = (swatch_memory_fn)(void *)GetProcAddress(kernel, "K32GetProcessMemoryInfo");
    swatch_query = (swatch_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                           "NtQueryInformationThread");
    swatch_system = (swatch_system_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                             "NtQuerySystemInformation");
    swatch_stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    swatch_handle = swatch_stop_event ? CreateThread(NULL, 0, swatch_main, NULL, 0, NULL) : NULL;
    if (!swatch_handle) {
        if (swatch_stop_event) {
            CloseHandle(swatch_stop_event);
        }
        swatch_stop_event = NULL;
        swatch_stage = "thread";
        return 0;
    }
    SetThreadPriority(swatch_handle, THREAD_PRIORITY_ABOVE_NORMAL);
    swatch_armed = 1;
    swatch_stage = "watching";
    return 1;
}
