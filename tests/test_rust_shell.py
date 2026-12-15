"""tools/dev/rust_shell.py: reading c_api.rs, spelling Rust types in C, placing the switch and the checks (offline)."""
import importlib.util
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('rust_shell', ROOT / 'tools/dev/rust_shell.py')
rust_shell = importlib.util.module_from_spec(spec)
sys.modules['rust_shell'] = rust_shell
spec.loader.exec_module(rust_shell)


class SplitTests(unittest.TestCase):
    def test_blocks_matches_and_comparisons_stay_one_entry(self):
        text = ('fn a(x: u32) -> u32 = { let y = match x { 1 => 2, _ => 3 }; if y > 1 { y } else { 0 } }; '
                'fn b(c: u8) = g(c)')
        parts = rust_shell.split_top(text, ';')
        self.assertEqual(len(parts), 2)
        self.assertTrue(parts[0].endswith('else { 0 } }'))

    def test_generic_commas_do_not_split_parameters(self):
        parts = rust_shell.split_top('f: Option<extern "C" fn(u64, u32) -> u64>, c: u8', ',')
        self.assertEqual(parts, ['f: Option<extern "C" fn(u64, u32) -> u64>', 'c: u8'])

    def test_strings_hold_separators(self):
        self.assertEqual(len(rust_shell.split_top('fn i(s: u8) = "a; b \\" ; c"', ';')), 1)


class EntryTests(unittest.TestCase):
    def api(self):
        return rust_shell.Api('m/x', Path('c_api.rs'))

    def test_function_with_block_body(self):
        api = self.api()
        rust_shell.parse_entry(api, 'functions', 'fn gd_reply(out: *mut c_char, n: usize) -> c_int = { let r = f(out, n); '
                               'r.value() }', 'c_api.rs')
        self.assertEqual(api.functions, [('gd_reply', [('out', '*mut c_char'), ('n', 'usize')], 'c_int')])

    def test_layout_names_a_typedef_or_a_struct_tag(self):
        api = self.api()
        rust_shell.parse_entry(api, 'layouts', 'type hit_staged = Staged { tick: tick, slot: slot }', 'c_api.rs')
        rust_shell.parse_entry(api, 'layouts', 'struct acen_sector = SectorCount { runtime }', 'c_api.rs')
        self.assertEqual(api.layouts[0][:3], ('hit_staged', 'hit_staged', 'Staged'))
        self.assertEqual(api.layouts[1][:3], ('acen_sector', 'struct acen_sector', 'SectorCount'))
        self.assertEqual(api.layouts[1][3], [('runtime', 'runtime')])

    def test_an_opaque_record_is_named_not_mirrored(self):
        api = self.api()
        rust_shell.parse_entry(api, 'opaque', 'type pslot_slot = PslotSlot', 'c_api.rs')
        rust_shell.parse_entry(api, 'opaque', 'struct vpl_block = Block', 'c_api.rs')
        self.assertEqual(api.opaques, [('pslot_slot', 'PslotSlot'), ('struct vpl_block', 'Block')])
        self.assertEqual(api.layouts, [])
        structs = {rust_type: c_name for c_name, rust_type in api.opaques}
        self.assertEqual(rust_shell.declare('*const PslotSlot', 'slot', structs), 'const pslot_slot *slot')
        self.assertEqual(rust_shell.declare('*mut Block', 'b', structs), 'struct vpl_block *b')
        with self.assertRaises(SystemExit):
            rust_shell.parse_entry(api, 'opaque', 'type pslot_slot', 'c_api.rs')



class CDefineTests(unittest.TestCase):
    """slots-34's ask (pilot_death T3): a constant C neighbours read by name stays a C #define once the C is gone."""

    def api(self, folder, files):
        for name, text in files.items():
            (folder / name).write_text(text, encoding='utf-8')
        return rust_shell.Api('m/x', folder / 'c_api.rs')

    def test_the_marker_is_read_and_the_constant_still_compared(self):
        api = rust_shell.Api('m/x', Path('c_api.rs'))
        rust_shell.parse_entry(api, 'constants', '#[c_define] PVEHK_EVENT_ROOM = ROOM', 'c_api.rs')
        rust_shell.parse_entry(api, 'constants', '#[c_define = "(X4_A_B + 2u)"] PDEATH_LAG = LAG', 'c_api.rs')
        rust_shell.parse_entry(api, 'constants', 'ACEN_LEVELS = LEVELS', 'c_api.rs')
        self.assertEqual(api.constants, ['PVEHK_EVENT_ROOM', 'PDEATH_LAG', 'ACEN_LEVELS'])
        self.assertEqual(api.defines, [('PVEHK_EVENT_ROOM', None, 'ROOM'), ('PDEATH_LAG', '(X4_A_B + 2u)', 'LAG')])

    def test_numbers_facts_consts_and_uses(self):
        with tempfile.TemporaryDirectory() as tmp:
            api = self.api(Path(tmp), {
                'types.rs': 'use x4::data::nav_octree_cache::proposed::LOOKUP_ASK_BYTE;\n'
                            'pub const ROOM: u32 = 0x6c;\n/// lag\npub(crate) const LAG: f32 = 1_5.0;\n'
                            'const STEPS: usize = (ROOM as usize) * 2;\nconst BOTH: u32 = ROOM | 1 << 4;\n',
                'c_api.rs': 'x4::c_api! {}\n'})
            value = rust_shell.c_define_value
            self.assertEqual(value(api, 'ROOM'), '0x6cu')
            self.assertEqual(value(api, 'LAG'), '15.0f')
            self.assertEqual(value(api, '1_000u64'), '1000ull')
            self.assertEqual(value(api, '0b101'), '0x5u')
            self.assertEqual(value(api, 'BOTH'), '(0x6cu | 1u << 4u)')
            self.assertEqual(value(api, '!types::ROOM'), '(~ 0x6cu)')
            self.assertEqual(value(api, 'LOOKUP_ASK_BYTE'), 'X4_NAV_OCTREE_CACHE_LOOKUP_ASK_BYTE')
            self.assertEqual(value(api, 'x4::data::nav_octree_cache::proposed::LOOKUP_ASK_BYTE'),
                             'X4_NAV_OCTREE_CACHE_LOOKUP_ASK_BYTE')
            self.assertIsNone(value(api, 'STEPS'))          # a cast: the entry names its C text
            self.assertIsNone(value(api, 'x4::data::no_such::THING'))
            self.assertIsNone(value(api, 'MISSING'))

    def test_integers_keep_the_signedness_and_width_of_their_rust_type(self):
        """main 15:52 (tail-nav-3): NOCT_JOIN_MS = 10000u became 10000: C arithmetic on it turned signed."""
        with tempfile.TemporaryDirectory() as tmp:
            api = self.api(Path(tmp), {
                'types.rs': 'const JOIN_MS: u32 = 10_000;\nconst WIDE: u64 = 0x10 << 40;\nconst SIZE: usize = 64;\n'
                            'const LATE: i64 = -5;\nconst SMALL: i32 = 7;\nconst BYTE: u8 = 0b11;\n'
                            'const HALF: f64 = 0.5;\nconst MIXED: u32 = JOIN_MS + 1;\n',
                'c_api.rs': 'x4::c_api! {}\n'})
            value = rust_shell.c_define_value
            self.assertEqual(value(api, 'JOIN_MS'), '10000u')
            self.assertEqual(value(api, 'WIDE'), '(0x10ull << 40ull)')
            self.assertEqual(value(api, 'SIZE'), '64ull')
            self.assertEqual(value(api, 'LATE'), '(- 5ll)')
            self.assertEqual(value(api, 'SMALL'), '7')
            self.assertEqual(value(api, 'BYTE'), '0x3u')
            self.assertEqual(value(api, 'HALF'), '0.5')
            self.assertEqual(value(api, 'MIXED'), '(10000u + 1u)')
            self.assertEqual(value(api, '7i64'), '7ll')
            self.assertEqual(value(api, '0x7fi32'), '0x7f')

    def test_a_module_path_reads_the_const_of_that_inline_module(self):
        """port-rest-10: family::QUEUE read the module's top QUEUE (2048ull), family::CONVERSATION op's (0x49u)."""
        with tempfile.TemporaryDirectory() as tmp:
            api = self.api(Path(tmp), {
                'types.rs': 'pub const QUEUE: usize = 2048;\npub mod op {\n    pub const TALK: u32 = 0x49;\n}\n'
                            'pub mod family {\n    /// a doc brace { is not code\n'
                            '    pub const QUEUE: u32 = 128;\n    pub const TALK: u32 = 16384;\n}\n',
                'c_api.rs': 'x4::c_api! {}\n'})
            value = rust_shell.c_define_value
            self.assertEqual(value(api, 'family::QUEUE'), '128u')
            self.assertEqual(value(api, 'family::TALK'), '16384u')
            self.assertEqual(value(api, 'op::TALK'), '0x49u')
            self.assertEqual(value(api, 'QUEUE'), '2048ull')
            self.assertIsNone(value(api, 'family::MISSING'))

    def test_the_shell_defines_each_name_once(self):
        with tempfile.TemporaryDirectory() as tmp:
            api = self.api(Path(tmp), {'types.rs': 'pub const ROOM: u32 = 108;\n', 'c_api.rs': ''})
            api.prefix = 'x4x'
            rust_shell.parse_entry(api, 'constants', '#[c_define] PVEHK_EVENT_ROOM = ROOM', 'c_api.rs')
            rust_shell.parse_entry(api, 'constants', '#[c_define = "(1u << 3)"] PX_BIT = BIT', 'c_api.rs')
            with mock.patch.object(rust_shell, 'ROOT', Path(tmp)):
                text = rust_shell.shell(api, {})
            self.assertIn('#ifndef PVEHK_EVENT_ROOM\n#define PVEHK_EVENT_ROOM 108u\n#endif\n', text)
            self.assertIn('#define PX_BIT (1u << 3)\n', text)
            rust_shell.parse_entry(api, 'constants', '#[c_define] PX_CAST = ROOM as u8', 'c_api.rs')
            with mock.patch.object(rust_shell, 'ROOT', Path(tmp)), self.assertRaises(SystemExit):
                rust_shell.shell(api, {})

class GeneratedViewTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.source = self.root / 'c_api.rs'
        root = mock.patch.object(rust_shell, 'ROOT', self.root)
        root.start()
        self.addCleanup(root.stop)

    def parse(self, entries, types=''):
        (self.root / 'types.rs').write_text(types, encoding='utf-8')
        self.source.write_text('x4::c_api! { module "m/views" prefix test;\n' + entries + '\n}', encoding='utf-8')
        return rust_shell.parse_api('m/views', self.source)

    def shell(self, api):
        return rust_shell.shell(api, rust_shell.record_names(api))

    def test_strings_are_compared_by_content_with_no_integer_cast(self):
        api = self.parse(r"""
            constants { #[c_define] SIZE = 4u32; }
            strings {
                #[c_define] NAME = c"two  spaces; { /* literal */ // \"quote\"";
                #[c_define] HASH = hashes::PIN;
                #[c_define = "\"ff00\""] BYTES = table::VALUE;
                CHECK_ONLY = c"";
            }
            layouts { type item = Item { field: field }; }
        """, r"""pub const PIN: &'static core::ffi::CStr = c"0123456789abcdef";""")
        text = self.shell(api)
        self.assertIn(r'#define NAME "two  spaces; { /* literal */ // \"quote\""', text)
        self.assertIn('#define HASH "0123456789abcdef"', text)
        self.assertIn('#define BYTES "ff00"', text)
        self.assertNotIn('#define CHECK_ONLY', text)
        checks = rust_shell.checks([api])
        self.assertIn('test_const_SIZE() != X4_RUST_CONST_BITS(SIZE)', checks)
        for name in ('NAME', 'HASH', 'BYTES', 'CHECK_ONLY'):
            self.assertIn(f'const char *test_string_{name}(void);', checks)
            self.assertIn(f'__builtin_strcmp(test_string_{name}(), {name})', checks)
            self.assertNotIn(f'X4_RUST_CONST_BITS({name})', checks)
        self.assertIn('offsetof(item, field)', checks)

    def test_strings_refuse_unknown_or_nonliteral_text(self):
        for entry in ('#[c_define] NAME = IMPORTED', '#[c_define = "123"] NAME = VALUE',
                      r'#[c_define = "\"a\\0b\""] NAME = VALUE'):
            with self.subTest(entry=entry), self.assertRaisesRegex(SystemExit, 'quoted C string'):
                self.parse('strings { ' + entry + '; }')

    def test_two_slots_share_one_typedef_and_each_keeps_its_own_storage(self):
        api = self.parse("""
            state {
                #[c_typedef = "probe_fn"] original: Option<hooks::Probe> = STATE.a;
                #[c_typedef = "probe_fn"] fake: Option<Probe> = STATE.b;
            }
        """, 'pub type Probe = unsafe extern "C" fn(\n p: *mut c_void, n: u32,\n) -> *const u8;')
        text = self.shell(api)
        self.assertEqual(text.count('typedef const uint8_t *(*probe_fn)(void *, uint32_t);'), 1)
        for name in ('original', 'fake'):
            self.assertIn(f'probe_fn *test_state_{name}(void);', text)
            self.assertIn(f'#define {name} (*test_state_{name}())', text)
            self.assertIn(f'__typeof__({name}), const uint8_t *(*)(void *, uint32_t)',
                          rust_shell.check(api, {}))

    def test_a_hub_slot_names_its_typedef_and_is_declared_with_it(self):
        api = self.parse("""
            hubs {
                #[c_typedef = "clear_fn"] route_clear: Option<Clear> = state::ROUTE_CLEAR;
                plain_ids: [u64; 4] = state::PLAIN_IDS;
            }
        """, 'pub type Clear = extern "C" fn(vector: *mut c_void);')
        text = self.shell(api)
        self.assertEqual(text.count('typedef void (*clear_fn)(void *);'), 1)
        self.assertIn('extern _Alignas(16) clear_fn route_clear;', text)
        self.assertIn('extern _Alignas(16) uint64_t plain_ids[4];', text)
        self.assertLess(text.index('typedef void (*clear_fn)(void *);'), text.index('clear_fn route_clear;'))
        with self.assertRaises(SystemExit):
            self.parse('hubs { #[c_typedef = "clear_fn"] ids: [u64; 4] = state::IDS; }')

    def test_layout_field_names_and_forward_declarations(self):
        api = self.parse("""
            layouts {
                #[c_typedef] type event = Event { type: r#type, name: label, on_done: visit };
                #[c_typedef] type next = Next { tick: tick };
            }
        """, """
            pub const ROOM: usize = 8;
            pub type Visit = extern "C" fn(*mut Next);
            #[repr(C)]
            #[derive(Copy, Clone)]
            pub(crate) struct Event {
                pub r#type: u32, pub(crate) label: [c_char; ROOM], visit: Option<Visit>,
            }
            #[repr(C)]
            struct Next { tick: u64 }
        """)
        text = self.shell(api)
        self.assertLess(text.index('typedef struct next next;'), text.index('struct event {'))
        self.assertIn('struct event {\n    uint32_t type;\n    char name[8ull];\n    void (*on_done)(next *);\n};', text)
        self.assertIn('offsetof(event, on_done)', rust_shell.checks([api]))

    def test_a_split_layout_is_checked_only_when_its_module_builds_from_rust(self):
        api = self.parse("""
            layouts { type split = Split { tick: tick }; type plain = Plain { tick: tick }; }
        """, """
            #[repr(C)]
            struct Split { tick: u64 }
            #[repr(C)]
            struct Plain { tick: u64 }
        """)
        with mock.patch.object(rust_shell, 'C_SPLIT_LAYOUTS', {'split'}):
            text = rust_shell.checks([api])
        start, end = text.index('#ifdef X4MP_RUST_VIEWS\n'), text.index('#endif', text.index('#ifdef X4MP_RUST_VIEWS'))
        self.assertIn('offsetof(split, tick)', text[start:end])
        self.assertIn('sizeof(split)', text[start:end])
        self.assertNotIn('plain', text[start:end])
        self.assertIn('offsetof(plain, tick)', text)

    def test_a_callback_field_takes_its_c_view(self):
        record = """
            type Make = extern "C" fn(Address, *mut Address, u8) -> Address;
            #[repr(C)]
            struct Kit { make: Option<Make>, free: Option<extern "C" fn(*mut u8, usize)>, tag: Address }
        """
        api = self.parse("""
            layouts {
                #[c_typedef] type kit = Kit {
                    make: make as Option<extern "C" fn(Opaque, *mut Opaque, c_uchar) -> Opaque>,
                    free: free as Option<extern "C" fn(Opaque, uintptr_t)>, tag: tag as *const u32
                };
            }
        """, record)
        self.assertIn('struct kit {\n    void *(*make)(void *, void **, unsigned char);\n'
                      '    void (*free)(void *, uintptr_t);\n    const uint32_t *tag;\n};', self.shell(api))
        for fields in ('make: make as Option<extern "C" fn(Opaque, *mut Opaque) -> Opaque>, free: free, tag: tag',
                       'make: make as Option<extern "C" fn(Opaque, *mut Opaque, u32) -> Opaque>, free: free, tag: tag',
                       'make: make as Opaque, free: free, tag: tag',
                       'make: make, free: free, tag: tag as Option<extern "C" fn(Opaque)>'):
            with self.subTest(fields=fields), self.assertRaisesRegex(SystemExit, 'C view'):
                self.shell(self.parse('layouts { #[c_typedef] type kit = Kit { ' + fields + ' }; }', record))

    def test_an_address_field_takes_its_c_view(self):
        record = """
            #[repr(C)]
            struct Set { slot: usize, pose: usize, parent: usize, node: usize, n: u32 }
        """
        api = self.parse("""
            layouts {
                #[c_typedef] type set = Set { slot: slot as *mut uintptr_t, pose: pose as *const c_uchar,
                                              parent: parent as Address, node: node as x4::c::uintptr_t, n: n };
            }
        """, record)
        self.assertIn('struct set {\n    uintptr_t *slot;\n    const unsigned char *pose;\n    unsigned char *parent;\n'
                      '    uintptr_t node;\n    uint32_t n;\n};', self.shell(api))
        self.assertIn('offsetof(set, pose)', rust_shell.checks([api]))
        with self.assertRaises(SystemExit):   # a view only in a record the shell defines
            self.parse('layouts { type set = Set { slot: slot as *mut uintptr_t }; }', record)
        for fields in ('slot: slot, pose: pose, parent: parent, node: node, n: n as *mut u32',
                       'slot: slot as u64, pose: pose, parent: parent, node: node, n: n'):
            with self.subTest(fields=fields), self.assertRaisesRegex(SystemExit, 'C view'):
                self.shell(self.parse('layouts { #[c_typedef] type set = Set { ' + fields + ' }; }', record))

    def test_a_callback_field_names_its_typedef(self):
        record = """
            pub type Make = unsafe extern "C" fn(at: Opaque, size: usize) -> Opaque;
            #[repr(C)]
            struct Calls { make: Option<Make>, drop: Option<extern "C" fn(Opaque)>, plain: Option<Make>, pinned: c_int }
        """
        api = self.parse("""
            state { #[c_typedef = "drop_fn"] spare: Option<extern "C" fn(Opaque)> = STATE.spare; }
            layouts {
                #[c_typedef] type calls = Calls {
                    #[c_typedef = "make_fn"] make: make, #[c_typedef = "drop_fn"] drop: drop, plain: plain, pinned: pinned
                };
            }
        """, record)
        text = self.shell(api)
        self.assertIn('typedef struct calls calls;\ntypedef void (*drop_fn)(void *);\n'
                      'typedef void *(*make_fn)(void *, size_t);\nstruct calls {\n    make_fn make;\n'
                      '    drop_fn drop;\n    void *(*plain)(void *, size_t);\n    int pinned;\n};', text)
        self.assertIn('offsetof(calls, drop)', rust_shell.checks([api]))
        with self.assertRaises(SystemExit):   # only in a record the shell defines
            self.parse('layouts { type calls = Calls { #[c_typedef = "make_fn"] make: make }; }', record)
        for fields in ('make: make, drop: drop, plain: plain, #[c_typedef = "pin_fn"] pinned: pinned',
                       '#[c_typedef = "make_fn"] make: make, #[c_typedef = "make_fn"] drop: drop, plain: plain, '
                       'pinned: pinned'):
            with self.subTest(fields=fields), self.assertRaisesRegex(SystemExit, 'typedef'):
                self.shell(self.parse('layouts { #[c_typedef] type calls = Calls { ' + fields + ' }; }', record))

    def test_unsupported_layouts_and_conflicting_callbacks_fail_closed(self):
        for record in ('struct Row { id: u32 }', '#[repr(C, packed)] struct Row { id: u32 }',
                       '#[repr(C)] struct Row { count: u8, id: u32 }',
                       '#[repr(C)] struct Row { #[cfg(test)] id: u32 }'):
            with self.subTest(record=record), self.assertRaises(SystemExit):
                self.shell(self.parse('layouts { #[c_typedef] type row = Row { id: id }; }', record))
        with self.assertRaisesRegex(SystemExit, 'conflicting typedef'):
            self.shell(self.parse("""
                state {
                    #[c_typedef = "probe_fn"] a: Option<extern "C" fn()> = STATE.a;
                    #[c_typedef = "probe_fn"] b: Option<extern "C" fn(u32)> = STATE.b;
                }
            """))
        with self.assertRaises(SystemExit):
            self.parse('state { #[c_typedef = "probe_fn"] a: u64 = STATE.a; }')


