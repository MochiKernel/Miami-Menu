#!/usr/bin/env python3
"""veh_addr.h (addresses), veh_cave.h and ped_bin.h (code + expected game bytes) for 01.003.001.
usage: gen_veh.py <decrypted 01.003.001 eboot.bin>"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from elf import Elf
if len(sys.argv) != 2:
    sys.exit('usage: gen_veh.py <decrypted 01.003.001 eboot.bin>')
EBOOT = os.path.abspath(sys.argv[1]); os.chdir(HERE)
LLVM = os.environ.get('LLVM', '/opt/homebrew/opt/llvm@18/bin')
CAVE, CAVE_END = 0x8eca400, 0x8ecb000          # the BodySwap slot: the two cannot be loaded together
HOOK = 0x6b98eb0                               # PLAYER_PED_ID handler (script thread, runs all the time)
TEXT_END = 0x8ec92cc
FUNCS = dict(FN_LOCK=0x1040, FN_UNLOCK=0xff0,
             FN_SPAWN=0x52565b0,               # the game's cheat spawn: (model hash)
             FN_REQUEST=0x1e9b2e0,             # stream request: (&req, &model, ctx, 0, 9, 1, 0, aux)
             FN_READY_A=0x613c50, FN_READY_B=0x625110, FN_RELEASE=0x1c70fa0,
             FN_PHYSICS=0x1183190, FN_PHYSICS_SYNC=0x118ef30,
             # giving a weapon (found with find.py, each confirmed through its callers; ADD through the vtable)
             FN_WG_COMPONENT=0x1a43bc0, FN_WG_LOOKUP=0x422700, FN_WG_READY=0x1f9a420, FN_WG_ALLOC=0x207f4e0,
             FN_WG_ADD=0x2e07f20, FN_WG_SUBMIT=0x1d4e7b0, FN_WG_RESOLVE=0x2dbccf0,
             FN_REFERENCE=0x740400,            # (entity, &ref[2], 2): a script reference for an entity (as in BodySwap)
             FN_WANTED_SET=0x528e540,          # (player, level, 1, 1, 1)
             # the two calls DELETE_ENTITY makes for a vehicle, without its "script owns it" test (read in this build)
             FN_VEH_CLEANUP=0x2c746c0, FN_DELETE_LATER=0x2707b70,      # (vehicle)
             # player model (OpenLeonidaLoader's calls, mapped by signature and compared body by body)
             FN_APP_CREATE=0x3042620, FN_APP_START=0x1e9ac40, FN_APP_RELEASE=0x2c3cbc0, FN_PED_CREATE=0x5289fe0,
             FN_PED_INIT=0x89e4f0, FN_PED_REQUEST_RELEASE=0x1772d40,
             FN_TYPE_COMP=0x13740, FN_PLAYER_COMP=0x10520, FN_TASK_COMP=0x64cbd0, FN_APPEAR_COMP=0x5b6f0,
             FN_VEHICLE_COMP=0x10480, FN_RESOLVE=0x5c6ca0, FN_CHANGE=0x6b99480,
             NT_APP_READY=0x6acff50,
             FN_PED_REMOVE=0x1201ed0,   # what DELETE_PED calls after its "script owns it" test (read in this build)
             # script natives, each found by the hash it carries: (ctx)
             NT_PLAYER_PED_ID=0x6b98eb0, NT_SET_COORDS=0x6a96a20, NT_GET_VEHICLE=0x6a10cc0, NT_INVINCIBLE=0x6a85440,
             NT_FIX_VEHICLE=0x6cb0e90, NT_SET_VELOCITY=0x6a82dd0, NT_COLLISION=0x6bec880, NT_GROUND=0x6c8f880,
             NT_FREEZE=0x6a937f0, NT_ENGINE=0x6cb6720,
             NT_EXPLODE=0x6a763a0)
DATA = dict(D_PLAYER=0xdbf8000, D_VPOOL=0xe6b5c30, D_PPOOL=0xdc092b0, D_CAM_FWD=0xd7427c0, D_LOCK=0xe5d3610, D_PAD=0xdf7fcb0 + 0x30,
            D_WAYPOINT=0xaeec338, D_STREAM_CTX=0xcb801f0, D_ARCHETYPES=0xe47df00, D_LAST_VEHICLE=0xa6affcc,
            D_WG_MANAGER=0xdbf7ff8, D_WG_SERVICES=0xdc092c0, D_WG_TABLE=0xc2823f8, D_WG_COUNT=0xc282400,
            D_WG_ADD_VTABLE=0xa28bb70, D_WG_FAIL=0xd6b1ca0,
            D_BOX=0xe6e1e00)                   # page tail after bss, below vi-lite's area (0xe6e2000)
with open('veh_addr.h', 'w') as f:
    f.write('/* made by gen_veh.py */\n#include <stdint.h>\n')
    f.write(f'#define CAVE_RVA {CAVE:#x}\n#define HOOK_RVA {HOOK:#x}\n#define CAVE_STR "{CAVE:#x}"\n#define HOOK_BACK_STR "{HOOK + 6:#x}"\n')
    f.write(f'#define TEXT_END {TEXT_END:#x}u\n#define VT_SET_MATRIX 0x178\n')
    for k, v in {**FUNCS, **DATA}.items():
        f.write(f'#define {k} {v:#x}u\n')
    f.write('''#define BOX_MAGIC 0x56454831u
#define WG_DEFAULT 0x066532DDu
enum { WG_ACCEPTED = 1, WG_CHANGED_PLAYER, WG_BAD_PED, WG_NO_INVENTORY, WG_INVALID_INVENTORY, WG_NOT_READY,
       WG_UNKNOWN_ITEM, WG_REJECTED, WG_WRONG_ACTION };
#define MAX_CALLS 3
#define CALL_A0_PREV 1u        /* a[0] = what the previous call returned */
#define CALL_SKIP_NULL 2u      /* leave this call out when a[0] is 0 */
#define CALL_IF_CAR 4u         /* only if the car is still there: *a[5] has the a[6] bits and its handle is a[7] */
typedef struct { uint64_t fn, a[8], flags, ret; } Call;
/* the player model steps (ped_code.c) */
enum { PM_OK = 1, PM_NOT_MADE, PM_GONE, PM_REFUSED, PM_UNFIT };          /* PM_UNFIT + which part, last */
typedef struct { uint64_t hash, token_lo; uint32_t token_hi, index, pos[3], result; uint64_t target, ref[2], old_ref[2]; } PedArgs;
/* shared between the payload (writes a list of calls, then go = 1) and the cave (runs it on the script thread) */
typedef struct {
    uint32_t magic, go, done, busy, ncalls, lock, seen, pad;
    Call call[MAX_CALLS];
    uint64_t req, model; uint8_t aux[16]; uint64_t hash;      /* the model request lives here until released */
    float matrix[16];
    PedArgs ped;
} Box;
_Static_assert(sizeof(Box) <= 0x200, "the box must end before vi-lite's data");
''')
cc = [f'{LLVM}/clang', '-target', 'x86_64-unknown-linux-gnu', '-O2', '-Wall', '-Wextra', '-ffreestanding', '-fPIE',
      '-fno-stack-protector', '-fno-builtin', '-fno-jump-tables', '-fno-asynchronous-unwind-tables', '-mno-red-zone',
      '-fno-vectorize', '-fno-slp-vectorize', '-fcf-protection=none', '-I.', '-c', 'veh_cave.c', '-o', 'veh_cave.o']
subprocess.run(cc, check=True)
lld = next(p for p in (f'{LLVM}/ld.lld', '/opt/homebrew/opt/lld@18/bin/ld.lld', '/opt/homebrew/bin/ld.lld') if os.path.exists(p))
subprocess.run([lld, '-T', 'veh.ld', '-e', 'cave_entry', 'veh_cave.o', '-o', 'veh_cave.elf'], check=True)
subprocess.run([f'{LLVM}/llvm-objcopy', '-O', 'binary', '-j', '.text', 'veh_cave.elf', 'veh_cave.bin'], check=True)
sizes = subprocess.run([f'{LLVM}/llvm-size', '-A', 'veh_cave.elf'], check=True, capture_output=True, text=True).stdout
for sec in ('.data', '.rodata', '.bss'):
    assert not any(l.split()[:1] == [sec] and int(l.split()[1]) for l in sizes.splitlines()), 'cave has ' + sec
code = open('veh_cave.bin', 'rb').read()
nm = subprocess.run([f'{LLVM}/llvm-nm', 'veh_cave.elf'], check=True, capture_output=True, text=True).stdout
at = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
weapon_off = at['weapon_give'] - at['cave_entry']
assert 0 < weapon_off < len(code)
open('veh_addr.h', 'a').write(f'#define CAVE_WEAPON_OFF {weapon_off:#x}u\n')
assert len(code) <= CAVE_END - CAVE, len(code)
game = Elf(EBOOT)
# the second block: the model change, placed after the cave inside the same free slot
PED_AT = 0x600
assert len(code) <= PED_AT
subprocess.run([f'{LLVM}/clang'] + cc[1:-3] + ['ped_code.c', '-o', 'ped_code.o'], check=True)
subprocess.run([lld, '-T', 'veh.ld', '-e', 'ped_token', 'ped_code.o', '-o', 'ped_code.elf'], check=True)
subprocess.run([f'{LLVM}/llvm-objcopy', '-O', 'binary', '-j', '.text', 'ped_code.elf', 'ped_code.bin'], check=True)
sizes = subprocess.run([f'{LLVM}/llvm-size', '-A', 'ped_code.elf'], check=True, capture_output=True, text=True).stdout
for sec in ('.data', '.rodata', '.bss'):
    assert not any(l.split()[:1] == [sec] and int(l.split()[1]) for l in sizes.splitlines()), 'ped code has ' + sec
ped = open('ped_code.bin', 'rb').read()
assert PED_AT + len(ped) <= CAVE_END - CAVE, len(ped)
nm = subprocess.run([f'{LLVM}/llvm-nm', 'ped_code.elf'], check=True, capture_output=True, text=True).stdout
offs = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
with open('ped_bin.h', 'w') as f:
    f.write('/* made by gen_veh.py */\n')
    f.write(f'#define PED_AT {PED_AT:#x}u\nstatic const unsigned char PED_CODE[{len(ped)}] = {{' + ','.join(f'0x{x:02x}' for x in ped) + '};\n')
    for n in ('ped_token', 'ped_make', 'ped_become'):
        f.write(f'#define OFF_{n.upper()} {offs[n]:#x}u\n')
for o in ('ped_code.o', 'ped_code.elf', 'ped_code.bin'):
    os.remove(o)
print('ped code', len(ped), 'bytes')
assert game.rd(HOOK, 6) == bytes.fromhex('554889e54157'), 'hook site'
def arr(b): return '{' + ','.join(f'0x{x:02x}' for x in b) + '}'
with open('veh_cave.h', 'w') as f:
    f.write('/* made by gen_veh.py */\n')
    f.write(f'static const unsigned char CAVE_CODE[{len(code)}] = {arr(code)};\n')
    f.write('static const struct { const char *name; uint32_t rva; unsigned char b[16]; } SIGS[] = {\n')
    for k, v in FUNCS.items():
        if k == 'NT_PLAYER_PED_ID': continue     # the hooked one: checked on its own
        f.write(f'    {{"{k}", {v:#x}, {arr(game.rd(v, 16))}}},\n')
    f.write('};\n')
for o in ('veh_cave.o', 'veh_cave.elf', 'veh_cave.bin'):
    os.remove(o)
print('cave', len(code), 'bytes')
