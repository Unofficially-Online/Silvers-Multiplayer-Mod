#!/usr/bin/env python3
"""Arm dry-run: every pin check of the Windows gate against an X4.exe image, offline, in one pass.

The gate refuses a feature at its arming when its pins (hashes, code literals, rel32 targets, table entries) do not
hold on the running build; live, the probe stops at the first refusal. This maps the given X4.exe read-only into
memory at its image layout (the file is only read), points the gate's image (and the modules' own image bases) at
the copy, selects the build the way the gate does at load (x4/builds.h), and calls every pin function of the
gate's modules (static int *pin*(void), and the ones taking the image base) under SEH, printing each result:

    python tools/dev/arm_dryrun.py --zig <zig.exe> --native-image <X4.exe> [--keep]

Exit 1 when any check fails or faults. The program is generated into .local/arm-dryrun/ (never committed). A check
that also needs live state (a pointer X4 sets at run time) can fail here and pass live; such failures are listed
with the file and line of the function so they can be read, not hidden.
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

import native_tree as T

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT / 'src/native/engine'
OUT = ROOT / '.local/arm-dryrun'
SKIP_FILES = {'x4/build_table.h', 'x4/builds.h', 'x4/builds_linux.h'}
FUNC = re.compile(r'^static (?:inline )?int ([a-z0-9_]*pin[a-z0-9_]*)\((void|const unsigned char \*\w+|unsigned char \*\w+|int \w+)\)\s*\{',
                  re.M)
BASES = ('cr_base', 'mdv_base', 'mfs_base', 'pcov_base', 'pnat_base', 'vcam_base')


def checks():
    out, seen = [], set()
    files = [ENGINE / 'core/gate.c'] + [p for p in T.module_headers() if T.relative(p) not in SKIP_FILES]
    for f in files:
        text = f.read_text(encoding='utf-8', errors='replace')
        for m in FUNC.finditer(text):
            name, arg = m.group(1), m.group(2)
            if name.startswith('lua_') or name in seen:
                continue
            seen.add(name)
            out.append((name, 'void' if arg == 'void' else 'int' if arg.startswith('int ') else 'base',
                        f'{T.relative(f)}:{text.count(chr(10), 0, m.start()) + 1}'))
    return out


UNWIND = re.compile(r'^static int ([a-z0-9_]+_unwind)\((?:const )?unsigned char \*\w+\)\s*\{', re.M)


def unwinds():
    """The modules' unwind registrations of their stub pages (each finds the frame of its X4 site in .pdata)."""
    out = []
    for f in [p for p in T.module_headers() if T.relative(p) not in SKIP_FILES]:
        text = f.read_text(encoding='utf-8', errors='replace')
        out += [(m.group(1), f'{T.relative(f)}:{text.count(chr(10), 0, m.start()) + 1}')
                for m in UNWIND.finditer(text)]
    return out


