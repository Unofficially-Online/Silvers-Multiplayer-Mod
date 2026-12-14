# Sound census: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/sound_census.h`
(gate.sound_census, read only and client local). What X4's sound manager keeps, and how the census turns it into an
effective gain per voice.

## The voices (2 Dec 2026)

Built for the audio work for players 2..N: what each client hears at a spot of the render test. The sound manager
(`0x6cf15b8`) keeps every voice (`XSfx::SoundInstance`, vtable `0x2caf988`) in a tree by its sound definition at
`+0x90`: a header with the root at `+8` and the leftmost node at `+0x20`; a node with parent `+0`, left `+8`, right
`+0x10`, the definition at `+0x20` and at `+0x30` a second tree of the same layout whose nodes hold the voice at
`+0x20`. X4's update loop (`0x14f6700`) walks it so.

Per voice, as the update (`0x14f1500` -> `0x14f1120` -> `0x14f1af0` / `0x14f1740`) sets them: `+0x60` 3D,
`+0x64` positional mode (1: OpenAL places it), `+0x70` the filter (`+0x20`: the occlusion low-pass is on), `+0x80`
the emitter (a component's `+0x30`), `+0xe0` the definition (its name a string at `+8`), `+0xe8` flags, `+0x128`
state (7..9 playing), `+0x12c` the start's variation, `+0x130` the distance attenuation, `+0x14c` a fade, `+0x190`
the emitter's volume (its interface slot 5), `+0x194` the OpenAL source. The manager counts the playing 2D and 3D
voices at `+0x138` / `+0x13c`; above 32 / 256, `0x14ea490` frees the weakest. A voice's class volume (`0x14f1af0`)
is the product of three tables (`0x2f4bbc8`, `0x29dfe90`, `0x2f4bba8`, seven floats each) and the master's.

## Where OpenAL places a voice (2 Dec 2026)

A voice of positional mode 1 (the 3D voices of ships, weapons, explosions) is attenuated by OpenAL itself. X4 sets
its AL_POSITION from the listener (`0x14f1740`: the emitter's transform relative to the listener camera) and, at
its start, a distance curve (BE_Setup3D `0x14f4810`: the definition's four points at `+0xe0`, x times the range
`[voice+0xf0]` or `[definition+0xdc]` km; else X4's default gain 1 / 0.2 / 0.05 / 0 at 0 / 0.1 / 0.25 / 1 of the
range). Its gain then leaves the distance out (attenuation -1000). For those the census reads the source's position
(alGetSourcefv, found beside X4's own alGetSourcef import) and gives the effective gain: AL_GAIN times the curve at
that distance. OpenAL is read through X4's own import of alGetSourcef, and alGetError is called after each query so
that X4's next check of its own calls finds no error of ours.

## The answer's entries (2 Dec 2026)

An entry per playing voice, loudest first by effective gain, `;` between entries:
`name:dim:mode:flags:emitter ID:gain:att:vol:var:fade:filter:p:eff`. `gain` is OpenAL's AL_GAIN of the source, what X4 set last. `p` is the distance
of its AL_POSITION from the listener in metres, -1 when unknown. `eff` is the gain with the distance curve for a
voice of mode 1, else the gain, since X4 put the distance in already. The census answers only on the UI thread, the
frame thread where X4's sound update runs too, so it reads what the last update left.
