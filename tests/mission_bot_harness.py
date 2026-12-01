"""The mission bot's test world for rules in files of their own (tools/dev/native_gate_bot_<name>.lua): each rule's
tests live in tests/test_mission_bot_<name>.py and import bot() and calls() from here, so rules written at the same
time touch no shared lines. Mocked: the bot runs under LuaJIT with the mocked exports of tests/test_mission_sweep.py's
bot world (the order of the calls and the rows, not the game)."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('mission_sweep_tests_rules', ROOT / 'tests/test_mission_sweep.py')
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)


def bot(extra='', **world):
    """The bot world of test_mission_sweep, with W overrides and extra Lua run before the bot is made."""
    lua, g = base.lua_client()
    text = base.BotTests.WORLD.replace("      B=X4LAN_UI_REPLAY_CORE.mission_bot(tools,10)",
                                         extra + "\n      B=X4LAN_UI_REPLAY_CORE.mission_bot(tools,10)")
    lua.execute(text)
    for key, value in world.items():
        g.W[key] = value
    return lua, g


def calls(g, prefix=''):
    return [c for c in base.values(g.calls) if c.startswith(prefix)]
