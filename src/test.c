/* Runs the built cave bytes and the real spawn sequence on the Mac against a fake game:
   clang -arch x86_64 -Wall -o test_veh test_veh.c && ./test_veh */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "veh_addr.h"
#include "veh_cave.h"
#include "cars.h"

static uint8_t *base;
static uint64_t base_addr;
static int paused;
static void (*ped_id)(uint64_t);
static void frame(void) { static uint64_t ret[4]; static struct { uint64_t a, r; uint32_t n, m; } c; c.r = (uint64_t)ret; ped_id((uint64_t)&c); }   /* one script-thread tick */
static int gm_rd(uint64_t a, void *o, size_t n) { memcpy(o, (void *)a, n); return 0; }
static int gm_wr(uint64_t a, const void *i, size_t n) { memcpy((void *)a, i, n); return 0; }
static void gm_sleep(unsigned ms) { (void)ms; if (!paused) frame(); }
#include "veh_logic.h"
#define SPOT_FILE "test_spot.txt"
#include "sandbox_logic.h"
#include "web.h"

/* ------------------------------------------------------------ fake game */
#define HANDLE 0x60003u
#define ALIGNED() assert(((uintptr_t)__builtin_frame_address(0) & 15) == 0)
static uint8_t player[0x200], cars[8][0x200];
static uint32_t car_ctl[8];
static struct { uint8_t *objects; uint32_t stride, cap; uint8_t pad[16]; uint32_t *controls; uint32_t mask; } pool = { cars[0], 0x200, 8, {0}, car_ctl, 1 };
static int locks, unlocks, requests, releases, spawns, matrices, syncs, polls, never_ready, no_record, wrong_id, no_physics;
static uint32_t want_model;

static Box *box(void) { return (Box *)(base + D_BOX); }
static void f_lock(uint64_t l) { assert(l == base_addr + D_LOCK); locks++; }
static void f_unlock(uint64_t l) { assert(l == base_addr + D_LOCK); unlocks++; }
static uint64_t f_request(uint16_t *req, uint64_t *model, uint64_t ctx, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint8_t *aux) {
    ALIGNED();
    assert(req == (uint16_t *)&box()->req && model == &box()->model && aux == box()->aux);   /* 7th and 8th go on the stack */
    assert(ctx == base_addr + D_STREAM_CTX && a3 == 0 && a4 == 9 && a5 == 1 && a6 == 0 && *model == want_model);
    *req = 0x55; polls = 0; requests++;
    return 0;
}
static uint64_t f_ready_a(uint16_t *req) { assert(*req == 0x55); return 0xab00 | (!never_ready && ++polls >= 3); }
static uint64_t f_ready_b(uint16_t *req) { assert(*req == 0x55); return 1; }
static void f_release(uint16_t *req) { assert(*req); *req = 0; releases++; }
static void put_pos(uint8_t *e, float x, float y, float z) {
    int sx = (int)(x / 32.0f), sy = (int)(y / 32.0f);
    int16_t s[2] = { (int16_t)sx, (int16_t)sy };
    float p[3] = { x - 32.0f * sx, y - 32.0f * sy, z };
    memcpy(e + 0x70, p, 12); memcpy(e + 0x7c, s, 4);
}
static void f_spawn(uint64_t hash) {
    ALIGNED();
    assert(*(uint16_t *)&box()->req == 0x55 && hash);          /* the model is still held */
    spawns++;
    if (no_record) return;
    uint8_t *c = cars[3];
    memset(c, 0, 0x200);
    uint64_t vt = base_addr + 0xa000000;
    uint32_t id = wrong_id ? HANDLE + 1 : HANDLE;
    memcpy(c, &vt, 8); memcpy(c + 0x9c, &id, 4); c[0x30] = 2;
    float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    memcpy(c + 0x40, m, 64);
    put_pos(c, 1, 2, 30);
    *(uint32_t *)(base + D_LAST_VEHICLE) = HANDLE;
}
static void f_set_matrix(uint8_t *veh, float *m, uint64_t a2, uint64_t a3, uint64_t a4) {
    assert(veh == cars[3] && m == box()->matrix && a2 == 1 && a3 == 1 && a4 == 0 && locks == unlocks + 1);
    assert(m[0] == 1 && m[5] == 1 && m[10] == 1);              /* rotation kept from the car */
    memcpy(veh + 0x40, m, 64);
    memcpy(veh + 0x70, m + 12, 12); memcpy(veh + 0x7c, m + 15, 4);
    matrices++;
}
static uint64_t f_physics(uint64_t handle) { assert(handle == HANDLE); return no_physics ? 0 : 0x1234; }
static void f_sync(uint64_t p) { assert(p == 0x1234); syncs++; }
/* ---------- script natives: each takes a context */
typedef struct { uint64_t *args, *ret; uint32_t nargs, nret; } Ctx;
#define PED_REF 0x1111u
#define VEH_REF 0x2222u
static int in_car, collisions, probes, ground_after = 3, god_ped = -1, god_car = -1, fixes, wanted_calls, set_positions;
static float last_pos[3], last_vel[3];
static float want_x = 500, want_y = -700, first_top;
static void ref_is(Ctx *c, uint64_t r) { assert(c->args[0] == r && c->args[1] == r + 1); }
static void f_player_ped_id(Ctx *c) { c->ret[0] = PED_REF; c->ret[1] = PED_REF + 1; }
static void f_get_vehicle(Ctx *c) { assert(c->nargs == 3 && c->nret == 2 && !c->args[2]);
    if (c->args[0] == 0x4444 || c->args[0] == 0x5555) { c->ret[0] = c->args[0] == 0x5555; c->ret[1] = 0; return; }
    ref_is(c, PED_REF);
    c->ret[0] = in_car ? VEH_REF : 0; c->ret[1] = in_car ? VEH_REF + 1 : 0; }
static void unpack(uint64_t a, float *f) { memcpy(f, &a, 8); }
static float low(uint64_t a) { float f; memcpy(&f, &a, 4); return f; }
static float fall_at;                               /* or drops only when lifted exactly here */
static int fall, moves;                     /* moves: the teleport really moves the player; fall: and it drops */
static float faced;
static void f_set_coords(Ctx *c) {
    faced = low(c->args[4]);
    assert(c->nargs == 8 && (low(c->args[4]) == 1.0e9f || (c->args[0] == PED_REF && low(c->args[4]) >= 0 && low(c->args[4]) < 360)) && !c->args[5] && !c->args[6] && !c->args[7]);
    ref_is(c, c->args[0] == 0x4444 ? 0x4444 : c->args[0] == 0x6666 ? 0x6666 : in_car ? VEH_REF : PED_REF);
    unpack(c->args[2], last_pos); last_pos[2] = low(c->args[3]); set_positions++;
    if (moves) put_pos(player, last_pos[0], last_pos[1], last_pos[2] - ((fall || last_pos[2] == fall_at) && last_pos[2] > 30 ? 10 : 0));
}
static void f_collision(Ctx *c) { float p[2]; unpack(c->args[0], p); assert(c->nargs == 4 && p[0] == want_x && p[1] == want_y); collisions++; }
static void f_ground(Ctx *c) {
    float p[2]; unpack(c->args[0], p);
    assert(c->nargs == 4 && c->nret == 1 && p[0] == want_x && p[1] == want_y && c->args[2] == 1);
    if (!probes) first_top = low(c->args[1]);
    assert(c->args[3] >= base_addr + D_BOX && c->args[3] + 4 <= base_addr + D_BOX + sizeof(Box));
    if (++probes < ground_after) { c->ret[0] = 0; return; }
    float g = 21.5f; memcpy((void *)c->args[3], &g, 4); c->ret[0] = 1;
}
static int safe_ref;                                /* the character left behind, made invincible */
static void f_invincible(Ctx *c) { assert(c->nargs == 3); if (c->args[0] == 0x6666) { safe_ref = (int)c->args[2]; return; } if (c->args[0] == PED_REF) { ref_is(c, PED_REF); god_ped = (int)c->args[2]; }
    else { ref_is(c, VEH_REF); god_car = (int)c->args[2]; } }
