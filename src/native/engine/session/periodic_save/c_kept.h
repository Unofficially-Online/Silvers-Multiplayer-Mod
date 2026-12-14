/* Periodic save, kept C part (Rust build): what stays C while the core has no such Windows call
 * (CORE-REQUESTS.md "session lane, session/periodic_save"): a job's file work. The generated rust.h includes
 * this file; the part sees the Rust state under its C names. The C module includes it at its old spot. */

#include "session/periodic_save/c_kept_job.h"
