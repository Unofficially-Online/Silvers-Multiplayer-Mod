"""The keys that open the chat for this player (13 Dec, the owner: "some people already have / bound for in game controls
and can't use chat").

By default three keys open the chat: 'slash' and 'backslash', which in a game are the keys that TYPE '/' and '\\' on
the player's own keyboard layout, with the Shift or AltGr they need there (18 Dec, the owner: "people can't open the
chat with / or \\"; tools/dev/native_gate_chat.lua M.KEY_CHARS, the gate's gate.ui_char_key; an older gate: the US
keys by scan code, 0x35 and 0x2b), and F11 (the same place on every keyboard). X4 9.00's default input maps (every
profile, pads and sticks included) bind every F key, Insert/Home/End/Page keys, the grave key and the whole numpad, and
none of KEY_ORDER's punctuation keys; F11 only to INPUT_ACTION_DEBUG_F11, a debug action that does nothing in a
released game (DEBUG_ACTION: not counted as bound). A key is named as X4's input map names it (INPUT_KEYCODE_<NAME>, lower case: a scan code, the same
physical key on any layout); the chat shows the layout's own label (tools/dev/native_gate_chat.lua M.key_name).

Which keys, the first that has some:
1. the keys given on the command line (x4ls lobby --chat-key KEY[,KEY]);
2. the keys the player set on the Multiplayer page (CHATKEY|<text>; kept in the install's .local/player.json beside
   the name, playername.player_file);
3. the keys a /chatkey in a game kept in the multiplayer profile (X4LAN_CHAT_SAVED.keys in uidata.xml);
4. DEFAULT_KEYS.

The automatic switch: the chat reads its keys without taking them from X4 (the gate's gate.ui_key), so a chat key the
player's own controls bind would ALSO run X4's action. At the start the session profile's inputmap.xml (the player's own
controls as the own-settings import copied them in: ownsettings.py; X4's active map, inputmap_<n>.xml are saved
profiles) is read: a chat key bound there (alone or with Shift; the chat ignores presses with Ctrl or Alt) is left out,
and when none is left the first free key of KEY_ORDER is taken. The chat then says it once at the start: "Your controls
use / for <action>: the chat opens with <key> for you." Without such a binding nothing is said. Read only: the files are
opened for reading.
"""
import html
import json
import re
from pathlib import Path
from xml.etree import ElementTree

DEFAULT_KEYS = ('slash', 'backslash', 'f11')
# X4's debug actions (INPUT_ACTION_DEBUG_F11 in every default map): nothing in a released game, never a reason to switch
DEBUG_ACTION = 'INPUT_ACTION_DEBUG_'
KEY_ORDER = ('slash', 'backslash', 'rbracket', 'lbracket', 'semicolon', 'apostrophe', 'equals', 'minus')
# The names the chat knows (native_gate_chat.lua M.KEY_NAMES): X4's keycode names in lower case
NAMED = frozenset({'slash', 'backslash', 'rbracket', 'lbracket', 'semicolon', 'apostrophe', 'equals', 'minus', 'grave',
                   'oem_102', 'comma', 'period', 'insert', 'home', 'end', 'prior', 'next', 'pause', 'scroll',
                   *(f'f{n}' for n in range(1, 13)), *(f'numpad{n}' for n in range(10))})
# A US label of a punctuation key -> its name (a typed '/' or '\\' is the key by its scan code)
US_LABELS = {'/': 'slash', '\\': 'backslash', ']': 'rbracket', '[': 'lbracket', ';': 'semicolon', "'": 'apostrophe',
             '=': 'equals', '-': 'minus', '`': 'grave', ',': 'comma', '.': 'period'}
TAKEN = frozenset({'return', 'escape', 'lcontrol', 'rcontrol', 'lmenu', 'rmenu', 'lshift', 'rshift', 'tab', 'space'})
SOURCES = ('given', 'page', 'chat', 'default')
INPUTMAP = 'inputmap.xml'
MAX_BYTES = 4 << 20


def clean_key(text):
    """One key as the chat takes it: a name of NAMED, a letter or digit (upper case), else ''."""
    text = str(text or '').strip()
    if len(text) == 1:
        if text in US_LABELS:
            return US_LABELS[text]
        return text.upper() if text.isascii() and text.isalnum() else ''
    name = text.lower()
    name = name[len('input_keycode_'):] if name.startswith('input_keycode_') else name
    return name if name in NAMED and name not in TAKEN else ''


def parse_keys(text):
    """'/ \\', '/,F7', ['slash', 'f7'] -> ('slash', 'f7'): the keys known, in order, each once; () for none."""
    parts = text if isinstance(text, (list, tuple)) else re.split(r'[\s,]+', str(text or '').strip())
    out = []
    for part in parts:
        key = clean_key(part)
        if key and key not in out:
            out.append(key)
    return tuple(out)


def x4_code(key):
    """The plain X4 keycode name of a chat key ('slash' -> 'SLASH', 'G' -> 'G')."""
    return key.upper()


