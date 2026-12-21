/* Player model change for GTA VI 01.003.001: the few steps that cannot be plain calls. A second block of code,
   written beside the cave the first time it is needed, so the installed hook is left as it is. Run through the cave
   (base in the first argument). The game's code is execute-only: no constants may be read from this section.
   The ped creation block and appearance request: bizkut/OpenLeonidaLoader LeonidaMenu/src/teleport_model.inc.
   The "can you be this ped" checks and the switch: as in BodySwap (firmanjml/gta6-web-menu). */
#include <stdint.h>
#include "veh_addr.h"
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef struct { u64 lo; u32 hi; } Token;
typedef struct { u64 q[8]; } Blank;                       /* passed by value: the game wants 64 zero bytes */
typedef struct { u64 *args, *ret; u32 nargs, nret; } Ctx;
#define AT(T, a) (*(T *)(a))
#define ARGS(base) (&((volatile Box *)((base) + D_BOX))->ped)

__attribute__((used)) void ped_token(u64 base) {
    volatile PedArgs *a = ARGS(base);
    Token t = ((Token (*)(u64, int))(base + FN_APP_CREATE))(a->hash, 0);
    a->token_lo = t.lo;
    a->token_hi = t.hi;
    if (!(u32)t.lo) return;
    volatile u64 zero[2];
    volatile Blank blank;
    zero[0] = 0; zero[1] = 0;
    for (int i = 0; i < 8; i++) blank.q[i] = 0;
    ((void (*)(volatile u64 *, int, volatile u64 *, Blank))(base + FN_APP_START))(&a->token_lo, 0, zero, *(Blank *)&blank);
}

__attribute__((used)) void ped_make(u64 base) {
    volatile PedArgs *a = ARGS(base);
    u8 p[0x400] __attribute__((aligned(32)));
    for (int i = 0; i < 0x80; i++) ((volatile u64 *)p)[i] = 0;
    a->result = PM_NOT_MADE;
    a->target = 0;
    u64 player = AT(u64, base + D_PLAYER);
    if (!player) return;
    for (int i = 0; i < 6; i++) ((volatile u64 *)(p + 0x10))[i] = AT(u64, player + 0x40 + 8 * i);
    for (int i = 0; i < 3; i++) ((volatile u32 *)(p + 0x40))[i] = a->pos[i];
    AT(volatile u16, p) = 1;
    AT(volatile u32, p + 4) = 7;
    AT(volatile u16, p + 8) = 6;
    AT(volatile u32, p + 0xc) = a->index;
    AT(volatile u64, p + 0x54) = a->token_lo;
    AT(volatile u32, p + 0x5c) = a->token_hi;
    AT(volatile u8, p + 0x64) = 1;
    AT(volatile u8, p + 0x69) = 1;
    AT(volatile u64, p + 0x78) = 0x0dffffffffull;
    AT(volatile u32, p + 0xa4) = 0x10;
    AT(volatile u32, p + 0x10c) = 0x1ffff;
    AT(volatile u64, p + 0x128) = 0xffffffff0001ffffull;
    AT(volatile u32, p + 0x15c) = 0x1ffff;
    AT(volatile u32, p + 0x160) = 0;
    AT(volatile u32, p + 0x164) = 0x1ffff;
    AT(volatile u32, p + 0x168) = 0xffffffffu;
    u64 ped = ((u64 (*)(void *))(base + FN_PED_CREATE))(p);
    if (ped) ((void (*)(u64, int, int))(base + FN_PED_INIT))(ped, 0, 0);
    u64 aux = AT(volatile u64, p + 0x130);
    if (aux) ((void (*)(u64, void *))(base + FN_PED_REQUEST_RELEASE))(aux, p + 0x130);
    u64 counted = AT(volatile u64, p + 0x110);
    if (counted > 0x100000 && counted >> 39 == 0) (*(void (***)(u64))counted)[2](counted);
    if (!ped) return;
    a->target = ped;
    a->result = PM_OK;
}

/* 0 = this ped can be the player; otherwise which part is missing */
static u32 unfit(u64 base, u32 id) {
    typedef u64 (*Comp)(u32);
    u64 c = ((Comp)(base + FN_TYPE_COMP))(id);
    if (!c || !AT(u64, c + 0x18)) return 1;
    c = ((Comp)(base + FN_PLAYER_COMP))(id);
    if (!c || !AT(u64, c + 0x640) || !AT(u64, c + 0x650) || !AT(u64, AT(u64, c + 0x650))) return 2;
    if (!((Comp)(base + FN_TASK_COMP))(id)) return 3;
    if (!((Comp)(base + FN_APPEAR_COMP))(id)) return 4;
    c = ((Comp)(base + FN_VEHICLE_COMP))(id);
    if (!c) return 5;
    return AT(u32, c + 0x984) != 0x1ffff ? 6 : 0;          /* 6: it is in a vehicle */
}

/* switch to the ped at a->target (the caller has checked it is still there); gives back both references */
__attribute__((used)) void ped_become(u64 base) {
    volatile PedArgs *a = ARGS(base);
    u64 target = a->target, player = AT(u64, base + D_PLAYER);
    u64 ref[2], old[2];
    ref[0] = 0; ref[1] = 0; old[0] = 0; old[1] = 0;
    a->result = PM_GONE;
    if (!target || !player) return;
    ((void (*)(u64, u64 *, int))(base + FN_REFERENCE))(target, ref, 2);
    ((void (*)(u64, u64 *, int))(base + FN_REFERENCE))(player, old, 2);
    if (!ref[0] || ((u64 (*)(u64 *))(base + FN_RESOLVE))(ref) != target) return;
    u32 why = unfit(base, AT(u32, target + 0x9c));
    a->result = PM_UNFIT + why;
    if (why) return;
    volatile u64 args[6];
    u64 out = 0;
    args[0] = 0; args[1] = ref[0]; args[2] = ref[1]; args[3] = 0; args[4] = 0; args[5] = 0;
    Ctx call;
    call.args = (u64 *)args; call.ret = &out; call.nargs = 6; call.nret = 1;
    ((void (*)(Ctx *))(base + FN_CHANGE))(&call);
    a->ref[0] = ref[0]; a->ref[1] = ref[1];
    a->old_ref[0] = old[0]; a->old_ref[1] = old[1];
    a->result = AT(u64, base + D_PLAYER) == target ? PM_OK : PM_REFUSED;
}
