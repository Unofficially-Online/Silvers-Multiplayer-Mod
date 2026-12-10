/* Periodic save, kept C part (Rust build): what stays C while the core has no such Windows call or X4 call
 * (CORE-REQUESTS.md "session lane, session/periodic_save"): the save folder's volume, X4's compress byte, the
 * engine's checks and X4's save and a job's file work. The generated rust.h
 * includes this file; the parts see the Rust state under its C names. The C module includes the same parts at
 * their old spots. */

#include "session/periodic_save/c_kept_volume.h"
#include "session/periodic_save/c_kept_flag.h"
#include "session/periodic_save/c_kept_engine.h"
#include "session/periodic_save/c_kept_job.h"
