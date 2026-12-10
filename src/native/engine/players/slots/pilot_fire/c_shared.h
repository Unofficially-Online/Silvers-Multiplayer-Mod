/* Pilot fire, shared C part (C in both builds: at its place in pilot_fire.h, at the top of the Rust build's
 * rust.h): the frame's game time reader, pilot_native's pnat_time_tls (kept C there); tests replace it, and
 * pilot_aim and pilot_aim_present call it. The Rust module calls it through an import. */

static int (*pfire_now)(double *) = pnat_time_tls; /* the frame's game time, as the FFI readers pass it */
