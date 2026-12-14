# session: a game from start to end

What a session does as a whole: periodic saves on the same tick boundaries, leaving, SETA for every player, the
userdata table, the boot hold, the world hash and the snapshot fixture, travel snapshots and MD resume draws.

`join/` is the hot join: the join save, its side table and the joiner's catch-up while the others keep playing.

Tests of each folder are in its `tests/`; the script-facing functions (`gate.*`) of its modules in its `lua/`
(a module split into parts keeps them in its parts folder).
