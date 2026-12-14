# Cue identity: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/md/cue_identity.h`. Newest last.

## 2026-10-30: split out for the Linux gate
The MD cue naming moved into its own file when the Linux gate's MD cue delay port needed the same keys.

## 2026-11-01: names from the cue's own fields, for every module
Before, a cue was named through a name map built at load; a cue the map did not find kept a native draw. Now the
name is read from the static cue's own fields up to its root (`cue_name.h`), with the guarded copy rather than one
system call per read, so every MD module's cues are named. A path the fields refuse is counted (cue_refused=) and
the cue stays unnamed: its draw stays native, as before for a cue the map did not find.

## The name table
Names are cached per (static cue, MD script). The same static cue address under another MD script means the
definition was replaced (a script reloaded): the slot is renamed rather than trusted.

## 2026-12-02: both X4 builds
The MD::Cue vtable address is mapped to the hotfix build through the build table, like every other pinned address.