class DeclareTests(unittest.TestCase):
    structs = {'Staged': 'hit_staged', 'SectorCount': 'struct acen_sector'}

    def test_typedef_and_struct_spellings(self):
        self.assertEqual(rust_shell.declare('[Staged; 64]', 'ring', self.structs), 'hit_staged ring[64]')
        self.assertEqual(rust_shell.declare('*mut SectorCount', 'p', self.structs), 'struct acen_sector *p')

    def test_getter_of_an_array(self):
        self.assertEqual(rust_shell.declare('*mut [u64; 12]', 'get(void)', {}), 'uint64_t (*get(void))[12]')

    def test_unsigned_path_word(self):
        self.assertEqual(rust_shell.declare('u128', 'word', {}), 'unsigned __int128 word')

    def test_function_pointer(self):
        self.assertEqual(rust_shell.declare('Option<extern "C" fn(u64, c_int) -> u32>', 'cb', {}),
                         'uint32_t (*cb)(uint64_t, int)')

    def test_const_pointers(self):
        self.assertEqual(rust_shell.declare('*const c_char', 'text', {}), 'const char *text')
        self.assertEqual(rust_shell.declare('&u32', 'v', {}), 'const uint32_t *v')
        self.assertEqual(rust_shell.declare('&mut u32', 'v', {}), 'uint32_t *v')
        self.assertEqual(rust_shell.declare('*const *mut c_void', 'frames', {}), 'void *const *frames')
        self.assertEqual(rust_shell.declare('*mut *const c_char', 'texts', {}), 'const char **texts')
        self.assertEqual(rust_shell.declare('x4::lua::LuaState', 'state', {}), 'lua_State *state')


class WrapTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.engine = Path(self.folder.name)
        self.saved = rust_shell.ENGINE
        rust_shell.ENGINE = self.engine

    def tearDown(self):
        rust_shell.ENGINE = self.saved
        self.folder.cleanup()

    def write(self, path, text):
        path = self.engine / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')
        return path

    def test_checks_follow_the_lua_file_when_there_is_one(self):
        umbrella = self.write('d/m.h', '/* M. */\nstatic int m_value;\n')
        lua = self.write('d/lua/m_lua.h', '/* Lua of m. */\nstatic int lua_m(lua_State *L) { return 0; }\n')
        rust_shell.wrap('d/m')
        include = rust_shell.CHECK_INCLUDE.format(module='d/m')
        umbrella_text, lua_text = umbrella.read_text(encoding='utf-8'), lua.read_text(encoding='utf-8')
        self.assertNotIn(include, umbrella_text)
        self.assertIn(include, lua_text)
        self.assertIn('#else\n#include "d/m/rust.h"\n#endif\n', umbrella_text)
        # the Lua methods come where lua_State is known: in the Lua file's place
        self.assertTrue(lua_text.endswith(include + '#else\n#include "d/m/rust_lua.h"\n#endif\n'))
        self.assertTrue(rust_shell.wrapped('d/m'))
        rust_shell.wrap('d/m')
        self.assertEqual(lua.read_text(encoding='utf-8'), lua_text)  # idempotent

    def test_checks_end_the_umbrella_without_a_lua_file(self):
        umbrella = self.write('d/n.h', '/* N. */\nstatic int n_value;\n')
        rust_shell.wrap('d/n')
        text = umbrella.read_text(encoding='utf-8')
        self.assertIn(rust_shell.CHECK_INCLUDE.format(module='d/n'), text)
        self.assertLess(text.index('rust_check.h'), text.index('#include "d/n/rust.h"'))
        self.assertTrue(rust_shell.wrapped('d/n'))

    def test_the_switch_line_fits_110_columns(self):
        module = 'presentation/ui/menus/player_settings/player_settings_sites_long'
        self.write(module + '.h', '/* L. */\nstatic int l_value;\n')
        rust_shell.wrap(module)
        lines = (self.engine / (module + '.h')).read_text(encoding='utf-8').splitlines()
        self.assertTrue(all(len(line) <= 110 for line in lines), max(lines, key=len))

    def test_an_old_wrap_is_upgraded(self):
        old_include = rust_shell.CHECK_INCLUDE.format(module='d/m')
        self.write('d/m.h', '/* M. */\n#ifndef X4MP_RUST_M\nstatic int m_value;\n' + old_include
                   + '#else\n#include "d/m/rust.h"\n#endif\n')
        lua = self.write('d/lua/m_lua.h', '/* L. */\n#ifndef X4MP_RUST_M\nstatic int lua_m(lua_State *L);\n#endif\n')
        self.assertFalse(rust_shell.wrapped('d/m'))
        rust_shell.wrap('d/m')
        self.assertNotIn(old_include, (self.engine / 'd/m.h').read_text(encoding='utf-8'))
        self.assertIn(old_include, lua.read_text(encoding='utf-8'))
        self.assertIn('#include "d/m/rust_lua.h"', lua.read_text(encoding='utf-8'))
        self.assertTrue(rust_shell.wrapped('d/m'))

    def test_includes_of_other_modules_stay_outside_the_switch(self):
        # pilot_present's form: its own modules come in the middle and use its functions (rust.h gives them).
        body = ('static int p_hold(void) { return 1; }\n\n/* ---- Own modules ---- */\n\n'
                '#include "e/eye.h"\n#include "e/walk.h" /* a walk */\n\n/* ---- Parts ---- */\n\n'
                '#include "d/p/scope.h"\n#include "d/p/status.h"\n')
        umbrella = self.write('d/p.h', '/* P. */\n' + body)
        rust_shell.wrap('d/p')
        text = umbrella.read_text(encoding='utf-8')
        rust = '#else\n#include "d/p/rust.h"\n#endif\n'
        self.assertEqual(text, '/* P. */\n#ifndef X4MP_RUST_P /* ' + rust_shell.UMBRELLA_NOTE + ' */\n'
                         'static int p_hold(void) { return 1; }\n\n/* ---- Own modules ---- */\n' + rust
                         + '#include "e/eye.h"\n#include "e/walk.h" /* a walk */\n#ifndef X4MP_RUST_P\n\n'
                         '/* ---- Parts ---- */\n\n#include "d/p/scope.h"\n#include "d/p/status.h"\n'
                         + rust_shell.CHECK_INCLUDE.format(module='d/p') + '#endif\n')
        self.assertTrue(rust_shell.wrapped('d/p'))
        rust_shell.wrap('d/p')
        self.assertEqual(umbrella.read_text(encoding='utf-8'), text)  # idempotent
        # pilot_native's form: own parts between the other modules' includes are switched to C, except c_kept*/c_shared*
        span = ('/* N. */\nstatic int n_hold;\n#include "e/stock.h"\n#include "d/n/c_kept_forward.h"\n'
                '#include "d/n/dispatch.h"\n#include "d/n/pins.h" /* pins */\n#include "d/n/c_shared_arm.h"\n'
                '#include "e/reload.h"\n#include "d/n/install.h"\n')
        native = self.write('d/n.h', span)
        rust_shell.wrap('d/n')
        own = '#ifndef X4MP_RUST_N /* ' + rust_shell.OWN_PART_NOTE + ' */\n'
        self.assertEqual(native.read_text(encoding='utf-8'),
                         '/* N. */\n#ifndef X4MP_RUST_N /* ' + rust_shell.UMBRELLA_NOTE + ' */\nstatic int n_hold;\n'
                         '#else\n#include "d/n/rust.h"\n#endif\n#include "e/stock.h"\n#include "d/n/c_kept_forward.h"\n'
                         + own + '#include "d/n/dispatch.h"\n#include "d/n/pins.h" /* pins */\n#endif\n'
                         '#include "d/n/c_shared_arm.h"\n#include "e/reload.h"\n#ifndef X4MP_RUST_N\n'
                         '#include "d/n/install.h"\n' + rust_shell.CHECK_INCLUDE.format(module='d/n') + '#endif\n')
        self.assertTrue(rust_shell.wrapped('d/n'))
        before = native.read_text(encoding='utf-8')
        rust_shell.wrap('d/n')
        self.assertEqual(native.read_text(encoding='utf-8'), before)  # idempotent
        # code between the includes of other modules is refused, nothing written
        bad = self.write('d/q.h', '/* Q. */\nstatic int q;\n#include "e/eye.h"\nstatic int r;\n#include "e/walk.h"\n')
        with self.assertRaises(SystemExit):
            rust_shell.wrap('d/q')
        self.assertNotIn('#ifndef', bad.read_text(encoding='utf-8'))

    def test_lua_wrappers_go_to_rust_lua_with_a_lua_file(self):
        self.write('d/m.h', '/* M. */\n')
        self.write('d/lua/m_lua.h', '/* L. */\n')
        api = rust_shell.Api('d/m', ROOT / 'src/native/rust/engine/d/m/c_api.rs')
        api.prefix = 'x4m'
        api.lua = ['lua_m_status']
        self.assertNotIn('lua_State', rust_shell.shell(api, {}))
        self.assertIn('static int lua_m_status(lua_State *L)', rust_shell.shell_lua(api))
        self.write('d/k.h', '/* K. */\n')
        api_k = rust_shell.Api('d/k', ROOT / 'src/native/rust/engine/d/k/c_api.rs')
        api_k.prefix = 'x4k'
        api_k.lua = ['lua_k']
        self.assertIn('static int lua_k(lua_State *L)', rust_shell.shell(api_k, {}))


