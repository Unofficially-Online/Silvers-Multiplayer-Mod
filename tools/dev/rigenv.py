"""The environment of every launcher a test rig starts: no automatic problem report (X4MP_AUTO_REPORTS=0).

From 0.27.0 the players' launcher sends a report after every game by itself. A test game is no player's game: its
report must never reach the players' lobby server (its report index, its disk). The launcher of a development
checkout sends nothing by itself already (lockstep.launcher.netplay.installed_launcher); a rig that runs a release
kit's own launcher looks like a player's, so the rig says it: quiet() before it starts one. A caller that set the
variable keeps its value (1: a rig that tests reporting, against a test master only)."""
import os

VARIABLE = 'X4MP_AUTO_REPORTS'   # lockstep.launcher.netplay.AUTO_REPORTS_VARIABLE


def quiet(env=None):
    """env (os.environ itself when None: every child started after inherits it) with X4MP_AUTO_REPORTS: its own value,
    else this process's (the caller's choice), else 0; returns it."""
    target = os.environ if env is None else env
    target.setdefault(VARIABLE, os.environ.get(VARIABLE, '0'))
    return target
