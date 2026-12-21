/* The spawn sequence, in plain C so the Mac test runs the same code as the PS5.
   The includer provides: base_addr (game base), gm_rd / gm_wr (game memory, 0 = ok), gm_sleep (ms).
   Sequence and offsets: XeMo's basic-menu-src, as laid out in firmanjml/gta6-web-menu src/vehicle.c. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define NO_VEHICLE 0x1ffffu
#define REQ_LIVE 0x3fff
#define BOX_AT(field) (base_addr + D_BOX + offsetof(Box, field))

enum { SP_OK, SP_FLOATING, SP_UNCONFIRMED, SP_NOT_IN_GAME, SP_UNKNOWN_MODEL, SP_NOT_RUNNING, SP_TIMEOUT };
static const char *SP_TEXT[] = { "spawned, in front of you", "spawned, but left where the game put it",
    "asked, but no new car was recorded", "load your save first", "this game does not know that model",
    "the game did not run it (paused?)", "the model did not load" };

static int gm_get(uint64_t addr, void *out, size_t n) { return gm_rd(addr, out, n); }
static void (*sp_trace)(const char *);                      /* log a step before it runs: the last line names a crash */
static void step(const char *s) { if (sp_trace) sp_trace(s); }
static uint64_t gm_u64(uint64_t addr) { uint64_t v = 0; if (gm_get(addr, &v, 8)) v = 0; return v; }
static uint32_t gm_u32(uint64_t addr) { uint32_t v = 0; if (gm_get(addr, &v, 4)) v = 0; return v; }

/* hand n calls to the cave and wait for it. 0 = ran (results copied back), -1 = not picked up */
static int run_calls(Call *calls, uint32_t n, uint32_t locked) {
    for (int i = 0; i < 200 && gm_u32(BOX_AT(busy)); i++) gm_sleep(5);
    if (gm_u32(BOX_AT(busy))) return -1;                     /* an earlier slow call is still running: do not overwrite it */
    uint32_t done = gm_u32(BOX_AT(done)), go = 1;
    if (gm_wr(BOX_AT(call), calls, n * sizeof *calls) || gm_wr(BOX_AT(ncalls), &n, 4) ||
        gm_wr(BOX_AT(lock), &locked, 4) || gm_wr(BOX_AT(go), &go, 4)) return -1;
    for (int i = 0; i < 200; i++) {                          /* up to 1 s */
        if (gm_u32(BOX_AT(done)) != done) return gm_get(BOX_AT(call), calls, n * sizeof *calls);
        gm_sleep(5);
    }
    go = 0;
    gm_wr(BOX_AT(go), &go, 4);
    return -1;
}
static int call1(uint32_t fn, uint64_t arg, uint64_t *ret) {
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + fn; c.a[0] = arg;
    if (run_calls(&c, 1, 0)) return -1;
    if (ret) *ret = c.ret;
    return 0;
}
static int req_live(void) { uint16_t r = 0; return !gm_get(BOX_AT(req), &r, 2) && (r & REQ_LIVE); }
static void release_request(void) {
    if (req_live() && call1(FN_RELEASE, BOX_AT(req), NULL)) return;   /* kept: the next spawn releases it */
    uint64_t zero = 0;
    gm_wr(BOX_AT(req), &zero, 8);
}

/* model hash -> model id, reading the game's archetype map. 0 = found */
static int model_lookup(uint64_t hash, uint32_t *model) {
    uint64_t map = base_addr + D_ARCHETYPES;
    uint32_t buckets = gm_u32(map + 4), n, nex, v = 0;
    uint16_t nover;
    uint8_t b[0x58];
    uint64_t keys, vals, excluded, over;
    int found = 0;
    if (!buckets || gm_get(map + 8 + (hash % buckets) * sizeof b, b, sizeof b)) return -1;
    memcpy(&n, b + 4, 4); memcpy(&keys, b + 8, 8); memcpy(&vals, b + 0x18, 8);
    memcpy(&nex, b + 0x24, 4); memcpy(&excluded, b + 0x28, 8);
    memcpy(&over, b + 0x48, 8); memcpy(&nover, b + 0x50, 2);
    if (n && n <= 0x10000 && keys && vals)
        for (uint32_t i = 0; i < n && !found; i++)
            if (gm_u64(keys + 8ull * i) == hash) { v = gm_u32(vals + 4ull * i); found = 1; }
    if (!found && over)
        for (uint32_t i = 0; i < nover && !found; i++)
            if (gm_u64(over + 16ull * i) == hash) { v = gm_u32(over + 16ull * i + 8); found = 1; }
    if (!found) return -1;
    if (nex && nex <= 0x10000 && excluded)
        for (uint32_t i = 0; i < nex; i++)
            if (((v ^ gm_u32(excluded + 4ull * i)) & 0x3fffff) == 0) return -1;
    *model = v;
    return 0;
}

/* an entity's world position: x and y are relative to a 32 m sector */
static void ent_pos(const uint8_t *e, float *p) {
    int16_t s[2];
    memcpy(p, e + 0x70, 12); memcpy(s, e + 0x7c, 4);
    p[0] += 32.0f * s[0]; p[1] += 32.0f * s[1];
}
static int sane(float v) { return v > -100000.0f && v < 100000.0f; }