class SharedPartTests(WrapTests):
    def test_c_shared_part_is_included_by_the_shell(self):
        self.write('d/s.h', '/* S. */\n')
        self.write('d/s/c_shared.h', '/* shared */\nstatic __thread int s_hint;\n')
        api = rust_shell.Api('d/s', ROOT / 'src/native/rust/engine/d/s/c_api.rs')
        api.prefix = 'x4s'
        self.assertIn('#include "d/s/c_shared.h"', rust_shell.shell(api, {}))

    def test_the_shell_guards_itself(self):
        # core R22: core/sha256.h is included twice in the gate unit; its shell must define its wrappers once
        self.write('d/s.h', '/* S. */\n')
        api = rust_shell.Api('d/s', ROOT / 'src/native/rust/engine/d/s/c_api.rs')
        api.prefix = 'x4s'
        text = rust_shell.shell(api, {})
        self.assertIn('\n#ifndef X4_RUST_SHELL_S_H\n#define X4_RUST_SHELL_S_H\n#ifndef X4_RUST_BRIDGE\n',
                      text)
        self.assertTrue(text.endswith('\n#endif /* X4_RUST_SHELL_S_H */\n'))


class SectionTests(WrapTests):
    """B3e: hubs, hook targets, C includes, raw identifiers, volatile, the umbrella in its own folder."""

    def api(self):
        api = rust_shell.Api('d/h', ROOT / 'src/native/rust/engine/d/h/c_api.rs')
        api.prefix = 'x4h'
        return api

    def test_hubs_hooks_and_includes(self):
        self.write('d/h.h', '/* H. */\n')
        api = self.api()
        rust_shell.parse_entry(api, 'hubs', 'actor_ids: [Volatile<u64>; 64] = ACTOR_IDS', 'c_api.rs')
        rust_shell.parse_entry(api, 'functions', '#[hook] fn h_attention(object: Opaque) -> c_int = f(object)',
                               'c_api.rs')
        rust_shell.parse_entry(api, 'functions', 'fn h_arm(on: c_int) -> c_int = arm(on)', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_includes', '"d/h/sites.h"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_includes', '"d/cameras.h"', 'c_api.rs')
        shell = rust_shell.shell(api, {})
        self.assertIn('extern _Alignas(16) volatile uint64_t actor_ids[64];', shell)
        self.assertIn('int x4h_h_attention(void *object);\n#define h_attention x4h_h_attention\n', shell)
        self.assertNotIn('static inline int h_attention', shell)
        self.assertIn('static inline int h_arm(int on) {', shell)
        self.assertTrue(shell.endswith('#include "d/h/sites.h"\n#include "d/cameras.h"\n'
                                       '#endif /* X4_RUST_SHELL_H_H */\n'))
        check = rust_shell.check(api, {})
        self.assertIn('__typeof__(actor_ids), volatile uint64_t[64])', check)
        self.assertIn('_Generic(&(actor_ids), volatile uint64_t (*)[64]: 1, default: 0) == 1', check)
        self.assertIn('__typeof__(h_attention), int (void *object))', check)

    def test_linked_addresses_match_selected_hub_declarations(self):
        api = self.api()
        for entry in ('parked: [usize; 3] = PARKED', 'text: [u8; 33] = TEXT', 'count: u32 = COUNT'):
            rust_shell.parse_entry(api, 'hubs', entry, 'c_api.rs')
        shell = rust_shell.shell(api, {})
        self.assertIn('extern _Alignas(16) size_t parked[3];', shell)
        self.assertIn('extern _Alignas(16) uint8_t text[33];', shell)
        self.assertIn('extern _Alignas(16) uint32_t count;', shell)
        checks = rust_shell.checks([api])
        self.assertIn('volatile uintptr_t linked = address;', checks)
        self.assertIn('x4_rust_check_hub((uintptr_t)&(v), __alignof__(v), #v)', checks)
        self.assertIn('#ifdef X4MP_RUST_H\n    X4_RUST_CHECK_HUB(parked);\n    X4_RUST_CHECK_HUB(text);\n'
                      '    X4_RUST_CHECK_HUB(count);\n#endif', checks)

    def test_return_address_entries_take_up_to_ten_arguments_before_ret(self):
        self.write('d/h.h', '/* H. */\n')
        api = self.api()
        nine = ', '.join(f'a{i}: u64' for i in range(1, 10))
        rust_shell.parse_entry(api, 'functions', f'#[return_address] fn h_fade(x: f64, {nine}, ret: Address) -> Opaque '
                               '= fade(x, ret)', 'c_api.rs')
        shell = rust_shell.shell(api, {})
        c_nine = ', '.join(f'uint64_t a{i}' for i in range(1, 10))
        self.assertIn(f'void *x4h_h_fade(double x, {c_nine});\n#define h_fade x4h_h_fade\n', shell)
        eleven = ', '.join(f'a{i}: u64' for i in range(1, 12))
        with self.assertRaises(SystemExit):
            rust_shell.parse_entry(self.api(), 'functions', f'#[return_address] fn h_far({eleven}, ret: Address) = '
                                   'far(ret)', 'c_api.rs')

    def test_early_defines_go_to_the_early_header_under_the_module_switch(self):
        api = self.api()
        rust_shell.parse_entry(api, 'constants', '#[c_define_early] H_BIT = 4', 'c_api.rs')
        rust_shell.parse_entry(api, 'constants', '#[c_define] H_LATE = 5', 'c_api.rs')
        early = rust_shell.early(api)
        self.assertIn('#define X4_RUST_EARLY_H_H\n#ifdef X4MP_RUST_H\n#ifndef H_BIT\n#define H_BIT 4\n#endif\n#endif\n',
                      early)
        self.assertNotIn('H_LATE', early)
        with self.assertRaises(SystemExit):
            rust_shell.parse_entry(self.api(), 'strings', '#[c_define_early] H_TEXT = c"x"', 'c_api.rs')

    def test_an_early_function_declares_its_wrapper_in_the_early_header(self):
        self.write('d/h.h', '/* H. */\n')
        api = self.api()
        api.structs = {}
        rust_shell.parse_entry(api, 'functions', '#[early] fn h_at(tick: u64, out: *mut u32) -> c_int = at(tick, out)',
                               'c_api.rs')
        rust_shell.parse_entry(api, 'functions', 'fn h_late(on: c_int) = late(on)', 'c_api.rs')
        early = rust_shell.early(api)
        self.assertIn('#ifdef X4MP_RUST_H\nstatic inline int h_at(uint64_t tick, uint32_t *out);\n#endif\n', early)
        self.assertNotIn('h_late', early)
        self.assertNotIn('h_at', api.hooks)
        self.assertIn('static inline int h_at(uint64_t tick, uint32_t *out) {', rust_shell.shell(api, {}))

    def test_a_hook_marker_only_on_functions(self):
        with self.assertRaises(SystemExit):
            rust_shell.parse_entry(self.api(), 'imports', '#[hook] fn x(a: u32) = "x(a)"', 'c_api.rs')

    def test_plain_state_asserts_no_volatile(self):
        api = self.api()
        rust_shell.parse_entry(api, 'state', 'h_count: u32 = STATE.count', 'c_api.rs')
        self.assertIn('_Generic(&(h_count), volatile uint32_t *: 1, default: 0) == 0', rust_shell.check(api, {}))

    def test_plain_pointer_array_asserts_no_volatile(self):
        api = self.api()
        rust_shell.parse_entry(api, 'state', 'h_objects: [*mut c_void; 30] = STATE.objects', 'c_api.rs')
        self.assertIn('_Generic(&(h_objects), void *volatile (*)[30]: 1, default: 0) == 0', rust_shell.check(api, {}))

    def test_a_volatile_inside_a_function_type_is_not_the_variables(self):
        # mission_owners' `void *volatile *(*mpp_faction_cell)(void)`: the variable itself is not volatile.
        api = self.api()
        rust_shell.parse_entry(api, 'state', 'mpp_faction_cell: Option<extern "C" fn() -> *mut Volatile<*mut c_void>>'
                               ' = STATE.faction_cell', 'c_api.rs')
        checks = rust_shell.check(api, {})
        self.assertIn('__typeof__(mpp_faction_cell), void *volatile *(*)(void))', checks)
        self.assertIn('_Generic(&(mpp_faction_cell), void *volatile *(*volatile (*))(void): 1, default: 0) == 0', checks)
        self.assertEqual(rust_shell.top_volatile('[Volatile<u64>; 4]'), (True, '[u64; 4]'))
        self.assertEqual(rust_shell.top_volatile('*mut Volatile<u64>'), (False, '*mut Volatile<u64>'))

    def test_own_imports_of_a_standalone_program(self):
        # test_creation_forward.c brings its own stand-ins: the module's traps go, its wrappers come from rust_imports.h
        api = self.api()
        api.prefix, api.structs = 'mx', {}
        rust_shell.parse_entry(api, 'imports', 'fn begin(n: u32) -> u32 = "spawn_rng_begin(n)"', 'c_api.rs')
        self.assertIn('#if defined(X4_GATE_UNIT) || defined(X4_RUST_OWN_IMPORTS_H)\n'
                      'X4_API uint32_t mx_c_begin(uint32_t n);', rust_shell.imports([api]))
        trap = 'void mx_c_begin(void);\nvoid mx_c_begin(void) {\n    __builtin_trap();\n}\n'
        self.assertEqual(rust_shell.own_imports_guarded(trap, [api]), f'#ifndef X4_RUST_OWN_IMPORTS_H\n{trap}#endif\n')

    def test_standalone_seh_shells(self):
        # core R20: x4::guard's three C shells are real in a program without core/gate.c (no trap, no windows.h)
        text = (ROOT / 'src/native/engine/x4/rust_standalone.h').read_text(encoding='utf-8')
        for name in ('x4c_try', 'x4c_try_finally', 'x4c_try_finally_flow'):
            self.assertIn(name, rust_shell.STANDALONE_BODIES)
            self.assertNotIn(f'void {name}(void) {{\n    __builtin_trap();', text)
        self.assertIn('} __except (x4c_standalone_filter(_exception_info(), (unsigned)_exception_code(), guard)) {',
                      text)
        self.assertIn('cleanup(context, _abnormal_termination() ? 1 : 0);', text)
        self.assertNotIn('EXCEPTION_POINTERS', ''.join(rust_shell.STANDALONE_BODIES.values()))

    def test_standalone_counted_allocations(self):
        # core R23: x4c_virtual_alloc / _free / x4c_malloc / _realloc / _free are plain calls without core/gate.c
        text = (ROOT / 'src/native/engine/x4/rust_standalone.h').read_text(encoding='utf-8')
        for call in ('(VirtualAlloc)(at, size, type, protect);', '(VirtualFree)(at, size, type);', '(malloc)(n);',
                     '(realloc)(p, n);', '(free)(p);'):
            self.assertIn(call, text)
        for name in ('x4c_virtual_alloc', 'x4c_virtual_free', 'x4c_malloc', 'x4c_realloc', 'x4c_free'):
            self.assertNotIn(f'void {name}(void) {{\n    __builtin_trap();', text)

    def test_raw_identifiers_are_c_names(self):
        api = self.api()
        rust_shell.parse_entry(api, 'layouts', 'type gpost_item_t = Item { r#type: class_rva, slot: slot }',
                               'c_api.rs')
        rust_shell.parse_entry(api, 'functions', 'fn h_kind(r#type: u32) -> u32 = kind(r#type)', 'c_api.rs')
        self.assertEqual(api.layouts[0][3], [('type', 'class_rva'), ('slot', 'slot')])
        self.assertEqual(api.functions[0][1], [('type', 'u32')])

    def test_the_umbrella_in_its_own_folder(self):
        inside = self.write('d/v/v.h', '/* V. */\nstatic int v_mode, v_installed;\n')
        self.assertEqual(rust_shell.umbrella('d/v'), inside)
        beside = self.write('d/w.h', '/* W. */\n')
        self.write('d/w/w.h', '/* a part named like the module */\n')
        self.assertEqual(rust_shell.umbrella('d/w'), beside)
        rust_shell.wrap('d/v')
        self.assertIn('#include "d/v/rust.h"', inside.read_text(encoding='utf-8'))


class SpellingTests(unittest.TestCase):
    def test_core_types(self):
        self.assertEqual(rust_shell.declare('x4::c::LargeInteger', 'qpc0', {}), 'LARGE_INTEGER qpc0')
        self.assertEqual(rust_shell.declare('x4::patch::Site', 'call', {}), 'x4_patch_site call')
        self.assertEqual(rust_shell.declare('[Site; VIEW_SITES]', 'loads', {}), 'x4_patch_site loads[VIEW_SITES]')
        self.assertEqual(rust_shell.declare('Option<x4::patch::OwnPage<4096>>', 'page', {}), 'unsigned char *page')
        self.assertEqual(rust_shell.declare('Option<CodePage<256>>', 'mpp_page', {}), 'unsigned char *mpp_page')
        # core R4: a run-time-sized code region, a C-heap block, a run-time table, an export table entry.
        self.assertEqual(rust_shell.declare('Option<x4::patch::CodeRegion>', 'uiguard_region', {}),
                         'unsigned char *uiguard_region')
        self.assertEqual(rust_shell.declare('Option<CBlock<c_char>>', 'key', {}), 'char *key')
        self.assertEqual(rust_shell.declare('Option<x4::crt::CBlock<*mut c_char>>', 'keys', {}), 'char **keys')
        self.assertEqual(rust_shell.declare('Option<RunTable<u64>>', 'items', {}), 'uint64_t *items')
        self.assertEqual(rust_shell.declare('Option<x4::guard::Handler>', 'previous', {}),
                         'LPTOP_LEVEL_EXCEPTION_FILTER previous')
        self.assertEqual(rust_shell.declare('Option<Vectored>', 'vectored', {}), 'void *vectored')
        self.assertEqual(rust_shell.declare('[Option<ExportEntry>; 3]', 'udv_entries', {}),
                         'uint32_t *udv_entries[3]')
        # x4::Needs<N> (core B3i): C's `const x4_function *const name[N]`, its getter a pointer to that array.
        self.assertEqual(rust_shell.declare('x4::Needs<12>', 'view_points_needs', {}),
                         'const x4_function *const view_points_needs[12]')
        self.assertEqual(rust_shell.declare('*mut Needs<12>', 'get(void)', {}), 'const x4_function *const (*get(void))[12]')
        self.assertEqual(rust_shell.type_name('Needs<VIEW_NEEDS>', {}), 'const x4_function *const[VIEW_NEEDS]')

    def test_float_constants_compare_bits(self):
        api = rust_shell.Api('a/b', ROOT / 'src/native/rust/engine/a/b/c_api.rs')
        api.prefix, api.constants = 'x4ab', ['AB_MOUSE']
        text = rust_shell.checks([api])
        self.assertIn('x4ab_const_AB_MOUSE() != X4_RUST_CONST_BITS(AB_MOUSE)', text)
        self.assertIn('_Generic((v), double: x4_rust_const_f64, float: x4_rust_const_f32', text)
        self.assertEqual(rust_shell.declare('Option<Stub<64>>', 'stub', {}), 'unsigned char *stub')
        self.assertEqual(rust_shell.declare('CRITICAL_SECTION', 'lock', {}), 'CRITICAL_SECTION lock')

    def test_volatile(self):
        hook = 'Option<extern "C" fn(u64) -> u64>'
        self.assertEqual(rust_shell.type_name(f'*mut {hook}', {}), 'uint64_t (*(*))(uint64_t)')
        self.assertEqual(rust_shell.type_name(f'*mut Volatile<{hook}>', {}), 'uint64_t (*volatile (*))(uint64_t)')
        self.assertEqual(rust_shell.declare(hook, 'f', {}), 'uint64_t (*f)(uint64_t)')
        self.assertEqual(rust_shell.declare('Volatile<c_long>', 'x', {}), 'volatile long x')
        self.assertEqual(rust_shell.declare('*mut Volatile<[i64; 4]>', 'get(void)', {}),
                         'volatile int64_t (*get(void))[4]')

    def test_volatile_pointers(self):
        # a volatile pointer, an array of them, a pointer to that array (registry's actor_components, void *[30])
        self.assertEqual(rust_shell.declare('Volatile<*mut c_void>', 'p', {}), 'void *volatile p')
        self.assertEqual(rust_shell.declare('[Volatile<*mut c_void>; 30]', 'a', {}), 'void *volatile a[30]')
        self.assertEqual(rust_shell.type_name('*mut [Volatile<*mut c_void>; 30]', {}), 'void *volatile (*)[30]')
        self.assertEqual(rust_shell.type_name('*mut [*mut c_void; 30]', {}), 'void *(*)[30]')


class CheckTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.module = Path(self.folder.name)

    def tearDown(self):
        self.folder.cleanup()

    def api(self, state_rs):
        (self.module / 'state.rs').write_text(state_rs, encoding='utf-8')
        api = rust_shell.Api('d/c', self.module / 'c_api.rs')
        api.structs = {'Marks': 'struct marks'}
        return api

    def problems(self, api):
        saved = rust_shell.ROOT
        rust_shell.ROOT = self.module.parent
        try:
            return rust_shell.problems(api)
        finally:
            rust_shell.ROOT = saved

    def test_state_needs_c_layout_and_16_bytes(self):
        good = self.api('/// State.\n#[repr(C, align(16))]\npub struct State {\n}\n')
        self.assertEqual(self.problems(good), [])
        bad = self.api('/// State.\n#[repr(C)]\npub struct State {\n}\n')
        self.assertEqual(len(self.problems(bad)), 1)

    def test_a_needs_list_is_no_record(self):
        self.assertIsNone(rust_shell.record_type('Needs<12>'))
        self.assertIsNone(rust_shell.record_type('x4::Needs<NEEDED_FUNCTIONS>'))
        self.assertEqual(rust_shell.record_type('[Marks; 8]'), 'Marks')

    def test_c_vars_reach_c_variables_in_place(self):
        api = rust_shell.Api('d/m', Path('c_api.rs'))
        api.prefix = 'x4m'
        rust_shell.parse_entry(api, 'c_vars', 'stats_active: u32 = "stats.active"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', 'depth: c_int = "agent_depth"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', '#[thread] hint: u64 = "actor_all_hint_id"', 'c_api.rs')
        self.assertEqual(api.c_vars, [('stats_active', 'u32', 'stats.active', False),
                                      ('depth', 'c_int', 'agent_depth', False),
                                      ('hint', 'u64', 'actor_all_hint_id', True)])
        with self.assertRaises(SystemExit):
            rust_shell.parse_entry(api, 'c_vars', 'x: u32 = stats.active', 'c_api.rs')
        api.structs = {}
        text = rust_shell.imports([api])
        self.assertIn('X4_API uint32_t *x4m_c_stats_active_at(void) {', text)
        self.assertIn('    uint32_t *typed = 0;\n'
                      '    _Static_assert(__builtin_types_compatible_p(__typeof__(stats.active), __typeof__(*typed)),',
                      text)
        self.assertIn('    return (void *)&(stats.active);', text)
        self.assertIn('X4_API int *x4m_c_depth_at(void);', text)
        self.assertIn('X4_API size_t x4m_c_hint_at(void) {', text)
        self.assertIn('    return (size_t)((unsigned char *)&(actor_all_hint_id) - x4c_tls_block());', text)

    def test_own_thread_locals_are_defined_by_the_shell(self):
        api = rust_shell.Api('d/m', ROOT / 'src/native/rust/engine/d/m/c_api.rs')
        api.prefix = 'x4m'
        api.structs = {}
        rust_shell.parse_entry(api, 'c_vars', '#[thread_own] records: [u64; 19] = "fnot_records"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', '#[thread_own] seq: u32 = "fnot_seq"', 'c_api.rs')
        with self.assertRaises(SystemExit):   # an own thread-local is a plain C name, not an lvalue
            rust_shell.parse_entry(api, 'c_vars', '#[thread_own] x: u32 = "a.b"', 'c_api.rs')
        self.assertEqual(api.c_vars, [('records', '[u64; 19]', 'fnot_records', True), ('seq', 'u32', 'fnot_seq', True)])
        shell = rust_shell.shell(api, {})
        self.assertIn('static _Thread_local uint64_t fnot_records[19];', shell)
        self.assertIn('static _Thread_local uint32_t fnot_seq;', shell)
        text = rust_shell.imports([api])
        self.assertIn('X4_API size_t x4m_c_records_at(void) {', text)
        self.assertIn('    return (size_t)((unsigned char *)&(fnot_records) - x4c_tls_block());', text)

    def test_c_vars_thread_mark_follows_c(self):
        api = rust_shell.Api('d/m', ROOT / 'src/native/rust/engine/d/m/c_api.rs')
        api.prefix = 'x4m'
        api.structs = {}
        rust_shell.parse_entry(api, 'c_vars', 'hint: u64 = "actor_all_hint_id"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', '#[thread] lean: c_int = "lean_mode"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', 'tick: u64 = "stats.issued"', 'c_api.rs')
        rust_shell.parse_entry(api, 'c_vars', '#[thread] depth: c_uint = "actor_all_agent_depth"', 'c_api.rs')
        found = [p for p in rust_shell.problems(api) if 'c_vars' in p]
        self.assertEqual(len(found), 2, found)
        self.assertIn('c_vars hint: C declares it a thread-local: mark it #[thread]', found[0])
        self.assertIn('c_vars lean: C declares it no thread-local: drop #[thread]', found[1])

    def test_records_of_the_state_are_in_layouts(self):
        api = self.api('')
        api.state = [('c_marks', '[Marks; 8]'), ('c_count', 'u32'), ('c_rows', '[Rows; 4]'),
                     ('c_armed', 'Volatile<c_long>'), ('c_bits', '[Volatile<u64>; 4]'), ('c_id', '*const c_void')]
        found = self.problems(api)
        self.assertEqual(len(found), 1)
        self.assertIn('Rows', found[0])


class UsesTests(unittest.TestCase):
    def test_definitions(self):
        text = rust_shell.strip_comments(
            'static int view_mode, view_installed;\n'
            'static unsigned view_count = 0, view_latched = 1;\n'
            'static const char *names[3] = {"a", "b", "c"};\n'
            'typedef struct {\n    int parent;\n    unsigned capacity;\n} item_t;\n'
            'typedef int (*apply_fn)(void *context, int claim);\n'
            'static __attribute__((unused)) item_t item_read(int at) {\n'
            '    static int local_count;\n'
            '    if (x &&\n        other_module_call()) {\n    }\n'
            '    return (item_t){0};\n}\n'
            'static int (*hook)(int);\n'
            '#define ITEM_MAX 4\n')
        names = rust_shell.definitions(text)
        for name in ('view_mode', 'view_installed', 'view_count', 'view_latched', 'names', 'item_t', 'apply_fn',
                     'item_read', 'hook', 'ITEM_MAX'):
            self.assertIn(name, names)
        for name in ('parent', 'capacity', 'claim', '__attribute__', 'other_module_call', 'local_count'):
            self.assertNotIn(name, names)


class GeneratedFilesTests(unittest.TestCase):
    def test_the_ratchets_and_the_formatter_leave_the_shells_to_the_generator(self):
        # rust_shell.py --check compares its files with its output; the native rules count hand-written C only.
        sys.path.insert(0, str(ROOT / 'tools/dev'))
        import native_format
        patterns = native_format.ignore_patterns()
        engine = ROOT / 'src/native/engine'
        for name in ('d/m/rust.h', 'd/m/rust_check.h', 'd/m/rust_lua.h', 'x4/rust_imports.h', 'x4/rust_checks.h',
                     'x4/rust_standalone.h'):
            self.assertTrue(native_format.ignored(engine / name, patterns), name)
        for name in ('x4/rust_bridge.h', 'd/m.h', 'd/m/types.h', 'd/m/c_shared.h', 'd/lua/m_lua.h', 'core/gate.c'):
            self.assertFalse(native_format.ignored(engine / name, patterns), name)


class BuildFlagTests(unittest.TestCase):
    def test_complete_selection_only_for_the_gate_dll(self):
        spec = importlib.util.spec_from_file_location('gate_builder', ROOT / 'tools/dev/build_native_gate.py')
        builder = importlib.util.module_from_spec(spec)
        with mock.patch.object(sys, 'path', sys.path.copy()):
            spec.loader.exec_module(builder)
        self.assertEqual(builder.gate_dll_flags([], []), [])
        with tempfile.TemporaryDirectory() as tmp:
            builder.RUST = Path(tmp)
            (builder.RUST / 'modules.txt').write_text('core/gate c\ndiagnostics/mem_count rust\n')
            for include, exclude, complete in [
                ('', '', False), ('', 'mem_count', False), ('gate', '', True),
                ('gate', 'mem_count', False), ('mem_count,core/gate', 'gate', False),
            ]:
                with self.subTest(include=include, exclude=exclude):
                    args = mock.Mock(rust_modules=include, c_modules=exclude)
                    selection = builder.rust_modules(args)
                    flags = ['-DX4MP_ALL_RUST_DLL'] if complete else []
                    self.assertEqual(builder.gate_dll_flags(*selection), flags)

    def test_shell_check_compiles_to_a_scratch_object(self):
        # zig cc answers -fsyntax-only with FileNotFound and warns about an unused -c: an -O0 object it deletes.
        text = (ROOT / 'tools/dev/build_native_gate.py').read_text(encoding='utf-8')
        self.assertIn("'-DX4MP_RUST_SHELL_CHECK', '-c'", text)
        self.assertIn("rust-shell-check.o", text)
        self.assertNotIn("'-fsyntax-only'", text)


if __name__ == '__main__':
    unittest.main()
