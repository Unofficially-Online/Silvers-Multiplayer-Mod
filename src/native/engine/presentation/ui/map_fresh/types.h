/* Map fresh, types: the wants' history, a row's limit and the X4 numbers, shared by the C module and its Rust
 * shell (presentation/ui/map_fresh.h).
 * History: docs/native/history/map_fresh.md */

#ifndef LOCKSTEP_MAP_FRESH_TYPES_H
#define LOCKSTEP_MAP_FRESH_TYPES_H

#define MFRESH_HISTORY 30u /* ticks a place stays wanted after the map's last request */
#define MFRESH_OBJECTS 2048u /* a row's objects at most */
#define MFRESH_CONTROLLER 0x200u
#define MFRESH_BANK 0x38f4ee0u /* the view cache bank the frame thread reads */

#endif
