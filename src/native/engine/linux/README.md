# linux: the native Linux gate (frozen)

The native Linux gate (`gate_linux.c` and its `gate_*.h`), built by tools/dev/build_native_gate_linux.py and checked
by tools/dev/check_lockstep_gate_linux.py. Native Linux is written off: Linux players run the Windows build under
Proton. These files are kept as they are and as buildable as they were; they are not extended, and this folder is
exempt from the folder-size rule. It includes shared module headers from the other folders by their paths.