static void f_fix(Ctx *c) { assert(c->nargs == 2); ref_is(c, VEH_REF); fixes++; }
static int velocities;
static uint64_t want_ref = VEH_REF;
static uint8_t peds[8][0x200];                      /* 5 = you, 6 and 7 = people the model change makes */
static uint32_t ped_ctl[8];
static void place_ped(float z) { put_pos(peds[0], -40, 35, z); }
static struct { uint8_t *objects; uint32_t stride, cap; uint8_t pad[16]; uint32_t *controls; uint32_t mask; } ped_pool = { peds[0], 0x200, 5, {0}, ped_ctl, 1 };
static void f_reference(uint8_t *e, uint64_t *ref, uint64_t kind) {
    if (e == peds[5] || e == peds[6] || e == peds[7]) { assert(kind == 2); ref[0] = 0x6666 + (uint64_t)(e - peds[5]) / 0x200 * 0x111; ref[1] = ref[0] + 1; return; }
    assert(kind == 2 && (e == cars[5] || e == peds[0] || e == peds[1]));
    uint64_t r = e == cars[5] ? 0x3333 : e == peds[0] ? 0x4444 : 0x5555;     /* peds[1] sits in a car */
    ref[0] = r; ref[1] = r + 1; }
static int hangs;                                   /* the NPC goes up and stays there */
static void place_ped(float z);
static void f_velocity(Ctx *c) { assert(c->nargs == 4); ref_is(c, want_ref); velocities++; unpack(c->args[2], last_vel); last_vel[2] = low(c->args[3]);
    if (hangs && c->args[0] == 0x4444 && last_vel[2] > 0) place_ped(40); }
static int freezes, frozen;
static int pinned;
static int waiting;                                 /* your character, held where you left them */
static void f_freeze(Ctx *c) { assert(c->nargs == 3); if (c->args[0] == PED_REF) { pinned = (int)c->args[2]; return; }
    if (c->args[0] == 0x6666) { waiting = (int)c->args[2]; return; }
    if (c->args[0] == 0x4444) { assert(!c->args[2]); return; }
    ref_is(c, 0x3333); freezes++; frozen = (int)c->args[2]; }
static int engine_on = 1;
static void f_engine(Ctx *c) { assert(c->nargs == 5 && c->args[3] == 1); ref_is(c, 0x3333); engine_on = (int)c->args[2]; }
static int blasts, wakes;
static void f_explode(Ctx *c) { if (c->args[6] == 0 && c->args[7] == 1) { assert(c->args[0] == PED_REF); wakes++; return; }   /* the silent one */
    assert(c->nargs == 9 && c->args[0] == PED_REF && c->args[4] == 4 && low(c->args[3]) == 12); blasts++; }
static int cleaned, removed_cars; static uint8_t *last_removed;
static void f_cleanup(uint8_t *veh) { assert(locks == unlocks + 1); last_removed = veh; cleaned++; }
static void f_delete(uint8_t *veh) { assert(locks == unlocks + 1 && veh == last_removed); removed_cars++; }
static void f_wanted(uint8_t *p, uint64_t level, uint64_t a, uint64_t b, uint64_t c) {
    assert(p == player && level == 0 && a == 1 && b == 1 && c == 1 && locks == unlocks + 1); wanted_calls++; }

/* ---------- the inventory functions a weapon grant goes through */
static uint8_t comp[0x40], inv[0x20], view[0x80], spec_obj[0x40], ops[NWEAPONS][48], gtable[NWEAPONS * 24];
static uint64_t op_ptrs[NWEAPONS];
static int ready = 1, added, submitted, given = -1;
static void *f_component(uint32_t id) { assert(id == 0x60001); return comp; }
static void *f_lookup(uint64_t manager, uint32_t id) { assert(manager == 0xfeed && id == 77 && locks == unlocks + 1); return inv; }
static uint8_t f_ready(uint64_t services) { assert(services == base_addr + D_WG_SERVICES); return (uint8_t)ready; }
static void *f_resolve(uint8_t *op) {
    int k = (int)((op - ops[0]) / 48); assert(k >= 0 && k < (int)NWEAPONS);
    memcpy(spec_obj + 0x1c, &WEAPONS[k].spec, 4); given = k; return spec_obj;
}
static uint64_t f_alloc(uint8_t *i, uint8_t z, uint32_t def, uint32_t w) { assert(i == inv && !z && def == WG_DEFAULT && !w); return 0xabc123; }
static void f_add(uint64_t op, uint64_t who_, uint64_t z, uint64_t *state, uint64_t tr, uint8_t z2, uint32_t def) {
    assert(op == (uint64_t)ops[given] && who_ == (uint64_t)player && !z && state[0] == 0 && tr == 0xabc123 && !z2 && def == WG_DEFAULT); added++;
}
static void f_submit(uint32_t *out, uint8_t *i, uint64_t *tr) { assert(i == inv && *tr == 0xabc123); *out = 5; submitted++; }