def program(rows, unwind_rows=()):
    gate = (ENGINE / 'core/gate.c').as_posix()
    p = [f'#include "{gate}"', '#include <stdio.h>', '',
         '/* The image at its layout: headers and every section at its virtual address (a private copy of the file). */',
         'static unsigned char *dry_map(const char *path) {',
         '    FILE *f=fopen(path,"rb");if(!f) return NULL;',
         '    fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);',
         '    unsigned char *file=malloc((size_t)n);if(!file || fread(file,1,(size_t)n,f)!=(size_t)n) {fclose(f);return NULL;}',
         '    fclose(f);',
         '    IMAGE_DOS_HEADER *d=(IMAGE_DOS_HEADER*)file;IMAGE_NT_HEADERS64 *h=(IMAGE_NT_HEADERS64*)(file+d->e_lfanew);',
         '    unsigned char *m=VirtualAlloc(NULL,h->OptionalHeader.SizeOfImage,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);',
         '    if(!m) return NULL;',
         '    memcpy(m,file,h->OptionalHeader.SizeOfHeaders);',
         '    IMAGE_SECTION_HEADER *s=IMAGE_FIRST_SECTION(h);',
         '    for(unsigned i=0;i<h->FileHeader.NumberOfSections;i++) {',
         '        size_t raw=s[i].SizeOfRawData<s[i].Misc.VirtualSize?s[i].SizeOfRawData:s[i].Misc.VirtualSize;',
         '        if(raw && s[i].PointerToRawData+raw<=(size_t)n) memcpy(m+s[i].VirtualAddress,file+s[i].PointerToRawData,raw);',
         '    }',
         '    /* the base relocations applied for the copy\'s address, as the loader does (vtables, pointer tables) */',
         '    const IMAGE_DATA_DIRECTORY *rd=&h->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];',
         '    const uint64_t delta=(uint64_t)(uintptr_t)m-h->OptionalHeader.ImageBase;',
         '    for(uint32_t at=rd->VirtualAddress;rd->Size && at+8<=rd->VirtualAddress+rd->Size;) {',
         '        const IMAGE_BASE_RELOCATION *b=(const IMAGE_BASE_RELOCATION*)(m+at);',
         '        if(b->SizeOfBlock<8) break;',
         '        const uint16_t *e=(const uint16_t*)(b+1);',
         '        for(unsigned k=0;k<(b->SizeOfBlock-8)/2;k++)',
         '            if((e[k]>>12)==IMAGE_REL_BASED_DIR64) *(uint64_t*)(m+b->VirtualAddress+(e[k]&0xfff))+=delta;',
         '        at+=b->SizeOfBlock;',
         '    }',
         '    free(file);return m;   /* a private copy: the checks only read it */',
         '}',
         'static int dry_call(int (*fn)(void),int *faulted) {int r=0;*faulted=0;__try {r=fn();} __except(EXCEPTION_EXECUTE_HANDLER) {*faulted=1;}return r;}',
         'static int dry_call_base(int (*fn)(const unsigned char *),int *faulted) {',
         '    int r=0;*faulted=0;__try {r=fn(image);} __except(EXCEPTION_EXECUTE_HANDLER) {*faulted=1;}return r;}',
         '']
    for name, kind, _where in rows:
        if kind == 'base':
            p.append(f'static int dry_{name}(const unsigned char *b) {{return {name}((void*)b);}}')
        elif kind == 'int':   # the whole check (the argument picks whole or part, as at arming)
            p.append(f'static int dry_{name}(void) {{return {name}(1);}}')
    p += ['int main(int argc,char **argv) {', '    setvbuf(stdout,NULL,_IONBF,0);',
          '    if(argc!=2) {fprintf(stderr,"usage: arm_dryrun X4.exe\\n");return 2;}',
          '    image=dry_map(argv[1]);if(!image) {fprintf(stderr,"cannot map %s\\n",argv[1]);return 2;}',
          '    if(!x4_select_file(argv[1])) {printf("BUILD unknown: every pin is checked against 9.00\\n");}',
          '    printf("BUILD %u %s\\n",x4_builds[x4_build].number,x4_builds[x4_build].name);',
          '    ' + ''.join(f'{b}=(void*)image;' for b in BASES),
          '    unsigned ok=0,failed=0,faults=0;int faulted;']
    for name, kind, where in rows:
        call = f'dry_call_base(dry_{name},&faulted)' if kind == 'base' else f'dry_call(dry_{name},&faulted)' if kind == 'int' else             f'dry_call({name},&faulted)'
        p.append(f'    {{int r={call};if(faulted) {{++faults;printf("FAULT {name} {where}\\n");}}'
                 f'else if(r>0) ++ok;else {{++failed;printf("FAIL  {name} {where} (%d) pin_failed_rva=%x\\n",r,(unsigned)pin_failed_rva);}}'
                 f'pin_failed_rva=0;}}')
    # Unwind: a stub page within reach of the image copy (the entries' data sit near their stubs), every registration.
    p += ['    unsigned char *page=NULL;',
          '    for(uintptr_t at=((uintptr_t)image-0x100000)&~(uintptr_t)0xffff;!page && at>(uintptr_t)image-0x40000000;at-=0x10000)',
          '        page=VirtualAlloc((void*)at,0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);']
    for name, where in unwind_rows:
        p.append(f'    {{int r=0;faulted=0;unwind_why="-";memset(page,0xcc,0x10000);__try {{r={name}(page);}} __except(EXCEPTION_EXECUTE_HANDLER) {{faulted=1;}}'
                 f'if(faulted) {{++faults;printf("FAULT {name} {where}\\n");}}else if(r>0) ++ok;'
                 f'else {{++failed;printf("FAIL  {name} {where} (%d) unwind_why=%s\\n",r,unwind_why);}}}}')
    p += ['    printf("checks %u: ok %u, failed %u, faulted %u, unmapped RVAs %llu (first %llx)\\n",ok+failed+faults,ok,failed,faults,',
          '           (unsigned long long)x4_unmapped,(unsigned long long)x4_unmapped_first);',
          '    return failed||faults?1:0;', '}', '']
    return '\n'.join(p)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--zig', required=True)
    ap.add_argument('--native-image', required=True)
    ap.add_argument('--baseline', help='an X4.exe the gate is known to arm on (9.00): only the checks that fail on the '
                                       'image and pass there count')
    a = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    rows = checks()
    src = OUT / 'arm_dryrun.c'
    src.write_text(program(rows, unwinds()), encoding='utf-8')
    exe = OUT / 'arm_dryrun.exe'
    env = dict(os.environ)
    env.setdefault('ZIG_GLOBAL_CACHE_DIR', str(ROOT / '.local/zig-global-cache'))
    env.setdefault('ZIG_LOCAL_CACHE_DIR', str(ROOT / '.local/zig-local-cache'))
    m = ROOT / 'third_party/monocypher-4.0.2'
    cmd = [a.zig, 'cc', '-target', 'x86_64-windows-gnu', '-mcx16', '-std=c11', '-O1', '-fms-extensions', '-ffp-contract=off',
           '-fno-sanitize=undefined', '-w', '-I', str(ENGINE),
           str(ENGINE / 'determinism/float/portable_rotation.c'), str(ROOT / 'src/native/portable_math/portable_math.c'),
           str(ROOT / 'src/native/portable_math/portable_decimal.c'), '-I', str(m / 'src'), '-I', str(m / 'src/optional'),
           str(m / 'src/monocypher.c'), str(m / 'src/optional/monocypher-ed25519.c'), str(src), '-lbcrypt', '-lws2_32',
           '-o', str(exe)]
    print(f'{len(rows)} pin checks; building {exe}', flush=True)
    subprocess.run(cmd, check=True, env=env)
    r = subprocess.run([str(exe), a.native_image], capture_output=True, text=True)
    print(r.stdout, end='')
    if not a.baseline:
        return r.returncode
    # The checks that need X4's live state fail on every image; the build's own refusals are those the baseline passes.
    b = subprocess.run([str(exe), a.baseline], capture_output=True, text=True)
    failing = lambda out: {l.split()[1] for l in out.splitlines() if l.startswith(('FAIL ', 'FAULT '))}
    new, base = failing(r.stdout), failing(b.stdout)
    only = sorted(new - base)
    print(f'baseline {a.baseline}: {len(base)} fail there too (live state); failing only on this image: {len(only)}')
    for name in only:
        print(f'  BUILD-ONLY {name}')
    return 1 if only else 0


if __name__ == '__main__':
    sys.exit(main())
