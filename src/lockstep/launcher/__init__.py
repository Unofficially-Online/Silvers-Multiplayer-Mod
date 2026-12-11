"""x4ls: start N windowed X4 clients and the lockstep relay on one Windows PC.

Each client runs from its own game view (hard links and junctions into the real
installation, plus a private extensions folder) with its own disposable profile,
so clients can carry different slots and configs. Nothing in the installation or
in a normal profile is changed. See docs/LAUNCHER.md.

Under Wine (a Mac's CrossOver bottle, docs/MAC-CROSSOVER.md) the same launcher runs unchanged but for the few Windows
programs Wine lacks (PowerShell, tasklist, netsh): wineplat.install() puts Windows API versions in their place before
anything runs. On Windows it only asks ntdll whether it is Wine's.
"""
import sys as _sys

if _sys.platform == 'win32':
    from . import wineplat as _wineplat
    if _wineplat.wanted():
        _wineplat.install()