static void weapon_world(void) {
    uint64_t v;
    v = (uint64_t)player | 1; memcpy(comp + 8, &v, 8);
    v = (uint64_t)inv; memcpy(comp + 0x18, &v, 8);
    uint32_t iid = 77; memcpy(inv + 8, &iid, 4);
    v = (uint64_t)view; memcpy(inv + 0x10, &v, 8);
    v = 1; memcpy(view + 0x70, &v, 8);
    player[0x30] = 3; uint32_t pid = 0x60001; memcpy(player + 0x9c, &pid, 4);
    /* the game's table is sorted by action key */
    int order[NWEAPONS];
    for (int i = 0; i < (int)NWEAPONS; i++) order[i] = i;
    for (int i = 0; i < (int)NWEAPONS; i++)
        for (int j = i + 1; j < (int)NWEAPONS; j++)
            if (WEAPONS[order[j]].action < WEAPONS[order[i]].action) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int row = 0; row < (int)NWEAPONS; row++) {
        int k = order[row];
        const Weapon *w = &WEAPONS[k];
        uint64_t vt = base_addr + D_WG_ADD_VTABLE;
        uint32_t f4[4] = { w->direct, w->preset, w->kit, w->quantity };
        memcpy(ops[k], &vt, 8); memcpy(ops[k] + 24, f4, 16); ops[k][40] = w->flags;
        op_ptrs[k] = (uint64_t)ops[k];
        uint64_t entries = (uint64_t)&op_ptrs[k]; uint16_t one = 1;
        memcpy(gtable + row * 24, &w->action, 4); memcpy(gtable + row * 24 + 8, &entries, 8); memcpy(gtable + row * 24 + 16, &one, 2);
    }
    *(uint64_t *)(base + D_WG_TABLE) = (uint64_t)gtable;
    *(uint16_t *)(base + D_WG_COUNT) = NWEAPONS;
    *(uint64_t *)(base + D_WG_MANAGER) = 0xfeed;
    *(uint32_t *)(base + D_WG_FAIL) = 0xffffffffu;
}

