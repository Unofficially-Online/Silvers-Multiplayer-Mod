# X4 Online

Unofficial co-op multiplayer for **X4: Foundations** (Windows, Steam).

Every player runs the whole X4 universe on their own PC. Only player inputs travel over the network, and every
client checks every game step against the others, so the games stay identical. You fly your own ship, take your
own missions and story, and meet the other players anywhere in the universe.

> This is an unofficial fan project. It is not affiliated with, endorsed, or supported by Egosoft. Use at your own
> risk. X4: Foundations and the X-Universe are trademarks of Egosoft.

## Playing

1. Download the latest installer from [Releases](../../releases) and run it. It is unsigned, so Windows SmartScreen
   may warn: choose **More info → Run anyway**. No administrator rights are needed.
2. Start **X4 Online** from the desktop or Start menu, or start X4 from Steam as usual and open **Multiplayer** in
   the main menu.
3. One player hosts, the others join with a join code.

**Everyone must use the same release of X4 Online and the same X4 build.** Supported: X4 9.00 and the Steam update
of 2 December 2026. The mod checks the exact `X4.exe` and refuses anything else. You need the DLCs the host's game
uses.

Your normal X4 saves and settings are not touched: multiplayer games run in their own profiles.

### Known limits

- Arriving in big asteroid fields can still cause a short pause.
- Big battles run slower than real time on slower PCs; the game runs at the speed of the slowest player.
- Joining a game that is already running works but can still go out of sync; joining before the host starts is
  safest.
- Some content X4 only creates around its first player (some station crowds, encounters) is not yet there for
  the other players.

### Logs

Nothing is sent by itself unless you turn on **Send logs automatically** on the Multiplayer page (off by default
since 0.26.5.1, also after an update): then after each game a release sends that game's text logs to the developers
to help fix bugs (no saves, personal data removed). **Send report** sends them by hand, at once, with a code you can
quote: please use it after a desync. Details: [problem reports](docs/NETPLAY.md#problem-reports-1-dec).

## How it works

A small native library (the "gate") is loaded into X4 at runtime. It makes the simulation deterministic: a fixed
step, keyed random numbers, fixed ordering of engine work. Before each step it asks a relay for permission. The
relay releases step *t* only when every client has reported step *t − 1* with the same state digest, so any
difference is caught on the step it happens. Player input sampled at step *t* is applied on every client a few
steps later, and menu actions (orders, docking, trading and so on) travel as inputs too.

The gate patches only the running game's memory, never files on disk, and only for the exact X4 builds it knows.
More: [architecture](docs/ARCHITECTURE.md), [players](docs/PLAYERS.md), [netplay](docs/NETPLAY.md),
[X4 builds](docs/X4-BUILDS.md).

## Developers

Windows, Python 3.12, Zig 0.15.2, and a Steam copy of X4.

```
python tools/dev/bootstrap.py                    # .venv with the LuaJIT test runtime
.venv\Scripts\python tools/dev/check.py          # Python and Lua tests
python tools/dev/build_native_gate.py --zig <zig> --test --native-image <X4.exe>
python tools/x4ls.py doctor                      # checks the installation, X4.exe and Steam
python tools/x4ls.py snapshot --out .local/snapshots/start.xml.gz
python tools/x4ls.py session --clients 2 --overlay <built overlay> --snapshot <save>
```

`x4ls` starts every client windowed, each with its own game view and disposable profile. See the
[launcher guide](docs/LAUNCHER.md).

| Path | Contents |
|---|---|
| `src/native/engine/` | The gate (`lockstep_gate.c` and headers) and its C tests |
| `src/native/portable_math/` | Bit-exact math used by the gate |
| `src/lockstep/launcher/` | `x4ls`: sessions, snapshots, game views, profiles, netplay |
| `src/lockstep/base/` | Files every client extension carries |
| `tools/dev/` | In-game probe (Lua), MD fixtures, overlay builders, relay, desync tools, test scenarios |
| `tests/` | Python and LuaJIT tests (the in-game Lua runs under LuaJIT with a mocked engine) |
| `docs/` | Design notes and guides |
| `reports/` | Older test evidence |

## License

Free for noncommercial use under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). See
[licensing](LICENSING.md) and [notices](NOTICE.txt). This is source-available software with a noncommercial
restriction, not an OSI open-source project. The repository contains no Egosoft game files; you need your own copy
of X4.
