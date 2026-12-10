/* Mode tint, types: the X4 code and data it writes and calls, and the count of modes, shared by the C module
 * and its Rust shell (presentation/ui/mode_tint.h).
 * History: docs/native/history/mode_tint.md */

#ifndef LOCKSTEP_MODE_TINT_TYPES_H
#define LOCKSTEP_MODE_TINT_TYPES_H

/* ---- X4 code and data this module needs ---- */

#define MTINT_ACTION 0xc08b80u
#define MTINT_ACTION_SIZE 0x444u
#define MTINT_ACTION_SHA "08168a66b01065031faffa57681e349cda3be67556745167a76160c111dab2d9"
#define MTINT_TRANSFORM 0x1238c20u /* (colour map, &argb): the colour-blind transform, in place */
#define MTINT_TRANSFORM_SIZE 0x2bcu
#define MTINT_TRANSFORM_SHA "5ee8b7809045fce54da6ee3e42ba15e3cb4c13481689ef74609ed67d5b7b9ca2"
#define MTINT_COLOUR 0x6adfb40u /* four floats */
#define MTINT_FREQUENCY 0x6adfb50u /* float */
#define MTINT_END_FREQUENCY 0x6adfb54u /* float */
#define MTINT_AMPLITUDE 0x6adfb58u /* float */
#define MTINT_DURATION 0x6adfb60u /* double, -1 none */
#define MTINT_UI 0x6cf1520u /* +0x3b8 -> -> the HUD's colour object */
#define MTINT_UI_HUD 0x3b8u
#define MTINT_HUD_SET 0x340u
#define MTINT_HUD_RESET 0x348u
#define MTINT_COLOURS 0x6cf1588u /* the colour map */

/* ---- The mode colours ---- */

#define MTINT_MODES 4u /* none, travel, long-range scan, scan */

#endif
