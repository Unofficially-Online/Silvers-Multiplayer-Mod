"""The launcher's and its relay's process priority (Windows).

The relay paces every player's steps, and the launcher that hosts a game watches it (relay notices, hot joins, saves).
Both did their work at normal priority beside two or more X4, builds and other programs on the host's PC; a relay that
waits for a core holds every player's next step. So a launcher that starts a relay raises itself and starts the relay
one class higher: ABOVE_NORMAL_PRIORITY_CLASS.

Why not HIGH_PRIORITY_CLASS: it runs ahead of the system's own normal-priority work (input, audio, the desktop
compositor) and of X4 itself, and a relay with an emulated link polls its socket every millisecond: a fault there would
take the PC from the players. Above normal is enough to run ahead of everything at normal and below (builds, browsers,
background tools) and still yields to the system's high-priority threads. The relay and the launcher use little CPU,
so the X4 beside them lose nothing measurable.

X4LS_RELAY_PRIORITY=normal (or off / 0 / false) keeps the old behaviour: both at the priority they were started with.
Other operating systems: nothing changes (raising a priority there needs rights a player's launcher does not have).
"""
import os
import subprocess

ENV = 'X4LS_RELAY_PRIORITY'
ABOVE_NORMAL_PRIORITY_CLASS = 0x00008000
OFF = ('normal', 'off', '0', 'false', 'no')


def wanted(environ=None):
    """True unless X4LS_RELAY_PRIORITY turns the raise off."""
    value = (os.environ if environ is None else environ).get(ENV, '').strip().lower()
    return value not in OFF


def relay_flags(environ=None, nt=None):
    """Popen creationflags for a relay: above normal on Windows when wanted, else 0."""
    nt = os.name == 'nt' if nt is None else nt
    if not nt or not wanted(environ):
        return 0
    return getattr(subprocess, 'ABOVE_NORMAL_PRIORITY_CLASS', ABOVE_NORMAL_PRIORITY_CLASS)


def raise_own(environ=None, log=None):
    """This process (the launcher) above normal on Windows when wanted. True when raised; never raises an error."""
    if os.name != 'nt' or not wanted(environ):
        return False
    try:
        import ctypes
        kernel = ctypes.windll.kernel32
        raised = bool(kernel.SetPriorityClass(kernel.GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS))
    except (OSError, AttributeError):
        raised = False
    if log and not raised:
        log('launcher: could not raise its priority (it plays on at normal priority)')
    return raised