/* move the new car 6 m in front of the player (the cheat spawn leaves it above their head). 0 = moved */
static float spawn_ahead = 6.0f, spawn_lift = 0.5f;
static int place_car(uint32_t handle) {
    uint8_t ped[0xa0], car[0xa0];
    uint64_t pool = gm_u64(base_addr + D_VPOOL), player = gm_u64(base_addr + D_PLAYER);
    if (!pool || !player) return -1;
    uint64_t objects = gm_u64(pool);
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), slot = handle & 0x1ffff;
    if (!objects || stride < 0xa0 || stride > 0x10000 || slot >= cap) return -1;
    uint64_t veh = objects + (uint64_t)slot * stride;
    if (gm_get(veh, car, sizeof car) || gm_get(player, ped, sizeof ped)) return -1;
    uint32_t id;
    uint64_t vtable;
    memcpy(&id, car + 0x9c, 4); memcpy(&vtable, car, 8);
    if (id != handle || vtable < base_addr) return -1;
    uint64_t set_matrix = gm_u64(vtable + VT_SET_MATRIX);
    if (set_matrix < base_addr + 0x1000 || set_matrix >= base_addr + TEXT_END) return -1;

    float me[3], at[3], fwd[3], m[16];
    ent_pos(ped, me); ent_pos(car, at);
    memcpy(fwd, ped + 0x50, 12); memcpy(m, car + 0x40, 64);
    float len = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2];
    for (int i = 0; i < 3; i++) if (!sane(me[i]) || !sane(at[i])) return -1;
    if (!(len > 0.5f && len < 1.5f)) return -1;
    float tx = me[0] + spawn_ahead * fwd[0], ty = me[1] + spawn_ahead * fwd[1];
    int sx = (int)(tx / 32.0f), sy = (int)(ty / 32.0f);
    int16_t sector[2] = { (int16_t)sx, (int16_t)sy };
    m[12] = tx - 32.0f * sx; m[13] = ty - 32.0f * sy; m[14] = me[2] + spawn_lift;
    memcpy(&m[15], sector, 4);
    if (gm_wr(BOX_AT(matrix), m, sizeof m)) return -1;

    Call c[3];
    memset(c, 0, sizeof c);
    c[0].fn = set_matrix; c[0].a[0] = veh; c[0].a[1] = BOX_AT(matrix); c[0].a[2] = 1; c[0].a[3] = 1;
    c[1].fn = base_addr + FN_PHYSICS; c[1].a[0] = handle;
    c[2].fn = base_addr + FN_PHYSICS_SYNC; c[2].flags = CALL_A0_PREV | CALL_SKIP_NULL;
    return run_calls(c, 3, 1);                               /* under the script lock */
}

/* the vehicles this run spawned, so they can be removed again (oldest forgotten past NMADE) */
#define NMADE 64
static uint32_t made[NMADE];
static int nmade;
static void remember(uint32_t id) {
    if (nmade == NMADE) memmove(made, made + 1, (--nmade) * sizeof made[0]);
    made[nmade++] = id;
}

/* hold a model in memory, by its id (cars and people alike); release_request() lets it go */
static int stream_model(uint32_t model, uint64_t hash) {
    release_request();                                       /* one left over from a cut-off spawn */
    if (req_live()) return SP_NOT_RUNNING;

    uint64_t scratch[5] = { 0, model, 0, 0, hash };          /* req, model, aux[16], hash */
    if (gm_wr(BOX_AT(req), scratch, sizeof scratch)) return SP_NOT_RUNNING;
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + FN_REQUEST;
    c.a[0] = BOX_AT(req); c.a[1] = BOX_AT(model); c.a[2] = base_addr + D_STREAM_CTX;
    c.a[4] = 9; c.a[5] = 1; c.a[7] = BOX_AT(aux);
    step("spawn: ask for the model");
    if (run_calls(&c, 1, 0)) return SP_NOT_RUNNING;

    step("spawn: wait for the model");
    for (int i = 0; i < 200; i++) {                          /* about 6 s */
        uint64_t a = 0, b = 0;
        if (req_live()) {
            if (call1(FN_READY_A, BOX_AT(req), &a) || ((a & 0xff) && call1(FN_READY_B, BOX_AT(req), &b))) return SP_NOT_RUNNING;
            if ((a & 0xff) && (b & 0xff)) return SP_OK;
        }
        gm_sleep(30);
    }
    return SP_TIMEOUT;
}

static int spawn_car(uint64_t hash) {
    uint32_t model = 0;
    if (!gm_u64(base_addr + D_PLAYER)) return SP_NOT_IN_GAME;
    if (model_lookup(hash, &model)) return SP_UNKNOWN_MODEL;
    int result = stream_model(model, hash);
    uint32_t car = NO_VEHICLE;
    if (result == SP_OK) {
        step("spawn: create the car");
        if (gm_wr(base_addr + D_LAST_VEHICLE, &car, 4) || call1(FN_SPAWN, hash, NULL)) result = SP_NOT_RUNNING;
        else {
            for (int i = 0; i < 30 && car == NO_VEHICLE; i++) {
                car = gm_u32(base_addr + D_LAST_VEHICLE);
                if (car == NO_VEHICLE) gm_sleep(20);
            }
            if (car == NO_VEHICLE) result = SP_UNCONFIRMED;
        }
    }
    step("spawn: release the model");
    release_request();                                       /* always */
    if (result == SP_OK) {
        remember(car);
        step("spawn: move the car in front");
        if (place_car(car)) result = SP_FLOATING;
    }
    return result;
}