def bound_keys(profile_dir):
    """{X4 keycode name: X4 action id} of the keyboard keys the profile's inputmap.xml binds alone or with Shift ({} with
    no file or one that does not parse: X4's defaults then, which bind no chat key of KEY_ORDER)."""
    path = Path(profile_dir) / INPUTMAP
    try:
        if path.stat().st_size > MAX_BYTES:
            return {}
        root = ElementTree.fromstring(path.read_bytes())
    except (OSError, ElementTree.ParseError):
        return {}
    bound = {}
    for element in root.iter():
        attrs = element.attrib
        if attrs.get('source') != 'INPUT_SOURCE_KEYBOARD' or attrs.get('removed') == 'true':
            continue
        if (attrs.get('id') or '').startswith(DEBUG_ACTION):
            continue   # a debug action does nothing in a released game
        code = attrs.get('code', '')
        if not code.startswith('INPUT_KEYCODE_'):
            continue
        code = code[len('INPUT_KEYCODE_'):]
        if code.endswith('_CONTROL') or code.endswith('_ALT'):
            continue   # the chat ignores a press with Ctrl or Alt held
        code = code[:-len('_SHIFT')] if code.endswith('_SHIFT') else code
        bound.setdefault(code, attrs.get('id') or element.tag)
    return bound


def switch(keys, bound):
    """(keys, switched): keys without the ones bound (switched: [{key, action}] of those); none left: the first free key
    of KEY_ORDER (all of them bound: the keys as they were, nothing better exists)."""
    switched = [{'key': key, 'action': bound[x4_code(key)]} for key in keys if x4_code(key) in bound]
    if not switched:
        return tuple(keys), []
    left = tuple(key for key in keys if x4_code(key) not in bound)
    if not left:
        free = [key for key in KEY_ORDER if x4_code(key) not in bound]
        if not free:
            return tuple(keys), []
        left = (free[0],)
    return left, switched


def page_keys(path=None):
    """The keys the player set on the page (player.json 'chat_keys'), or ()."""
    from . import playername
    try:
        data = json.loads(Path(path or playername.player_file()).read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return ()
    return parse_keys(data.get('chat_keys') or '') if isinstance(data, dict) else ()


def set_page_keys(text, path=None):
    """Keep the page's keys (none: back to the default). Returns the keys kept."""
    from . import playername
    path = Path(path or playername.player_file())
    keys = parse_keys(text)
    try:
        data = json.loads(path.read_text(encoding='utf-8'))
        data = data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        data = {}
    if keys:
        data['chat_keys'] = ' '.join(keys)
    else:
        data.pop('chat_keys', None)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_name(path.name + '.tmp')
    temp.write_text(json.dumps(data, indent=1), encoding='utf-8')
    temp.replace(path)
    return keys


def profile_keys(profile_dir):
    """The keys a /chatkey kept in this X4 profile (uidata.xml X4LAN_CHAT_SAVED.keys), or ()."""
    try:
        text = (Path(profile_dir) / 'uidata.xml').read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ()
    found = re.search(r'X4LAN_CHAT_SAVED\s*=\s*\{([^\n]*)', html.unescape(text))
    if not found:
        return ()
    from .savedgames import LUA_STRING, lua_unescape
    keys = re.search(r'\[\s*"keys"\s*\]\s*=\s*' + LUA_STRING, found.group(1))
    return parse_keys(lua_unescape(keys.group(1))) if keys else ()


def resolve(given='', profile_dir=None, path=None):
    """(keys, source, switched) of this player: the first source with keys (SOURCES), then the automatic switch against
    the profile's own controls."""
    keys, source = (), 'default'
    for name, read in (('given', lambda: parse_keys(given)), ('page', lambda: page_keys(path)),
                       ('chat', lambda: profile_keys(profile_dir) if profile_dir else ())):
        keys = read()
        if keys:
            source = name
            break
    if not keys:
        keys = DEFAULT_KEYS
    keys, switched = switch(keys, bound_keys(profile_dir) if profile_dir else {})
    return keys, source, switched


def config_lines(keys, switched, source='given'):
    """The session config's lines (native_gate_chat_keys, native_gate_chat_switched); none for the default unswitched
    (the chat's own default, or a /chatkey of the profile it reads itself)."""
    def lua(text):
        return "'" + str(text).replace('\\', '\\\\').replace("'", "\\'") + "'"
    if source == 'default' and not switched:
        return ''
    text = 'X4LAN_CONFIG.native_gate_chat_keys = {' + ', '.join(lua(k) for k in keys) + '}\n'
    if switched:
        text += ('X4LAN_CONFIG.native_gate_chat_switched = {'
                 + ', '.join(f"{{key = {lua(s['key'])}, action = {lua(s['action'])}}}" for s in switched) + '}\n')
    return text


def session_lines(given='', profile_dir=None, path=None, log=None):
    """config_lines of this player (resolve); the launcher's log says a switch."""
    keys, source, switched = resolve(given, profile_dir, path)
    if switched and log:
        log('lobby: chat keys ' + ' '.join(keys) + ' (' + ', '.join(f"{s['key']} is bound to {s['action']}" for s in switched)
            + f'; {source})')
    return config_lines(keys, switched, source)


PAGE_WORDS = {'given': 'given at the start', 'page': 'your own', 'chat': 'chosen with /chatkey', 'default': 'the default'}


def page_view(given='', profile_dir=None, path=None):
    """The state's chat_keys for the page's "Chat key" row: {keys (X4's key names), source, from (the words beside
    it; a switch says which key the player's controls bind)}."""
    keys, source, switched = resolve(given, profile_dir, path)
    words = PAGE_WORDS.get(source, '')
    if switched:
        words += '; your controls use ' + ', '.join(s['key'] for s in switched)
    return {'keys': ' '.join(keys), 'source': source, 'from': words}