static void thunk(uint32_t rva, void *fn) {
    uint8_t t[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    memcpy(t + 2, &fn, 8); memcpy(base + rva, t, 12);
}
#ifdef HAVE_PEDS
/* ---- the game's side of the model change ---- */
static float world(const uint8_t *e, int axis);
typedef struct { uint64_t lo; uint32_t hi; } Token;
typedef struct { uint64_t q[8]; } Blank;
static uint64_t made_hash, mk[2], D_player_value;
static uint32_t mv[2] = { 300, 301 };
static int apps, app_releases, app_polls, no_clothes, clothes_slow, people, missing_task, refuse_change, inits, refs_dropped;
static Token f_app_create(uint64_t hash, int zero) { ALIGNED(); assert(!zero); made_hash = hash; Token t = { no_clothes ? 0 : 0xabc0001, 7 }; apps += !no_clothes; return t; }
static void f_app_start(Token *t, int zero, uint64_t *z, Blank blank) {
    ALIGNED(); assert(!zero && t->lo == 0xabc0001 && t->hi == 7 && !z[0] && !z[1]);
    for (int i = 0; i < 8; i++) assert(!blank.q[i]);
    app_polls = 0;
}
static void f_app_ready(Ctx *c) { assert(c->nargs == 2 && c->nret == 1 && c->args[0] == 0xabc0001 && c->args[1] == 7); c->ret[0] = !clothes_slow && ++app_polls >= 3; }
static void f_app_release(Token *t) { assert(t->lo == 0xabc0001); app_releases++; }
static void counted_drop(void *o) { (void)o; refs_dropped++; }
static void *counted_vt[3] = { 0, 0, (void *)counted_drop };
static void **counted = counted_vt;
#define U(T, at) (*(T *)(p + (at)))
static uint8_t *f_ped_create(uint8_t *p) {
    ALIGNED(); assert(!((uintptr_t)p & 31) && locks == unlocks + 1);                /* under the script lock */
    assert(U(uint16_t, 0) == 1 && U(uint32_t, 4) == 7 && U(uint16_t, 8) == 6 && U(uint32_t, 0xc) == want_model);
    const uint8_t *me = (const uint8_t *)D_player_value;                             /* whoever you are now */
    assert(!memcmp(p + 0x10, me + 0x40, 0x30) && U(float, 0x40) == world(me, 0) + 1.5f && U(float, 0x44) == world(me, 1));
    assert(U(uint64_t, 0x54) == 0xabc0001 && U(uint32_t, 0x5c) == 7 && p[0x64] == 1 && p[0x69] == 1);
    assert(U(uint64_t, 0x78) == 0x0dffffffffull && U(uint32_t, 0xa4) == 0x10 && U(uint32_t, 0x10c) == 0x1ffff && U(uint64_t, 0x128) == 0xffffffff0001ffffull);
    assert(U(uint32_t, 0x15c) == 0x1ffff && !U(uint32_t, 0x160) && U(uint32_t, 0x164) == 0x1ffff && U(uint32_t, 0x168) == 0xffffffffu);
    U(uint64_t, 0x130) = 0x77; U(uint64_t, 0x110) = (uint64_t)&counted;
    return peds[6 + (people++ & 1)];
}
#undef U
static void f_ped_init(uint8_t *ped, int a, int b) { assert((ped == peds[6] || ped == peds[7]) && !a && !b); inits++; }
static void f_ped_request_release(uint64_t aux, uint64_t *at) { assert(aux == 0x77 && *at == 0x77); }
static uint8_t pcomp[0x1000];
static uint64_t comp_ptr = 1;
static uint8_t *f_comp(uint32_t id) { assert((id & 0x3e0000) == 0x60000); uint64_t list = (uint64_t)&comp_ptr;
    memcpy(pcomp + 0x18, &comp_ptr, 8); memcpy(pcomp + 0x640, &comp_ptr, 8); memcpy(pcomp + 0x650, &list, 8);
    uint32_t none = 0x1ffff; memcpy(pcomp + 0x984, &none, 4); return pcomp; }
static uint8_t *f_task_comp(uint32_t id) { return missing_task ? 0 : f_comp(id); }
static uint8_t *f_resolve_ped(const uint64_t *ref) { return ref[0] == 0x6666 ? peds[5] : ref[0] == 0x6777 ? peds[6] : ref[0] == 0x6888 ? peds[7] : 0; }
static void f_change(Ctx *c) {
    assert(locks == unlocks + 1 && c->nargs == 6 && !c->args[0] && c->args[2] == c->args[1] + 1 && !c->args[3]);
    if (!refuse_change) { D_player_value = (uint64_t)f_resolve_ped(c->args + 1); memcpy(base + D_PLAYER, &D_player_value, 8); }
}
static uint64_t deleted[8];
static int ndeleted;
static uint8_t f_ped_remove(uint8_t *ped) {
    ALIGNED(); assert(locks == unlocks + 1 && ped != peds[5] && (uint64_t)ped != D_player_value && ndeleted < 8);
    deleted[ndeleted++] = (uint64_t)ped;
    return 1;
}
#endif
/* archetype map: 4 buckets; one hash in a key table, one in an overflow list, one excluded */
static uint64_t keys[1] = { 0x1001 }, over[2] = { 0x2002, 77 }, bad_key[1] = { 0x3003 };
static uint32_t vals[1] = { 42 }, bad_val[1] = { 9 }, excl[1] = { 9 };
static void bucket(uint64_t hash, uint32_t n, uint64_t *k, uint32_t *v, uint32_t nex, uint32_t *x, uint64_t *ov, uint16_t nov) {
    uint8_t *b = base + D_ARCHETYPES + 8 + (hash % 4) * 0x58;
    memcpy(b + 4, &n, 4); memcpy(b + 8, &k, 8); memcpy(b + 0x18, &v, 8);
    memcpy(b + 0x24, &nex, 4); memcpy(b + 0x28, &x, 8); memcpy(b + 0x48, &ov, 8); memcpy(b + 0x50, &nov, 2);
}
static float world(const uint8_t *e, int axis) { float p[3]; ent_pos(e, p); return p[axis]; }

int main(void) {
    base = mmap(NULL, 0xe700000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    assert(base != MAP_FAILED);
    base_addr = (uint64_t)base;
    memcpy(base + CAVE_RVA, CAVE_CODE, sizeof CAVE_CODE);
#ifdef HAVE_PEDS
    memcpy(base + CAVE_RVA + PED_AT, PED_CODE, sizeof PED_CODE);   /* the test's game code is read-only: already there */
#endif
    int32_t rel = CAVE_RVA - (HOOK_RVA + 5);
    uint8_t hook[21] = {0xe9, 0, 0, 0, 0, 0x90, 0x41, 0x5f, 0x5d, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    void *native = (void *)f_player_ped_id;
    memcpy(hook + 1, &rel, 4); memcpy(hook + 11, &native, 8); memcpy(base + HOOK_RVA, hook, sizeof hook);
    thunk(FN_LOCK, f_lock); thunk(FN_UNLOCK, f_unlock); thunk(FN_REQUEST, f_request); thunk(FN_READY_A, f_ready_a);
    thunk(FN_READY_B, f_ready_b); thunk(FN_RELEASE, f_release); thunk(FN_SPAWN, f_spawn);
    thunk(FN_PHYSICS, f_physics); thunk(FN_PHYSICS_SYNC, f_sync); thunk(0x123400, f_set_matrix);
    thunk(NT_GET_VEHICLE, f_get_vehicle); thunk(NT_SET_COORDS, f_set_coords); thunk(NT_COLLISION, f_collision);
    thunk(NT_GROUND, f_ground); thunk(NT_INVINCIBLE, f_invincible); thunk(NT_FIX_VEHICLE, f_fix);
    thunk(NT_SET_VELOCITY, f_velocity); thunk(NT_FREEZE, f_freeze); thunk(NT_ENGINE, f_engine); thunk(NT_EXPLODE, f_explode); thunk(FN_WG_COMPONENT, f_component); thunk(FN_WG_LOOKUP, f_lookup);
    thunk(FN_WG_READY, f_ready); thunk(FN_WG_RESOLVE, f_resolve); thunk(FN_WG_ALLOC, f_alloc); thunk(FN_WG_ADD, f_add);
    thunk(FN_WG_SUBMIT, f_submit); thunk(FN_REFERENCE, f_reference); thunk(FN_WANTED_SET, f_wanted);
    thunk(FN_VEH_CLEANUP, f_cleanup); thunk(FN_DELETE_LATER, f_delete);
#ifdef HAVE_PEDS
    thunk(FN_APP_CREATE, f_app_create); thunk(FN_APP_START, f_app_start); thunk(NT_APP_READY, f_app_ready); thunk(FN_APP_RELEASE, f_app_release);
    thunk(FN_PED_CREATE, f_ped_create); thunk(FN_PED_INIT, f_ped_init); thunk(FN_PED_REQUEST_RELEASE, f_ped_request_release);
    thunk(FN_TYPE_COMP, f_comp); thunk(FN_PLAYER_COMP, f_comp); thunk(FN_TASK_COMP, f_task_comp); thunk(FN_APPEAR_COMP, f_comp);
    thunk(FN_VEHICLE_COMP, f_comp); thunk(FN_RESOLVE, f_resolve_ped); thunk(FN_CHANGE, f_change); thunk(FN_PED_REMOVE, f_ped_remove);
#endif
    assert(!mprotect(base, 0x8ecc000, PROT_READ | PROT_EXEC));
    ped_id = (void *)(base + HOOK_RVA);
    *(uint64_t *)(base + 0xa000000 + VT_SET_MATRIX) = base_addr + 0x123400;
    *(uint32_t *)(base + D_ARCHETYPES + 4) = 4;
    bucket(0x1001, 1, keys, vals, 0, 0, 0, 0);
    bucket(0x2002, 0, 0, 0, 0, 0, over, 1);
    bucket(0x3003, 1, bad_key, bad_val, 1, excl, 0, 0);
    *(void **)(base + D_VPOOL) = &pool;
    *(void **)(base + D_PPOOL) = &ped_pool;
    float fwd[3] = { 0, 1, 0 };
    memcpy(player + 0x50, fwd, 12);
    put_pos(player, -40, 30, 12);                                /* sectors: x = -1, and y crosses into 1 */
    *(uint64_t *)(base + D_PLAYER) = (uint64_t)player;

    box()->go = 1; frame(); assert(box()->go == 1 && !box()->seen);   /* no magic: the cave does nothing */
    box()->go = 0; box()->magic = BOX_MAGIC;

    want_model = 42;
    assert(spawn_car(0x1001) == SP_OK);
    assert(requests == 1 && releases == 1 && spawns == 1 && matrices == 1 && syncs == 1 && locks == 1 && unlocks == 1);
    assert(world(cars[3], 0) == -40 && world(cars[3], 1) == 36 && world(cars[3], 2) == 12.5f && !req_live());
    spawn_ahead = 14; spawn_lift = 1.5f;                       /* aircraft go farther out and higher */
    assert(!place_car(HANDLE) && world(cars[3], 0) == -40 && world(cars[3], 1) == 44 && world(cars[3], 2) == 13.5f);
    spawn_ahead = 6; spawn_lift = 0.5f; matrices--; syncs--; locks--; unlocks--;
    for (int i = 0; i < (int)NCARS; i++) assert(CARS[i].hash && CARS[i].ahead >= 6 && CARS[i].lift > 0);
    want_model = 77;
    assert(spawn_car(0x2002) == SP_OK && spawns == 2 && releases == 2);      /* from the overflow list */
    assert(spawn_car(0x4004) == SP_UNKNOWN_MODEL && spawn_car(0x3003) == SP_UNKNOWN_MODEL && requests == 2);

    want_model = 42;
    never_ready = 1;
    assert(spawn_car(0x1001) == SP_TIMEOUT && spawns == 2 && releases == 3 && !req_live());
    never_ready = 0;

    box()->busy = 1;                                             /* a slow call still running: hands off */
    assert(spawn_car(0x1001) == SP_NOT_RUNNING && !box()->go && requests == 3);
    box()->busy = 0;
    paused = 1;
    assert(spawn_car(0x1001) == SP_NOT_RUNNING && !box()->go);
    paused = 0;
    frame(); assert(requests == 3 && !req_live());               /* the cancelled call must not run later */

    *(uint16_t *)&box()->req = 0x55;                             /* left over from a cut-off spawn */
    assert(spawn_car(0x1001) == SP_OK && releases == 5 && spawns == 3);

    no_record = 1;
    assert(spawn_car(0x1001) == SP_UNCONFIRMED && releases == 6 && matrices == 3);
    no_record = 0;
    wrong_id = 1;
    assert(spawn_car(0x1001) == SP_FLOATING && matrices == 3);
    wrong_id = 0;
    no_physics = 1;
    assert(spawn_car(0x1001) == SP_OK && matrices == 4 && syncs == 3);        /* sync left out */

    *(uint64_t *)(base + D_PLAYER) = 0;
    assert(spawn_car(0x1001) == SP_NOT_IN_GAME);
    assert(locks == unlocks && requests == releases - 1);        /* every request released (one was the leftover) */
    /* ------------------------------------------------ the other actions */
    *(uint64_t *)(base + D_PLAYER) = (uint64_t)player;
    assert(!strcmp(do_action("teleport", 0), "set a waypoint on the map first"));
    static uint8_t blip[0x200];
    float way[2] = { 500, -700 };
    memcpy(blip + 0xd0, way, 8);
    *(uint64_t *)(base + D_WAYPOINT) = (uint64_t)blip;
    assert(!strcmp(do_action("teleport", 0), "teleported to the waypoint"));
    assert(probes == 3 && collisions == 3 && last_pos[0] == 500 && last_pos[1] == -700 && last_pos[2] == 22.5f);
    in_car = 1; probes = 0; ground_after = 1000; set_positions = 0;
    assert(!strcmp(do_action("teleport", 0), "no ground found there, brought you back"));
    assert(set_positions == 81 && last_pos[0] == -40 && last_pos[1] == 30 && last_pos[2] == 12);   /* back where it started */
    blip[0x14a] = 1;
    assert(!strcmp(do_action("teleport", 0), "set a waypoint on the map first"));

    assert(!strcmp(do_action("fix", 0), "car fixed") && fixes == 1);
    assert(!strcmp(do_action("boost", 0), "boost") && last_vel[0] == 0 && last_vel[1] == 45 && last_vel[2] == 0);
    in_car = 0;
    assert(!strcmp(do_action("fix", 0), "get in a car first") && !strcmp(do_action("boost", 0), "get in a car first") && fixes == 1);
    assert(!strcmp(do_action("god", 0), "god mode on") && god_ped == 1 && god_car == -1);
    in_car = 1; god_ped = -1; keep_toggles(); assert(god_ped == 1 && god_car == 1 && !wanted_calls);
    assert(!strcmp(do_action("god", 0), "god mode off") && god_ped == 0 && god_car == 0);
    god_ped = -1; keep_toggles(); assert(god_ped == -1);                         /* off means no more calls */
    assert(!strcmp(do_action("wanted", 0), "never wanted on") && wanted_calls == 1);
    keep_toggles(); assert(wanted_calls == 2 && locks == unlocks);
    assert(!strcmp(do_action("wanted", 0), "never wanted off")); keep_toggles(); assert(wanted_calls == 2);
    in_car = 0; want_ref = PED_REF;
    assert(!strcmp(do_action("jump", 0), "jump") && last_vel[0] == 0 && last_vel[1] == 0 && last_vel[2] == 18 && grace == 8 && god_ped == 1);
    for (int i = 0; i < 8; i++) keep_toggles();
    assert(!grace && !god_ped);                                                  /* the protection runs out */
    in_car = 1; want_ref = VEH_REF;
    assert(!strcmp(do_action("jump", 0), "jump") && last_vel[1] == 20 && last_vel[2] == 12);

    assert(!strcmp(do_action("fly", 0), "flying car on") && fly_on);
    velocities = 0; fly_step(); assert(velocities == 1 && last_vel[0] == 0 && last_vel[1] == 30 && last_vel[2] == 6);
    in_car = 0; fly_step(); assert(velocities == 1);             /* on foot: nothing */
    assert(!strcmp(do_action("fly", 0), "flying car off") && !fly_on);

    in_car = 0;
    memset(cars, 0, sizeof cars);
    uint32_t id5 = 0x40005;
    memcpy(cars[5] + 0x9c, &id5, 4); cars[5][0x30] = 2; car_ctl[5] = 1;
    put_pos(cars[5], -40, 40, 12);                              /* 10 m ahead of the player */
    memcpy(cars[6], cars[5], 0x200);                            /* a freed slot: not in use, so left alone */
    want_ref = 0x3333; velocities = 0;
    assert(!strcmp(do_action("push", 0), "pushed 1 car") && velocities == 1);
    assert(last_vel[0] == 0 && last_vel[1] > 29.9f && last_vel[1] < 30.1f && last_vel[2] == 10);
    assert(!strcmp(do_action("pull", 0), "pulled 1 car") && velocities == 2 && last_vel[1] == -15 && last_vel[2] == 12);
    put_pos(cars[5], -40, 200, 12);
    assert(!strcmp(do_action("push", 0), "pushed 0 cars") && velocities == 2 && locks == unlocks);

    /* ------------------------------------------------ saved spot and places */
    remove(SPOT_FILE);
    in_car = 0; ground_after = 2;
    assert(!strcmp(do_action("back", 0), "save a place first"));
    put_pos(player, 100, 200, 30);
    assert(!strcmp(do_action("save", 0), "place saved") && spot_set);
    spot_set = 0; memset(spot, 0, sizeof spot); load_spot();                 /* survives a reload */
    assert(spot_set && spot[0] == 100 && spot[1] == 200 && spot[2] == 30);
    put_pos(player, -40, 30, 12);
    want_x = 100; want_y = 200; probes = 0;
    assert(!strcmp(do_action("back", 0), "back at your saved place") && first_top == 32 && last_pos[2] == 22.5f);
    want_x = PLACES[0].x; want_y = PLACES[0].y; probes = 0; ground_after = 50;
    assert(!strcmp(do_action("place", 0), "there") && first_top == PLACES[0].z + 2 && probes == 50);   /* found once probing from high up */
    want_x = 500; want_y = -700; ground_after = 3;
    assert(!strcmp(do_action("place", 99), "unknown action"));
    remove(SPOT_FILE);

    /* ------------------------------------------------ super jump and super punch */
    put_pos(player, -40, 30, 12);
    velocities = 0; want_ref = PED_REF;
    button_toggles(PAD_SQUARE | PAD_CIRCLE); assert(!velocities);            /* both off */
    god_ped = -1;
    assert(!strcmp(do_action("sjump", 0), "super jump on") && god_ped == 1);
    god_ped = -1; keep_toggles(); assert(god_ped == 1);
    button_toggles(PAD_SQUARE); assert(velocities == 1 && last_vel[0] == 0 && last_vel[1] == 7 && last_vel[2] == 10);
    in_car = 1; button_toggles(PAD_SQUARE); assert(velocities == 1); in_car = 0;
    assert(!strcmp(do_action("sjump", 0), "super jump off") && god_ped == 0);

    put_pos(cars[5], -40, 33, 12);                                           /* 3 m in front */
    want_ref = 0x3333;
    assert(!strcmp(do_action("punch", 0), "super punch on"));
    button_toggles(PAD_CIRCLE); assert(velocities == 2 && last_vel[0] == 0 && last_vel[1] == 35 && last_vel[2] == 12);
    put_pos(cars[5], -40, 27, 12);                                           /* behind */
    button_toggles(PAD_CIRCLE); assert(velocities == 2);
    put_pos(cars[5], -40, 38, 12);                                           /* too far */
    button_toggles(PAD_CIRCLE); assert(velocities == 2 && locks == unlocks);
    assert(!strcmp(do_action("punch", 0), "super punch off"));

    /* ------------------------------------------------ super run, skydive, freeze */
    put_pos(player, -40, 30, 12);
    in_car = 0; velocities = 0; want_ref = PED_REF;
    assert(!strcmp(do_action("srun", 0), "super run on") && srun_on);
    run_step(); assert(velocities == 1 && last_vel[0] == 0 && last_vel[1] == 16 && last_vel[2] == -1);
    in_car = 1; run_step(); assert(velocities == 1); in_car = 0;
    assert(!strcmp(do_action("srun", 0), "super run off"));
    god_on = 0; god_ped = -1; velocities = 0; set_positions = 0; want_x = -40; want_y = 30; moves = 1;
    int was_after = ground_after; probes = 0; ground_after = 1;                /* the ground below is at 21.5 */
    /* nothing moves here, so every height is tried, then 120 m over the ground, then you stand on it */
    assert(!strcmp(do_action("skydive", 0), "could not make you fall, put you on the ground") && god_on && god_ped == 1);
    assert(set_positions == 4 && last_pos[2] == 22.5f && velocities == 24 && last_vel[2] == -5);
    put_pos(player, -40, 30, 12); fall_at = 141.5f; set_positions = 0; velocities = 0;
    assert(!strcmp(do_action("skydive", 0), "was stuck, reset: skydive from 120 m! god mode is on") && set_positions == 3 && last_pos[2] == 141.5f);
    put_pos(player, -40, 30, 12); fall_at = 0; fall = 1; set_positions = 0; velocities = 0;
    assert(!strcmp(do_action("skydive", 0), "skydive from 120 m! god mode is on") && set_positions == 1 && velocities == 1 && last_pos[2] == 132);
    ground_after = was_after;
    fall = 0; moves = 0; put_pos(player, -40, 30, 12);
    do_action("god", 0);
    put_pos(cars[5], -40, 40, 12); want_ref = 0x3333;
    assert(!strcmp(do_action("freeze", 0), "stopped 1 car: freeze on") && freeze_on && freezes == 1 && frozen == 1 && nheld == 1 && !engine_on);
    keep_toggles(); assert(freezes == 1 && nheld == 1);                          /* already held: not asked again */
    assert(!strcmp(do_action("freeze", 0), "cars released: freeze off") && !freeze_on && freezes == 2 && !frozen && !nheld && engine_on);
    keep_toggles(); assert(freezes == 2 && locks == unlocks);

    /* ------------------------------------------------ explode, tornado, force field */
    put_pos(cars[5], -40, 45, 12);                                              /* 15 m away */
    assert(!strcmp(do_action("explode", 0), "blew up 1 car") && blasts == 1 && grace == 5);
    put_pos(cars[5], -40, 35, 12);                                              /* 5 m: too close to blow up */
    assert(!strcmp(do_action("explode", 0), "blew up 0 cars") && blasts == 1);
    grace = 0; velocities = 0;
    assert(!strcmp(do_action("shield", 0), "force field on") && shield_on);
    move_cars(SHIELD); assert(velocities == 1 && last_vel[1] == 30 && last_vel[2] == 10);
    put_pos(cars[5], -40, 50, 12); move_cars(SHIELD); assert(velocities == 1);      /* 20 m: left alone */
    assert(!strcmp(do_action("shield", 0), "force field off"));
    put_pos(cars[5], -40, 40, 12);                                              /* on the ring: goes round */
    assert(!strcmp(do_action("tornado", 0), "tornado on") && tornado_on);
    keep_toggles(); assert(velocities == 2 && last_vel[0] == -18 && last_vel[1] == 0 && last_vel[2] == 11);
    assert(!strcmp(do_action("tornado", 0), "tornado off"));
    keep_toggles(); assert(velocities == 2);
    /* ------------------------------------------------ a car removed between the pick and the call is left alone */
    {
        Call c;
        uint64_t ref[2] = { 0, 0 };
        memset(&c, 0, sizeof c);
        c.fn = base_addr + FN_REFERENCE; c.a[0] = (uint64_t)cars[5]; c.a[1] = NAT_AT(r); c.a[2] = 2;
        c.flags = CALL_IF_CAR; c.a[5] = (uint64_t)&car_ctl[5]; c.a[6] = 1; c.a[7] = gm_u32((uint64_t)cars[5] + 0x9c) + 0x20000;
        assert(!gm_wr(NAT_AT(r), ref, 16) && !run_calls(&c, 1, 1) && !gm_get(NAT_AT(r), ref, 16) && !ref[0]);  /* slot reused */
        c.a[7] -= 0x20000; car_ctl[5] = 0;
        assert(!run_calls(&c, 1, 1) && !gm_get(NAT_AT(r), ref, 16) && !ref[0]);                                /* slot freed */
        car_ctl[5] = 1;
        assert(!run_calls(&c, 1, 1) && !gm_get(NAT_AT(r), ref, 16) && ref[0] == 0x3333 && locks == unlocks);   /* still there */
    }

    /* ------------------------------------------------ despawn: only what was spawned, not the car you are in */
    {
        uint32_t id = gm_u32((uint64_t)cars[5] + 0x9c);
        nmade = 0; remember(id); remember(id + 0x20000);           /* the second one's slot was reused since */
        put_pos(player, -40, 30, 12); put_pos(cars[5], -40, 33, 12);
        cars[5][0x30] = 2; car_ctl[5] = 1; in_car = 1; want_ref = VEH_REF;
        assert(strstr(do_action("despawn", 0), "removed 0") && !removed_cars && nmade == 1);     /* you are in it */
        in_car = 0; want_ref = PED_REF;
        assert(!strcmp(do_action("despawn", 0), "removed 1 spawned") && cleaned == 1 && removed_cars == 1 && !nmade && locks == unlocks);
        assert(!strcmp(do_action("despawn", 0), "removed 0 spawned") && removed_cars == 1);
        for (int i = 0; i < NMADE + 3; i++) remember(i);
        assert(nmade == NMADE && made[0] == 3 && made[NMADE - 1] == NMADE + 2);
        nmade = 0; want_ref = 0x3333;
    }

    /* ------------------------------------------------ NPC skydive: near people on foot only */
    {
        for (uint32_t i = 0; i < 5; i++) { uint32_t pid = 0x60000 | i; memcpy(peds[i] + 0x9c, &pid, 4); peds[i][0x30] = 3; ped_ctl[i] = 1; }
        put_pos(player, -40, 30, 12);
        put_pos(peds[0], -40, 35, 12); put_pos(peds[1], -40, 36, 12);        /* on foot, in a car */
        put_pos(peds[2], -40, 90, 12); ped_ctl[3] = 0; put_pos(peds[3], -40, 32, 12); peds[4][0x30] = 2; put_pos(peds[4], -40, 32, 12);
        in_car = 0; want_ref = 0x4444; velocities = 0; set_positions = 0;
        assert(!strcmp(do_action("npcsky", 0), "1 person skydiving") && velocities == 2 && set_positions == 1);
        assert(last_vel[2] == 30 && last_pos[1] == 35 && last_pos[2] == 13.5f && locks == unlocks);
        /* one that stays up there is pushed down again and again, then put back where it was */
        hangs = 1; velocities = 0; set_positions = 0; want_x = -40; want_y = 35;
        assert(!strcmp(do_action("npcsky", 0), "1 person skydiving") && velocities == 2 + 7 && set_positions == 2);
        assert(last_vel[2] == -10 && last_pos[1] == 35 && last_pos[2] == 12.3f && locks == unlocks && wakes == 4);
        grace = 0;
        place_ped(40);
        assert(!strcmp(do_action("people", 0), "2 people near, 2 within 30 m, 1 off the ground"));
        hangs = 0; want_y = 30; place_ped(12);
        want_ref = 0x3333;
    }

    /* ------------------------------------------------ superman fly */
    {
        float north[3] = { 0, 1, 0 }, west[3] = { -1, 0, 0 };
        in_car = 0; want_ref = PED_REF; want_x = -40; want_y = 30; put_pos(player, -40, 30, 22.5f);
        memcpy((void *)(base_addr + D_CAM_FWD), north, 12);
        assert(!strcmp(do_action("sfly", 0), "superman fly on") && sfly_on && god_ped == 1);
        velocities = 0; set_positions = 0; probes = 0; ground_after = 1; moves = 1;
        for (int i = 0; i < SFLY_HOLD - 1; i++) sfly_step(0x200);
        sfly_step(0x200 | 0x1000);                              /* L3 + D-pad: that is a spawn, not take-off */
        assert(!sfly_air && !set_positions);
        for (int i = 0; i < SFLY_HOLD; i++) sfly_step(0x200);
        assert(sfly_air == 1 && pinned == 1 && set_positions == 1 && world(player, 2) == 25.5f && !velocities);
        assert(faced == 0);                                     /* facing north, and nothing tilts the body */
        sfly_step(0x200); assert(world(player, 1) == 31.2f && world(player, 2) == 25.68f);
        memcpy((void *)(base_addr + D_CAM_FWD), west, 12); want_y = 32.5f;
        put_pos(player, -40, 32.5f, 40); sfly_step(0x200);
        assert(world(player, 0) == -41.2f && faced > 89.5f && faced < 90.5f);
        want_x = world(player, 0); sfly_step(0);                          /* let go high up: hang there, upright */
        assert(sfly_air == 2 && pinned == 1);
        set_positions = 0; sfly_step(0); assert(!set_positions);
        sfly_step(0x200); assert(sfly_air == 1 && pinned && set_positions == 1);
        float down[3] = { 0, 0.6f, -0.8f };
        memcpy((void *)(base_addr + D_CAM_FWD), down, 12);
        put_pos(player, -45, 32.5f, 23); want_x = -45; want_y = 32.5f + SFLY_STEP * 0.6f;
        sfly_step(0x200); assert(world(player, 2) == 22.7f);     /* diving: stops just above the ground at 21.5 */
        want_y = world(player, 1); sfly_step(0);                /* let go near the ground: land */
        assert(!sfly_air && !pinned);
        memcpy((void *)(base_addr + D_CAM_FWD), north, 12);
        put_pos(player, -45, 34, 80); want_x = -45; want_y = 34;
        for (int i = 0; i < SFLY_HOLD; i++) sfly_step(0x200);
        want_y = world(player, 1); sfly_step(0); assert(sfly_air == 2 && pinned == 1);
        moves = 0;
        grace = 0;
        assert(!strcmp(do_action("sfly", 0), "superman fly off") && !sfly_on && !sfly_air && !pinned && grace == 10 && god_ped == 1);
        grace = 0; apply_god(0); memset((void *)(base_addr + D_CAM_FWD), 0, 12);
    }

    /* ------------------------------------------------ weapons, through the real cave code */
    assert(!strcmp(do_action("gun", 0), "item table not ready"));
    weapon_world();
    for (int i = 0; i < (int)NWEAPONS; i++) {
        const char *m = do_action("gun", i);
        if (!strstr(m, "check your weapon wheel")) printf("gun %d: %s\n", i, m);
        assert(strstr(m, "check your weapon wheel") && given == i && added == i + 1 && submitted == i + 1 && locks == unlocks);
    }
    ready = 0; assert(strstr(do_action("gun", 0), "the game said no (6)") && added == (int)NWEAPONS); ready = 1;
    ops[0][40] ^= 1; assert(strstr(do_action("gun", 0), "different")); ops[0][40] ^= 1;
    ops[1][16] = 1; assert(strstr(do_action("gun", 1), "different")); ops[1][16] = 0;
    *(uint16_t *)(base + D_WG_COUNT) = 0; assert(!strcmp(do_action("gun", 0), "item table not ready"));
    assert(!strcmp(do_action("gun", 99), "unknown action") && added == (int)NWEAPONS && locks == unlocks);

    assert(!strcmp(do_action("spawn", 99), "unknown action") && !strcmp(do_action("nonsense", 0), "unknown action"));

#ifdef HAVE_PEDS
    /* ------------------------------------------------ player model */
    {
        for (uint32_t i = 5; i < 8; i++) { uint32_t pid = 0x60000 | i; memcpy(peds[i] + 0x9c, &pid, 4); peds[i][0x30] = 3; ped_ctl[i] = 1; }
        ped_pool.cap = 8;
        memcpy(peds[5] + 0x40, player + 0x40, 0x30);                   /* the matrix, short of the id at +0x9c */
        put_pos(peds[5], -40, 30, 12); put_pos(peds[6], -38, 30, 12); put_pos(peds[7], -38, 30, 12);
        D_player_value = (uint64_t)peds[5]; memcpy(base + D_PLAYER, &D_player_value, 8);
        in_car = 0; god_on = 0; god_ped = -1;
        int police = PED_PEOPLE[0], gator = PED_ANIMALS[0];
        mk[0] = PEDS[police].hash; mk[1] = PEDS[gator].hash;
        for (uint64_t b_ = 0; b_ < 4; b_++) bucket(b_, 2, mk, mv, 0, 0, 0, 0);
        want_model = 300;

        assert(!strcmp(do_action("restore", 0), "you have not changed yet"));
        in_car = 1; assert(!strcmp(do_action("model", police), "get out of the car first") && !apps); in_car = 0;
        int req0 = requests, rel0 = releases;
        const char *m = do_action("model", police);
        if (strncmp(m, "you are now", 11)) printf("model: %s\n", m);
        assert(!strcmp(m, "you are now: Police Ambient VB (M)") && D_player_value == (uint64_t)peds[6]);
        assert(made_hash == PEDS[police].hash && inits == 1 && refs_dropped == 1 && apps == 1 && app_releases == 1);
        assert(requests == req0 + 1 && releases == rel0 + 1 && locks == unlocks && safe_ref == 1 && god_ped == 1 && grace == 5);
        assert(waiting == 1 && !ndeleted);
        assert(!strcmp(do_action("restore", 0), "back to your own character") && D_player_value == (uint64_t)peds[5] && locks == unlocks);
        assert(!strcmp(do_action("restore", 0), "you are already yourself"));
        assert(!waiting && ndeleted == 1 && deleted[0] == (uint64_t)peds[6]);   /* the police you were is gone */
        do_action("model", police); do_action("model", police);             /* twice: only one of them stays */
        assert(D_player_value == (uint64_t)peds[6] && ndeleted == 2 && deleted[1] == (uint64_t)peds[7]);
        assert(strstr(do_action("restore", 0), "back to") && ndeleted == 3 && deleted[2] == (uint64_t)peds[6]);
        ndeleted = 0;

        want_model = 301; missing_task = 1;                                /* an animal without the player's parts */
        assert(strstr(do_action("model", gator), "cannot be played (part 3 missing)") && D_player_value == (uint64_t)peds[5]);
        assert(ndeleted == 1);                                              /* the refused one does not stay */
        missing_task = 0; refuse_change = 1;
        assert(strstr(do_action("model", gator), "would not switch") && D_player_value == (uint64_t)peds[5] && locks == unlocks);
        refuse_change = 0; no_clothes = 1; int before = people;
        assert(!strcmp(do_action("model", gator), "no clothes for that model, not changed") && people == before);
        no_clothes = 0; clothes_slow = 1;
        assert(!strcmp(do_action("model", gator), "its clothes did not load") && people == before && apps == app_releases);
        clothes_slow = 0; never_ready = 1;
        assert(!strcmp(do_action("model", gator), "the model did not load"));
        never_ready = 0;
        assert(strstr(do_action("model", gator), "you are now: Bengal Tiger"));
        ped_ctl[5] = 0;                                                    /* your character was cleared away */
        assert(!strcmp(do_action("restore", 0), "your character is gone: reload your save"));
        ped_ctl[5] = 1;
        assert(!strcmp(do_action("restore", 0), "back to your own character"));
        assert(!strcmp(do_action("model", 99999), "unknown action"));
        bucket(0, 0, 0, 0, 0, 0, 0, 0); bucket(1, 0, 0, 0, 0, 0, 0, 0); bucket(2, 0, 0, 0, 0, 0, 0, 0); bucket(3, 0, 0, 0, 0, 0, 0, 0);
        assert(!strcmp(do_action("model", police), "this game does not have that model"));

        for (int i = 0; i < (int)NPEDS; i++) if (strstr(PEDS[i].name, "Herring American Gull")) assert(PEDS[i].risky && !strcmp(do_action("model", i), "birds crash the game, not allowed"));
        assert(!strcmp(do_action("find", 0), "no model with that name or hash"));
        snprintf(model_query, sizeof model_query, "jason duval");
        assert(!strcmp(do_action("find", 0), "Jason and Lucia cannot be made this way: use BodySwap") && !strncmp(PEDS[find_ped("lucia caminos")].name, "Lucia", 5));
        for (int i = 0; i < (int)(sizeof PED_STORY / sizeof PED_STORY[0]); i++) assert(!PEDS[PED_STORY[i]].risky);
        for (int i = 0; i < (int)(sizeof PED_ANIMALS / sizeof PED_ANIMALS[0]); i++) assert(!PEDS[PED_ANIMALS[i]].risky);
        char hex[32];
        snprintf(hex, sizeof hex, "0x%llx", (unsigned long long)PEDS[police].hash);
        assert(find_ped("police ambient vb (m)") == police && find_ped(hex) == police && find_ped(hex + 2) == police);
        assert(find_ped("tiger") >= 0 && strstr(PEDS[find_ped("tiger")].name, "Tiger"));
        assert(find_ped("zzzz") == -1 && find_ped("ab") == -1 && find_ped("0x1234567890") == -1 && find_ped("") == -1);
        D_player_value = (uint64_t)player; memcpy(base + D_PLAYER, &D_player_value, 8);
    }

#endif

    /* ------------------------------------------------ the phone page */
    static char resp[14336];
    size_t n = web_handle("GET / HTTP/1.1\r\n", resp, sizeof resp);
    assert(n && !strncmp(resp, "HTTP/1.1 200", 12) && strstr(resp, "To waypoint") && strstr(resp, "Jason&#39;s House") && strstr(resp, "Super punch") && strstr(resp, "Rocket launcher") && strstr(resp, "Skydive") && strstr(resp, "Superman fly") && strstr(resp, "MTL Pumper") && strstr(resp, "</script>"));
    assert((size_t)atoi(strstr(resp, "Content-Length: ") + 16) == n - (size_t)(strstr(resp, "\r\n\r\n") + 4 - resp));
    in_car = 1;
    web_handle("POST /do?a=fix&i=0 HTTP/1.1\r\n", resp, sizeof resp);
    assert(fixes == 2 && strstr(resp, "car fixed"));
    web_handle("GET /do?a=fix&i=0 HTTP/1.1\r\n", resp, sizeof resp);          /* a plain link must not act */
    assert(fixes == 2 && strstr(resp, "404"));
    web_handle("POST /do?a=spawn&i=-1 HTTP/1.1\r\n", resp, sizeof resp); assert(strstr(resp, "unknown action"));
    web_handle("garbage", resp, sizeof resp); assert(strstr(resp, "404"));
#ifdef HAVE_PEDS
    in_car = 0;
    web_handle("POST /do?a=find&i=0&q=police%20ambient%20vb%20(m) HTTP/1.1\r\n", resp, sizeof resp);
    assert(!strcmp(model_query, "police ambient vb (m)") && strstr(resp, "does not have that model"));
    web_handle("POST /do?a=find&i=0 HTTP/1.1\r\n", resp, sizeof resp); assert(!*model_query && strstr(resp, "no model with that name"));
    n = web_handle("GET / HTTP/1.1\r\n", resp, sizeof resp);
    assert(n && strstr(resp, "Restore original player") && strstr(resp, "Animals") && strstr(resp, "Story characters") && strstr(resp, "Dre&#39;Quan") && !strstr(resp, "Jason Duval") && strstr(resp, "Any model") && strstr(resp, "American Alligator") && strstr(resp, "</script>"));
#else
    assert(!strcmp(do_action("model", 0), "unknown action") && !strstr(resp, "Player model"));
#endif
    printf("page: %zu bytes\n", n);
    FILE *f = fopen("page.html", "w"); size_t len = web_page(resp, sizeof resp); fwrite(resp, 1, len, f); fclose(f);

    printf("all tests passed (%d spawns, %d releases, cave %zu bytes)\n", spawns, releases, sizeof CAVE_CODE);
    return 0;
}
