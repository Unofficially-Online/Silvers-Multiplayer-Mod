"""Named on-foot routes for the tests (walk-1, 9 Dec 2026): per interior (a ship macro, or a station's dock), the places a
test names and the routes between them as waypoint lists, each in the frame the game reports for that interior
(gate.pilot_foot_place: the ship's frame through every room of a ship; the station's frame on a station). Doorway
points lie in the middle of the door. The numbers are places our own walks measured (state/elev-4.md, takes b3/b4/d2 on
the Envoy), not game data.

A test writes chain steps with route_steps() / walk_steps(): the ops walk_route / walk_to of
native_gate_ui_replay_core.lua (K.walker: closed loop, every step's place and facing; 'there ...' or, at once,
'walk_failed why=...'). Prove a route before a recording depends on it: action_tests.py run walkcheck --interior NAME
--route-name NAME (one row per leg: steps, stops, taps, recoveries, off-line distance)."""

# interior -> {'frame': 'ship' | 'station', 'spots': {name: (x, z)}, 'routes': {name: [spot or (x, z), ...]}, 'notes': str}
ROUTES = {
    # The Envoy (ship_gen_m_corvette_01_macro): an inclined lift between the middle deck (bottom stop, floor y -2.8) and
    # the upper deck's gallery (top stop). A player sent aboard by "Go to Ship" lands in the bow landing room near
    # (-2.0, 21.4), whose only way out is the cockpit corridor door (1.0, 19.5, passage along z), reached via (0.3, 22.5).
    'ship_gen_m_corvette_01_macro': {
        'frame': 'ship',
        'spots': {
            'landing_exit': (0.3, 22.5),        # in front of the landing room's door
            'cockpit_door': (1.0, 19.8),        # the cockpit corridor door, its middle
            'corridor_top_01': (0.6, 17.9),     # through the diagonal door at (-0.5, 17.0)
            'corridor_n': (-1.3, 16.3),         # the long corridor's centre line x ~ -1.3 (z 16..8)
            'lounge_door': (-1.3, 12.0),        # beside the captain's lounge door (lounge on +x: do not stray in)
            'corridor_s': (-1.3, 8.2),
            'corridor_top_02': (0.4, 6.4),      # through the diagonal door at (-0.5, 7.0)
            'engine_top': (1.1, 4.8),
            'gallery_n': (1.0, 2.0),            # the gallery (walkable x <= 1.26 from z -3.05 to 4.5)
            'gallery_gap': (0.6, -0.6),         # before the railing's opening onto the top stop (z -0.96 .. 0.04)
            'lift_top': (2.5, -0.4),            # on the platform at the top stop (reach it by the gap walk: elev-4 --gap)
        },
        'routes': {
            'landing_to_gallery': ['landing_exit', 'cockpit_door', 'corridor_top_01', 'corridor_n', 'lounge_door',
                                   'corridor_s', 'corridor_top_02', 'engine_top', 'gallery_n', 'gallery_gap'],
        },
        'notes': 'proven by elev-4 b3/b4 on pre4 with the old walker (gallery reached by both players); the platform is '
                 'reached through the 1 m gap in the railing: walk to gallery_gap, face lift_top, walk on',
    },
    # The Eclipse Vanguard (ship_arg_s_heavyfighter_01_a_macro): one small room; the lift platform (Connection07) at
    # (0.0, 4.07) is reached straight from where "Go to Ship" puts a player.
    'ship_arg_s_heavyfighter_01_a_macro': {
        'frame': 'ship',
        'spots': {'lift': (0.0, 4.07)},
        'routes': {'to_lift': ['lift']},
        'notes': 'elev-1..3 rode it docked and in flight',
    },
}


def points(interior, route):
    """The waypoints (x, z) of a named route, or of a list of spot names and (x, z) pairs."""
    spec = ROUTES[interior]
    names = spec['routes'][route] if isinstance(route, str) else route
    out = []
    for p in names:
        out.append(tuple(spec['spots'][p]) if isinstance(p, str) else (float(p[0]), float(p[1])))
    return out


def flat(pts):
    return [v for p in pts for v in p]


def route_steps(name, space, pts, tol=0.4, limit=4800, face=None, pass_=0.7):
    """One chain step: the closed-loop walk through `pts` ((x, z) pairs, SPACE's frame) to the last one within tol, then
    facing `face` ((x, z) or None). Ends 'there ...'; a failure ends the chain at once (why=NAME:error)."""
    fx, fz = face if face else (None, None)
    step = (name, 'until', '^there', 'walk_route', space, flat(pts), tol, limit)
    if face or pass_ != 0.7:
        step += (fx, fz, pass_)
    return [step]


def walk_steps(name, space, x, z, tol=0.4, limit=2400, face=None):
    """One chain step: the closed-loop walk to (x, z) of SPACE's frame, then facing `face`."""
    step = (name, 'until', '^there', 'walk_to', space, x, z, tol, limit)
    if face:
        step += (face[0], face[1])
    return [step]
