/* Teleport, god mode, never wanted, fix and boost, plus the one place that runs an action by name.
   Plain C, shared with the Mac test. Needs veh_logic.h (run_calls) and cars.h before it.
   Teleport sequence: bizkut/OpenLeonidaLoader LeonidaMenu/src/runtime.c and teleport_state.inc. */

#include "places.h"
#include "weapons.h"
#if __has_include("peds.h")           /* the player model needs the model list: see gen_peds.py */
#include "peds.h"
#include "ped_bin.h"
#define HAVE_PEDS 1
#endif
#define NCARS (sizeof CARS / sizeof CARS[0])
#define NPLACES (sizeof PLACES / sizeof PLACES[0])
#define NWEAPONS (sizeof WEAPONS / sizeof WEAPONS[0])

/* what a script native gets, placed in the unused second and third call slots */
typedef struct { uint64_t args, ret; uint32_t nargs, nret; uint64_t a[9], r[8]; } Native;
_Static_assert(sizeof(Native) <= 2 * sizeof(Call), "the native block must fit two call slots");
#define NAT_AT(field) (BOX_AT(call) + sizeof(Call) + offsetof(Native, field))

static int nat(uint32_t rva, const uint64_t *args, uint32_t nargs, uint32_t nret, uint64_t *out) {
    Native n;
    memset(&n, 0, sizeof n);
    n.args = NAT_AT(a); n.ret = NAT_AT(r); n.nargs = nargs; n.nret = nret;
    if (nargs) memcpy(n.a, args, 8ull * nargs);
    if (gm_wr(BOX_AT(call) + sizeof(Call), &n, sizeof n)) return -1;
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + rva; c.a[0] = BOX_AT(call) + sizeof(Call);
    if (run_calls(&c, 1, 0)) return -1;
    return out ? gm_get(NAT_AT(r), out, 8ull * nret) : 0;
}

static uint64_t f32(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
static uint64_t xy(float x, float y) { return f32(x) | (f32(y) << 32); }

/* the player's entity reference, and the vehicle's when sitting in one (else 0) */
static int who(uint64_t ped[2], uint64_t veh[2]) {
    if (!gm_u64(base_addr + D_PLAYER)) return -1;
    if (nat(NT_PLAYER_PED_ID, NULL, 0, 2, ped) || !(ped[0] | ped[1])) return -1;
    uint64_t a[3] = { ped[0], ped[1], 0 };
    return nat(NT_GET_VEHICLE, a, 3, 2, veh);
}
static int set_pos(const uint64_t ent[2], float x, float y, float z) {
    uint64_t a[8] = { ent[0], ent[1], xy(x, y), f32(z), f32(1.0e9f), 0, 0, 0 };     /* 1e9: keep the heading */
    return nat(NT_SET_COORDS, a, 8, 0, NULL);
}

/* Hold the player over the spot until the ground there loads (up to about 8 s), then put them on it.
   known: z is the height we expect (a saved or listed place); a map waypoint has none. */
static const char *teleport_to(float x, float y, float z, int known, const char *done) {
    uint64_t ped[2], veh[2];
    uint8_t e[0xa0];
    float from[3];
    if (!sane(x) || !sane(y)) return "that spot does not look right";
    if (who(ped, veh) || gm_get(gm_u64(base_addr + D_PLAYER), e, sizeof e)) return "load your save first";
    ent_pos(e, from);
    const uint64_t *ent = (veh[0] | veh[1]) ? veh : ped;
    float hold = known ? z + 1.0f : 40.0f;
    for (int i = 0; i < 80; i++) {
        float top = known && i < 40 ? z + 2.0f : 1000.0f;    /* from just above the spot first, so a roof overhead is missed */
        if (set_pos(ent, x, y, hold)) return "the game did not run it (paused?)";
        uint64_t col[4] = { xy(x, y), f32(hold), 0, 0 };
        uint64_t probe[4] = { xy(x, y), f32(top), 1, NAT_AT(r) + 16 };
        uint64_t found = 0;
        if (nat(NT_COLLISION, col, 4, 1, NULL) || nat(NT_GROUND, probe, 4, 1, &found)) break;
        float ground = 0;
        if ((uint32_t)found && !gm_get(NAT_AT(r) + 16, &ground, 4) && sane(ground)) {
            set_pos(ent, x, y, ground + 1.0f);
            return done;
        }
        gm_sleep(100);
    }
    set_pos(ent, from[0], from[1], from[2]);
    return "no ground found there, brought you back";
}

static const char *teleport_waypoint(void) {
    uint64_t blip = gm_u64(base_addr + D_WAYPOINT);
    uint8_t off = 1;
    float to[2];
    if (!blip || gm_get(blip + 0x14a, &off, 1) || off || gm_get(blip + 0xd0, to, 8)) return "set a waypoint on the map first";
    return teleport_to(to[0], to[1], 0, 0, "teleported to the waypoint");
}

/* one saved spot, kept in a file so it is still there next time */
#ifndef SPOT_FILE
#define SPOT_FILE "/data/vi-lite/spot.txt"
#endif
static float spot[3];
static int spot_set;
static void load_spot(void) {
    FILE *f = fopen(SPOT_FILE, "r");
    if (!f) return;
    spot_set = fscanf(f, "%f %f %f", &spot[0], &spot[1], &spot[2]) == 3 && sane(spot[0]) && sane(spot[1]) && sane(spot[2]);
    fclose(f);
}
static const char *save_spot(void) {
    uint64_t player = gm_u64(base_addr + D_PLAYER);
    uint8_t e[0xa0];
    if (!player || gm_get(player, e, sizeof e)) return "load your save first";
    ent_pos(e, spot);
    spot_set = 1;
    FILE *f = fopen(SPOT_FILE, "w");
    if (f) { fprintf(f, "%.2f %.2f %.2f\n", spot[0], spot[1], spot[2]); fclose(f); }
    return "place saved";
}

static const char *fix_car(void) {
    uint64_t ped[2], veh[2];
    if (who(ped, veh)) return "load your save first";
    if (!(veh[0] | veh[1])) return "get in a car first";
    return nat(NT_FIX_VEHICLE, veh, 2, 0, NULL) ? "the game did not run it (paused?)" : "car fixed";
}

static const char *boost(void) {
    uint64_t ped[2], veh[2];
    float fwd[3];
    if (who(ped, veh)) return "load your save first";
    if (!(veh[0] | veh[1])) return "get in a car first";
    if (gm_get(gm_u64(base_addr + D_PLAYER) + 0x50, fwd, 12)) return "load your save first";   /* seated: faces the car's way */
    float len = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2];
    if (!(len > 0.5f && len < 1.5f)) return "direction does not look right";
    uint64_t a[4] = { veh[0], veh[1], xy(45.0f * fwd[0], 45.0f * fwd[1]), f32(45.0f * fwd[2]) };
    return nat(NT_SET_VELOCITY, a, 4, 0, NULL) ? "the game did not run it (paused?)" : "boost";
}

static int god_on, nowanted_on, fly_on, sjump_on, punch_on, srun_on, freeze_on, tornado_on, shield_on;
static int grace;                                            /* seconds of no damage left after a jump */
static int sfly_on, sfly_air;                               /* superman fly; air: 0 on the ground, 1 flying, 2 hovering */
static int no_damage(void) { return god_on || sjump_on || srun_on || tornado_on || sfly_on || grace; }
static void apply_god(int on);

/* remove the vehicles this run spawned, except one you are in (or right beside while in another) */
static const char *despawn(void) {
    static char msg[64];
    uint8_t e[0xa0];
    float me[3], at[3];
    uint64_t player = gm_u64(base_addr + D_PLAYER), pool = gm_u64(base_addr + D_VPOOL), ped[2], mine[2];
    if (!player || who(ped, mine) || gm_get(player, e, sizeof e)) return "load your save first";
    ent_pos(e, me);
    uint64_t objects = pool ? gm_u64(pool) : 0, controls = pool ? gm_u64(pool + 0x20) : 0;
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), mask = gm_u32(pool + 0x28);
    if (!objects || !controls || !mask || stride < 0xa0 || stride > 0x10000 || !cap || cap > 8192) return "car list not readable";
    int gone = 0, kept = 0;
    for (int k = 0; k < nmade; k++) {
        uint32_t id = made[k], slot = id & 0x1ffff, now = 0;
        uint64_t car = objects + (uint64_t)slot * stride;
        if (slot >= cap || (gm_u32(controls + 4ull * slot) & mask) != mask) continue;       /* already gone */
        if (gm_get(car, e, sizeof e) || e[0x30] != 2) continue;
        memcpy(&now, e + 0x9c, 4);
        if (now != id) continue;                                                             /* the slot was reused */
        ent_pos(e, at);
        float x = at[0] - me[0], y = at[1] - me[1], z = at[2] - me[2];
        if ((mine[0] | mine[1]) && x * x + y * y + z * z < 144.0f) { made[kept++] = id; continue; }
        Call c[2];
        memset(c, 0, sizeof c);
        c[0].fn = base_addr + FN_VEH_CLEANUP; c[1].fn = base_addr + FN_DELETE_LATER;
        for (int i = 0; i < 2; i++) {
            c[i].a[0] = car; c[i].flags = CALL_IF_CAR; c[i].a[5] = controls + 4ull * slot; c[i].a[6] = mask; c[i].a[7] = id;
        }
        step("despawn: remove a car");
        if (run_calls(c, 2, 1)) {                            /* keep this one and the rest for next time */
            while (k < nmade) made[kept++] = made[k++];
            nmade = kept;
            return "the game did not run it (paused?)";
        }
        gone++;
    }
    nmade = kept;
    snprintf(msg, sizeof msg, "removed %d spawned%s", gone, kept ? ", kept the one you are in" : "");
    return msg;
}

/* up: the car hops and keeps going, or you jump high */
static const char *jump(void) {
    uint64_t ped[2], veh[2];
    float fwd[3] = { 0, 0, 0 };
    if (who(ped, veh)) return "load your save first";
    int car = !!(veh[0] | veh[1]);
    if (car && gm_get(gm_u64(base_addr + D_PLAYER) + 0x50, fwd, 12)) return "load your save first";
    const uint64_t *ent = car ? veh : ped;
    if (!car) {
        uint8_t e[0xa0];
        float at[3];
        if (gm_get(gm_u64(base_addr + D_PLAYER), e, sizeof e)) return "load your save first";
        ent_pos(e, at);
        grace = 8;
        apply_god(1);
        if (set_pos(ent, at[0], at[1], at[2] + 1.2f)) return "the game did not run it (paused?)";
    }
    uint64_t a[4] = { ent[0], ent[1], xy(20.0f * fwd[0], 20.0f * fwd[1]), f32(car ? 12.0f : 18.0f) };
    return nat(NT_SET_VELOCITY, a, 4, 0, NULL) ? "the game did not run it (paused?)" : "jump";
}

static float root(float v) {                                 /* no libm: Newton is enough here */
    float r = v > 1 ? v : 1;
    for (int i = 0; i < 20; i++) r = 0.5f * (r + v / r);
    return r;
}
enum { PUSH, PULL, PUNCH, FREEZE, BLOW, SPIN, SHIELD };
/* how far each one reaches (metres squared) and how many cars it takes at once */
static const float REACH[] = { 1600, 1600, 20, 6400, 1600, 900, 144 };
static const int MOST[] = { 16, 16, 2, 64, 6, 10, 6 };
/* the cars held still by the freeze toggle, so they can be let go again */
#define NHELD 64
static struct { uint32_t id; uint64_t ref[2]; } held[NHELD];
static int nheld;
/* on: pin it, take its speed and switch its engine off (a driver cannot pull away); off: undo */
static int set_frozen(const uint64_t ref[2], int on) {
    uint64_t pin[3] = { ref[0], ref[1], (uint64_t)on };
    uint64_t speed[4] = { ref[0], ref[1], 0, 0 };
    uint64_t engine[5] = { ref[0], ref[1], (uint64_t)!on, 1, (uint64_t)on };     /* running, at once, no auto start */
    if (nat(NT_FREEZE, pin, 3, 0, NULL) || (on && nat(NT_SET_VELOCITY, speed, 4, 0, NULL))) return -1;
    return nat(NT_ENGINE, engine, 5, 0, NULL);
}
/* throw the cars within 40 m (not yours) away from you, pull them in above your head,
   (punch) send the one or two right in front of you flying, hold still the ones not held yet, blow some up,
   swirl them around you (tornado) or bat away the ones that come close (force field) */
static const char *move_cars(int how) {
    static char msg[64];
    uint8_t e[0xa0];
    float me[3], at[3], fwd[3];
    uint64_t player = gm_u64(base_addr + D_PLAYER), pool = gm_u64(base_addr + D_VPOOL), ped[2], mine[2];
    if (!player || who(ped, mine) || gm_get(player, e, sizeof e)) return "load your save first";
    ent_pos(e, me);
    memcpy(fwd, e + 0x50, 12);
    if (how == PUNCH && (mine[0] | mine[1])) return "punch works on foot";
    uint64_t objects = pool ? gm_u64(pool) : 0, controls = pool ? gm_u64(pool + 0x20) : 0;
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), mask = gm_u32(pool + 0x28);
    if (!objects || !controls || !mask || stride < 0xa0 || stride > 0x10000 || !cap || cap > 8192) return "car list not readable";
    int moved = 0, most = MOST[how];
    for (int k = 0; how == FREEZE && k < nheld; )            /* forget cars that are gone: their slots are free again */
        if (gm_u32(objects + (uint64_t)(held[k].id & 0x1ffff) * stride + 0x9c) != held[k].id) held[k] = held[--nheld];
        else k++;
    for (uint32_t i = 0; i < cap && moved < most; i++) {
        if (~gm_u32(controls + 4ull * i) & mask) continue;
        uint64_t car = objects + (uint64_t)i * stride;
        if (gm_get(car, e, sizeof e) || e[0x30] != 2) continue;
        uint32_t id;
        memcpy(&id, e + 0x9c, 4);
        if ((id & 0x1ffff) != i) continue;
        ent_pos(e, at);
        float x = at[0] - me[0], y = at[1] - me[1], z = at[2] - me[2], d2 = x * x + y * y + z * z;
        if (!(d2 < REACH[how])) continue;
        if (how == PUNCH && !(x * fwd[0] + y * fwd[1] > 0.3f * root(x * x + y * y))) continue;   /* behind you */
        /* your own car sits where you are */
        if ((mine[0] | mine[1]) && d2 < 9.0f) continue;
        if (how == BLOW) {                                    /* only needs the place; not the ones next to you */
            if (d2 < 100.0f) continue;
            uint64_t b[9] = { ped[0], ped[1], xy(at[0], at[1]), f32(at[2]), 4, f32(1.0f), 1, 0, f32(1.0f) };
            if (nat(NT_EXPLODE, b, 9, 0, NULL)) return "the game did not run it (paused?)";
            moved++;
            continue;
        }
        if (how == FREEZE) {
            int k = 0;
            while (k < nheld && held[k].id != id) k++;
            if (k < nheld) continue;
            if (nheld >= NHELD) break;
        }

        Call c;
        memset(&c, 0, sizeof c);
        c.fn = base_addr + FN_REFERENCE; c.a[0] = car; c.a[1] = NAT_AT(r); c.a[2] = 2;
        c.flags = CALL_IF_CAR; c.a[5] = controls + 4ull * i; c.a[6] = mask; c.a[7] = id;
        uint64_t zero[2] = { 0, 0 }, ref[2];
        if (gm_wr(NAT_AT(r), zero, 16) || run_calls(&c, 1, 1) || gm_get(NAT_AT(r), ref, 16)) return "the game did not run it (paused?)";
        if (!ref[0]) continue;
        if (how == FREEZE) {
            if (set_frozen(ref, 1)) return "the game did not run it (paused?)";
            held[nheld].id = id; memcpy(held[nheld].ref, ref, 16); nheld++;
            moved++;
            continue;
        }
        float vx, vy, vz;
        if (how == PUNCH) {
            vx = 35.0f * fwd[0]; vy = 35.0f * fwd[1]; vz = 12.0f;
        } else if (how == PULL) {
            vx = -1.5f * x; vy = -1.5f * y; vz = 1.5f * (8.0f - z);
        } else if (how == SPIN) {
            float d = root(x * x + y * y);
            if (d < 0.5f) { x = fwd[0]; y = fwd[1]; d = 1.0f; }
            float in = 0.8f * (d - 10.0f);                  /* towards a ring 10 m out */
            vx = -18.0f * y / d - in * x / d; vy = 18.0f * x / d - in * y / d; vz = 6.0f + (5.0f - z);
        } else {
            float d = root(x * x + y * y);
            if (d < 0.5f) { x = fwd[0]; y = fwd[1]; d = 1.0f; }
            vx = 30.0f * x / d; vy = 30.0f * y / d; vz = 10.0f;
        }
        uint64_t a[4] = { ref[0], ref[1], xy(vx, vy), f32(vz) };
        if (nat(NT_SET_VELOCITY, a, 4, 0, NULL)) return "the game did not run it (paused?)";
        moved++;
    }
    static const char *const DID[] = { "pushed", "pulled", "punched", "stopped", "blew up", "spun", "batted away" };
    snprintf(msg, sizeof msg, "%s %d car%s", DID[how], moved, moved == 1 ? "" : "s");
    return msg;
}

/* how many of the held cars still change place over the next 0.7 s */
static int still_moving(void) {
    static float was[NHELD][3];
    uint8_t e[0xa0];
    uint64_t pool = gm_u64(base_addr + D_VPOOL), objects = pool ? gm_u64(pool) : 0;
    uint32_t stride = gm_u32(pool + 8);
    int moving = 0;
    for (int pass = 0; objects && pass < 2; pass++) {
        for (int k = 0; k < nheld; k++) {
            float at[3] = { 0, 0, 0 };
            if (!gm_get(objects + (uint64_t)(held[k].id & 0x1ffff) * stride, e, sizeof e)) ent_pos(e, at);
            if (!pass) { memcpy(was[k], at, sizeof at); continue; }
            float x = at[0] - was[k][0], y = at[1] - was[k][1], z = at[2] - was[k][2];
            if (x * x + y * y + z * z > 0.25f) moving++;
        }
        if (!pass) gm_sleep(700);
    }
    return moving;
}

/* on: cars around you stay where they are (new ones too); off: let them all go */
static const char *freeze_toggle(void) {
    static char msg[96];
    if (!freeze_on) {
        const char *m = move_cars(FREEZE);
        if (strncmp(m, "stopped", 7)) return m;              /* it did not work: stays off */
        freeze_on = 1;
        int moving = still_moving();
        if (moving) snprintf(msg, sizeof msg, "%s (%d still moving): freeze on", m, moving);
        else snprintf(msg, sizeof msg, "%s: freeze on", m);
        return msg;
    }
    while (nheld) {
        if (set_frozen(held[nheld - 1].ref, 0)) return "the game did not run it (paused?), try again";
        nheld--;
    }
    freeze_on = 0;
    return "cars released: freeze off";
}

#define PAD_CROSS 0x40
/* super run: called while Cross (sprint) is held on foot */
static void run_step(void) {
    uint64_t ped[2], veh[2];
    float fwd[3];
    if (who(ped, veh) || (veh[0] | veh[1]) || gm_get(gm_u64(base_addr + D_PLAYER) + 0x50, fwd, 12)) return;
    float len = fwd[0] * fwd[0] + fwd[1] * fwd[1];
    if (!(len > 0.5f && len < 1.5f)) return;
    uint64_t a[4] = { ped[0], ped[1], xy(16.0f * fwd[0], 16.0f * fwd[1]), f32(-1.0f) };   /* a little down: stay on the ground */
    nat(NT_SET_VELOCITY, a, 4, 0, NULL);
}

/* lift to x,y,top and push down, asking for the ground below; 1 = it fell, 0 = it stayed put, -1 = no answer */
static int drop_from(const uint64_t *ent, float x, float y, float ground, float top) {
    uint64_t loose[3] = { ent[0], ent[1], 0 };
    uint64_t col[4] = { xy(x, y), f32(ground), 0, 0 };
    uint64_t v[4] = { ent[0], ent[1], xy(0, 0), f32(-5.0f) };
    float now[3] = { 0, 0, top };
    if (set_pos(ent, x, y, top) || nat(NT_FREEZE, loose, 3, 0, NULL)) return -1;
    for (int i = 0; i < 8; i++) {                           /* about 1.5 s */
        uint8_t e[0xa0];
        if (nat(NT_COLLISION, col, 4, 1, NULL) || nat(NT_SET_VELOCITY, v, 4, 0, NULL)) return -1;
        gm_sleep(180);
        if (gm_get(gm_u64(base_addr + D_PLAYER), e, sizeof e)) return -1;
        ent_pos(e, now);
        if (now[2] < top - 4.0f) return 1;
    }
    return 0;
}

/* up in the air with no damage. At 300 m the game left you hanging every time
   (also at 160, 200 and 264 m), while 120 m fell every time. Pressing again while falling goes higher; if that
   leaves you hanging, start over 120 m above the ground, and failing that stand you on it */
static const char *skydive(void) {
    static char msg[64];
    static const float UP[] = { 120.0f, 50.0f };
    uint64_t ped[2], veh[2];
    uint8_t e[0xa0];
    float at[3];
    if (who(ped, veh) || gm_get(gm_u64(base_addr + D_PLAYER), e, sizeof e)) return "load your save first";
    ent_pos(e, at);
    god_on = 1;
    uint64_t a[3] = { ped[0], ped[1], 1 };
    nat(NT_INVINCIBLE, a, 3, 0, NULL);
    if (veh[0] | veh[1]) { a[0] = veh[0]; a[1] = veh[1]; nat(NT_INVINCIBLE, a, 3, 0, NULL); }
    const uint64_t *ent = (veh[0] | veh[1]) ? veh : ped;
    float ground = at[2];                                    /* the ground below, not where you are: you may be falling */
    for (int i = 0; i < 5; i++) {
        uint64_t col[4] = { xy(at[0], at[1]), f32(at[2]), 0, 0 };
        uint64_t probe[4] = { xy(at[0], at[1]), f32(at[2] + 2.0f), 1, NAT_AT(r) + 16 };
        uint64_t found = 0;
        float g = 0;
        if (nat(NT_COLLISION, col, 4, 1, NULL) || nat(NT_GROUND, probe, 4, 1, &found)) return "the game did not run it (paused?)";
        if ((uint32_t)found && !gm_get(NAT_AT(r) + 16, &g, 4) && sane(g)) { ground = g; break; }
        gm_sleep(100);
    }
    for (int i = 0; i < 2; i++) {
        int r = drop_from(ent, at[0], at[1], ground, at[2] + UP[i]);
        if (r < 0) return "the game did not run it (paused?)";
        snprintf(msg, sizeof msg, "skydive: %d m %s", (int)UP[i], r ? "fell" : "stayed put");
        step(msg);
        if (r) { snprintf(msg, sizeof msg, "skydive from %d m! god mode is on", (int)UP[i]); return msg; }
    }
    int r = drop_from(ent, at[0], at[1], ground, ground + 120.0f);
    if (r < 0) return "the game did not run it (paused?)";
    step(r ? "skydive: reset to 120 m fell" : "skydive: reset to 120 m stayed put");
    if (r) return "was stuck, reset: skydive from 120 m! god mode is on";
    return set_pos(ent, at[0], at[1], ground + 1.0f) ? "the game did not run it (paused?)" : "could not make you fall, put you on the ground";
}

#define NSKY 20
typedef struct { uint64_t obj, ref[2]; uint32_t id; float from[3], last; int done; } Flyer;

/* some of them hang in the air after going up: keep pushing those down, and put back any that will not come */
static int land_them(Flyer *up, int n, const uint64_t me_ref[2], const float *me) {
    uint8_t e[0xa0];
    float at[3];
    for (int round = 0; round < 9; round++) {
        int left = 0;
        gm_sleep(600);
        for (int k = 0; k < n; k++) {
            Flyer *f = &up[k];
            if (f->done) continue;
            uint32_t now = 0;
            if (gm_get(f->obj, e, sizeof e)) return -1;
            memcpy(&now, e + 0x9c, 4);
            ent_pos(e, at);
            if (now != f->id || at[2] < f->from[2] + 1.5f) { f->done = 1; continue; }    /* gone, or down */
            int hanging = at[2] - f->last < 0.3f && f->last - at[2] < 0.3f;
            f->last = at[2];
            left++;
            if (!hanging) continue;
            uint64_t loose[3] = { f->ref[0], f->ref[1], 0 };
            uint64_t col[4] = { xy(at[0], at[1]), f32(f->from[2]), 0, 0 };
            uint64_t v[4] = { f->ref[0], f->ref[1], xy(0, 0), f32(-10.0f) };
            /* a body asleep in the air ignores being pushed, but wakes when shot: a small bang nobody sees or
               hears, next to it, does the same. Not close to you. */
            float x = at[0] - me[0], y = at[1] - me[1], z = at[2] - me[2];
            if (round % 2 && x * x + y * y + z * z > 64.0f) {
                uint64_t b[9] = { me_ref[0], me_ref[1], xy(at[0], at[1]), f32(at[2] + 0.5f), 4, f32(1.0f), 0, 1, f32(0.0f) };
                grace = 5;
                apply_god(1);
                if (nat(NT_EXPLODE, b, 9, 0, NULL)) return -1;
            }
            if (round == 8) { if (set_pos(f->ref, f->from[0], f->from[1], f->from[2] + 0.3f)) return -1; continue; }
            if (nat(NT_FREEZE, loose, 3, 0, NULL) || nat(NT_COLLISION, col, 4, 1, NULL) || nat(NT_SET_VELOCITY, v, 4, 0, NULL)) return -1;
        }
        if (!left) break;
        char line[64];
        snprintf(line, sizeof line, "npcsky: round %d, %d still up", round, left);
        step(line);
    }
    return 0;
}

/* write down who is off the ground around you, to compare with what is on the screen */
static const char *list_people(void) {
    static char msg[64];
    uint8_t e[0xa0];
    float me[3], at[3];
    uint64_t player = gm_u64(base_addr + D_PLAYER), pool = gm_u64(base_addr + D_PPOOL);
    if (!player || gm_get(player, e, sizeof e)) return "load your save first";
    ent_pos(e, me);
    uint64_t objects = pool ? gm_u64(pool) : 0, controls = pool ? gm_u64(pool + 0x20) : 0;
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), mask = gm_u32(pool + 0x28);
    if (!objects || !controls || !mask || stride < 0xa0 || stride > 0x10000 || !cap || cap > 8192) return "people list not readable";
    int near = 0, high = 0, close = 0;
    for (uint32_t i = 0; i < cap; i++) {
        if (~gm_u32(controls + 4ull * i) & mask) continue;
        uint64_t ped = objects + (uint64_t)i * stride;
        if (ped == player || gm_get(ped, e, sizeof e) || e[0x30] != 3) continue;
        ent_pos(e, at);
        float x = at[0] - me[0], y = at[1] - me[1];
        if (!(x * x + y * y < 3600.0f)) continue;
        near++;
        if (x * x + y * y < 900.0f) close++;
        if (!(at[2] - me[2] > 2.0f)) continue;
        if (high++ < 25) {
            char line[64];
            snprintf(line, sizeof line, "  up %d m, %d m away", (int)(at[2] - me[2]), (int)root(x * x + y * y));
            step(line);
        }
    }
    snprintf(msg, sizeof msg, "%d people near, %d within 30 m, %d off the ground", near, close, high);
    return msg;
}

/* everyone on foot within 30 m (at most 20 at a time) is thrown high up, the same way jump() does it to you */
static const char *npc_skydive(void) {
    Flyer up[NSKY];
    static char msg[64];
    uint8_t e[0xa0];
    float me[3], at[3];
    uint64_t player = gm_u64(base_addr + D_PLAYER), pool = gm_u64(base_addr + D_PPOOL);
    uint64_t mine[2], sitting[2];
    if (!player || who(mine, sitting) || gm_get(player, e, sizeof e)) return "load your save first";
    ent_pos(e, me);
    uint64_t objects = pool ? gm_u64(pool) : 0, controls = pool ? gm_u64(pool + 0x20) : 0;
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), mask = gm_u32(pool + 0x28);
    if (!objects || !controls || !mask || stride < 0xa0 || stride > 0x10000 || !cap || cap > 8192) return "people list not readable";
    int thrown = 0;
    for (uint32_t i = 0; i < cap && thrown < NSKY; i++) {
        if (~gm_u32(controls + 4ull * i) & mask) continue;
        uint64_t ped = objects + (uint64_t)i * stride;
        if (ped == player || gm_get(ped, e, sizeof e) || e[0x30] != 3) continue;
        uint32_t id;
        memcpy(&id, e + 0x9c, 4);
        if ((id & 0x1ffff) != i || (id & 0x3e0000) != 0x60000) continue;
        ent_pos(e, at);
        float x = at[0] - me[0], y = at[1] - me[1], z = at[2] - me[2];
        if (!(x * x + y * y < 900.0f && z > -30.0f && z < 80.0f)) continue;   /* high ones too: hanging from before */
        Call c;
        memset(&c, 0, sizeof c);
        c.fn = base_addr + FN_REFERENCE; c.a[0] = ped; c.a[1] = NAT_AT(r); c.a[2] = 2;
        c.flags = CALL_IF_CAR; c.a[5] = controls + 4ull * i; c.a[6] = mask; c.a[7] = id;
        uint64_t zero[2] = { 0, 0 }, ref[2], veh[2];
        if (gm_wr(NAT_AT(r), zero, 16) || run_calls(&c, 1, 1) || gm_get(NAT_AT(r), ref, 16)) return "the game did not run it (paused?)";
        if (!ref[0]) continue;
        uint64_t ask[3] = { ref[0], ref[1], 0 };
        if (nat(NT_GET_VEHICLE, ask, 3, 2, veh)) return "the game did not run it (paused?)";
        if (veh[0] | veh[1]) continue;                       /* leave drivers in their cars */
        uint64_t v[4] = { ref[0], ref[1], xy(0, 0), f32(30.0f) };
        if (set_pos(ref, at[0], at[1], at[2] + 1.5f) || nat(NT_SET_VELOCITY, v, 4, 0, NULL)) return "the game did not run it (paused?)";
        gm_sleep(30);                                        /* one kick does not always take */
        if (nat(NT_SET_VELOCITY, v, 4, 0, NULL)) return "the game did not run it (paused?)";
        /* one already hanging from before is well above you: the ground for it is about where you stand */
        up[thrown] = (Flyer){ ped, { ref[0], ref[1] }, id, { at[0], at[1], at[2] > me[2] + 3.0f ? me[2] : at[2] }, -100000.0f, 0 };
        thrown++;
    }
    if (land_them(up, thrown, mine, me)) return "the game did not run it (paused?)";
    snprintf(msg, sizeof msg, thrown == 1 ? "%d person skydiving" : "%d people skydiving", thrown);
    return msg;
}

/* the game's own grant: find the action's row, check it adds exactly this weapon, then run it in the game */
static const char *give_weapon(int which) {
    static char msg[96];
    const Weapon *w = &WEAPONS[which];
    uint64_t player = gm_u64(base_addr + D_PLAYER), table = gm_u64(base_addr + D_WG_TABLE), entries = 0, op = 0;
    uint16_t count = 0, n = 0;
    uint8_t row[24], o[48];
    if (!player) return "load your save first";
    if (!table || gm_get(base_addr + D_WG_COUNT, &count, 2) || !count || count > 8192) return "item table not ready";
    uint32_t lo = 0, hi = count, key = 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (gm_get(table + 24ull * mid, &key, 4)) return "item table not readable";
        if (key < w->action) lo = mid + 1; else hi = mid;
    }
    if (lo >= count || gm_get(table + 24ull * lo, row, sizeof row)) return "this weapon is not in the game's table";
    memcpy(&key, row, 4); memcpy(&entries, row + 8, 8); memcpy(&n, row + 16, 2);
    if (key != w->action || !entries || n != 1) return "this weapon is not in the game's table";
    if (gm_get(entries, &op, 8) || !op || gm_get(op, o, sizeof o)) return "grant action not readable";
    uint64_t vtable, predicate;
    uint32_t f[4];
    memcpy(&vtable, o, 8); memcpy(&predicate, o + 16, 8); memcpy(f, o + 24, 16);
    if (vtable != base_addr + D_WG_ADD_VTABLE || predicate || f[0] != w->direct || f[1] != w->preset || f[2] != w->kit
        || f[3] != w->quantity || o[40] != w->flags) return "grant action is different here, left alone";

    uint64_t a[8] = { base_addr, player, w->spec, w->action, op,
                      w->direct | ((uint64_t)w->preset << 32), w->kit | ((uint64_t)w->quantity << 32), w->flags };
    uint64_t r[7] = { 0 };
    if (nat(CAVE_RVA + CAVE_WEAPON_OFF, a, 8, 7, r)) return "the game did not run it (paused?)";
    if (r[0] == WG_ACCEPTED) snprintf(msg, sizeof msg, "%s given: check your weapon wheel", w->name);
    else snprintf(msg, sizeof msg, "%s: the game said no (%u)%s", w->name, (unsigned)r[0],
                  r[0] == WG_REJECTED ? ", no room or you have it" : "");
    return msg;
}

/* game pad bits, as the game keeps them */
#define PAD_CIRCLE 0x20
#define PAD_SQUARE 0x80
/* called with the buttons that just went down: the two toggles that react to the game's own jump and punch */
static void button_toggles(uint32_t pressed) {
    uint64_t ped[2], veh[2];
    float fwd[3];
    if (sjump_on && (pressed & PAD_SQUARE) && !who(ped, veh) && !(veh[0] | veh[1])
        && !gm_get(gm_u64(base_addr + D_PLAYER) + 0x50, fwd, 12)) {
        gm_sleep(200);                                      /* let the normal jump leave the ground first */
        uint64_t a[4] = { ped[0], ped[1], xy(7.0f * fwd[0], 7.0f * fwd[1]), f32(10.0f) };
        nat(NT_SET_VELOCITY, a, 4, 0, NULL);
    }
    if (punch_on && (pressed & PAD_CIRCLE)) {
        gm_sleep(250);                                      /* about when the fist lands */
        move_cars(PUNCH);
    }
}

/* flying car: while it is on and L3 is held, the car goes where it faces and climbs */
static void fly_step(void) {
    uint64_t ped[2], veh[2];
    float fwd[3];
    if (who(ped, veh) || !(veh[0] | veh[1]) || gm_get(gm_u64(base_addr + D_PLAYER) + 0x50, fwd, 12)) return;
    float len = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2];
    if (!(len > 0.5f && len < 1.5f)) return;
    uint64_t a[4] = { veh[0], veh[1], xy(30.0f * fwd[0], 30.0f * fwd[1]), f32(6.0f) };
    nat(NT_SET_VELOCITY, a, 4, 0, NULL);
}

static void apply_god(int on) {
    uint64_t ped[2], veh[2];
    if (who(ped, veh)) return;
    uint64_t a[3] = { ped[0], ped[1], (uint64_t)on };
    nat(NT_INVINCIBLE, a, 3, 0, NULL);
    if (veh[0] | veh[1]) { a[0] = veh[0]; a[1] = veh[1]; nat(NT_INVINCIBLE, a, 3, 0, NULL); }
}
/* ---- superman fly: on foot, hold L3 to fly where the camera looks, let go to hang in the air ---- */
#define SFLY_STEP 1.2f                                      /* metres per step, one step a frame: about 30 m/s */
#define SFLY_TRIM 0.15f                                     /* the camera looks a little down: that flies level */
#define SFLY_HOLD 6                                         /* ticks (about 0.3 s) before take-off, so L3 + D-pad stays clear */
static int sfly_held;
static float sfly_yaw;
static uint64_t sfly_player, sfly_ref[2];

/* compass heading in degrees of a flat vector (0 = +y, turning left); no libm, good to 0.3 degrees */
static float heading(float fx, float fy) {
    float x = fy, y = -fx, ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (!(ax + ay > 0.0001f)) return 0;
    float z = ax > ay ? ay / ax : ax / ay;
    float d = 45.0f * z - z * (z - 1.0f) * (14.02f + 3.80f * z);
    if (ay > ax) d = 90.0f - d;
    if (x < 0) d = 180.0f - d;
    return y < 0 ? -d : d;
}
/* where the camera looks: the frame the game is drawing (vi-lite's freecam starts from the same numbers) */
static int cam_forward(float *f) {
    if (gm_get(base_addr + D_CAM_FWD, f, 12)) return -1;
    float len = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
    return len > 0.9f && len < 1.1f ? 0 : -1;
}
/* one step of flight: the move carries the heading too. Nothing tilts the body: turning it looked like a backflip */
static int glide(const uint64_t *ent, const float *to, float yaw) {
    uint64_t a[8] = { ent[0], ent[1], xy(to[0], to[1]), f32(to[2]), f32(yaw < 0 ? yaw + 360.0f : yaw), 0, 0, 0 };
    return nat(NT_SET_COORDS, a, 8, 0, NULL);
}
static int pin(const uint64_t *ent, int on) {
    uint64_t a[3] = { ent[0], ent[1], (uint64_t)on };
    return nat(NT_FREEZE, a, 3, 0, NULL);
}
/* what flight sees, for the log: the raw camera numbers and where you are */
static void sfly_note(const char *what, const float *at) {
    float c[3] = { 0, 0, 0 };
    char line[128];
    int bad = gm_get(base_addr + D_CAM_FWD, c, 12);
    snprintf(line, sizeof line, "sfly: %s, cam %d %d %d%s, at %d %d %d", what, (int)(c[0] * 100), (int)(c[1] * 100), (int)(c[2] * 100),
             bad ? " (unreadable)" : "", (int)at[0], (int)at[1], (int)at[2]);
    step(line);
}
static int sfly_ticks;
/* the ground under x,y, looking down from `from`. 0 = found */
static int ground_at(float x, float y, float from, float *g) {
    uint64_t col[4] = { xy(x, y), f32(from), 0, 0 };
    uint64_t probe[4] = { xy(x, y), f32(from + 0.5f), 1, NAT_AT(r) + 16 };
    uint64_t found = 0;
    if (nat(NT_COLLISION, col, 4, 1, NULL) || nat(NT_GROUND, probe, 4, 1, &found)) return -1;
    return (uint32_t)found && !gm_get(NAT_AT(r) + 16, g, 4) && sane(*g) ? 0 : -1;    /* read before the next call */
}
/* let go of you, upright; a few seconds without damage so any height is safe */
static void sfly_drop(void) {
    if (!sfly_air) return;
    if (gm_u64(base_addr + D_PLAYER) != sfly_player) { sfly_air = 0; return; }
    if (pin(sfly_ref, 0)) return;
    sfly_air = 0;
    grace = 10;
    apply_god(1);
}
/* every tick while switched on. You are pinned in place and moved a step at a time: a push (velocity) does not lift
   someone standing, and gravity never gets a say this way */
static void sfly_step(uint32_t pad) {
    int held = (pad & 0x200) && !(pad & 0xf001);            /* L3 without the D-pad or L2 */
    uint64_t player = gm_u64(base_addr + D_PLAYER);
    if (player != sfly_player) { sfly_player = player; sfly_air = 0; }       /* another save or character */
    sfly_held = held ? sfly_held + 1 : 0;
    if (!held && sfly_air != 1) return;                     /* standing or hanging: nothing to do */
    if (!sfly_air && sfly_held < SFLY_HOLD) return;
    uint8_t e[0xa0];
    float at[3], cam[3], g;
    if (!player || gm_get(player, e, sizeof e)) return;
    ent_pos(e, at);
    if (!sfly_air) {                                        /* take off */
        uint64_t veh[2];
        if (who(sfly_ref, veh)) return;
        if (veh[0] | veh[1]) { if (sfly_held == SFLY_HOLD) sfly_note("in a vehicle", at); return; }
    }
    if (sfly_held == SFLY_HOLD) sfly_note(sfly_air ? "L3 again" : "take off", at);
    else if (held && !(++sfly_ticks % 10)) sfly_note("flying", at);
    else if (!held) sfly_note("let go", at);
    if (held) {
        if (cam_forward(cam)) return;
        float flat = root(cam[0] * cam[0] + cam[1] * cam[1]), up = cam[2] + SFLY_TRIM;
        if (flat > 0.05f) sfly_yaw = heading(cam[0], cam[1]);
        float to[3] = { at[0] + SFLY_STEP * cam[0], at[1] + SFLY_STEP * cam[1], at[2] + SFLY_STEP * up };
        if (!sfly_air) {
            if (pin(sfly_ref, 1)) return;
            to[0] = at[0]; to[1] = at[1]; to[2] = at[2] + 3.0f;              /* straight up first */
        } else if (up < 0 && !ground_at(to[0], to[1], at[2], &g) && to[2] < g + 1.2f) {
            to[2] = g + 1.2f;                                /* skim the ground, do not go under it */
        }
        sfly_air = 1;
        glide(sfly_ref, to, sfly_yaw);
    } else {                                                /* just let go */
        int near = !ground_at(at[0], at[1], at[2], &g) && at[2] - g < 4.0f;
        if (near) { if (!pin(sfly_ref, 0)) sfly_air = 0; return; }           /* land */
        sfly_air = 2;                                       /* hang where you are */
    }
}

static void apply_nowanted(void) {
    uint64_t player = gm_u64(base_addr + D_PLAYER);
    if (!player) return;
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + FN_WANTED_SET; c.a[0] = player; c.a[2] = 1; c.a[3] = 1; c.a[4] = 1;
    run_calls(&c, 1, 1);
}
/* about once a second: keep the switched-on toggles applied (a new ped or car needs it again) */
static void keep_toggles(void) {
    if (no_damage()) apply_god(1);                  /* super jump and super run: bumps and landings would hurt */
    if (grace && !--grace && !no_damage()) apply_god(0);
    if (nowanted_on) apply_nowanted();
    if (freeze_on) move_cars(FREEZE);
    if (tornado_on) move_cars(SPIN);
}

#ifdef HAVE_PEDS
/* ---- player model: make a ped of the model, then become it ---- */
static uint64_t model_orig, model_mine;                     /* the character you started as; the ped you are now */
static uint32_t model_orig_handle, model_mine_handle;       /* so a slot that was reused is not taken for them */
static char model_query[64];                                /* what was typed in the page's box */

/* the second code block goes in the first time it is needed; the installed cave is not touched */
static int ped_code_ready(void) {
    unsigned char now[sizeof PED_CODE];
    uint64_t at = base_addr + CAVE_RVA + PED_AT;
    if (gm_get(at, now, sizeof now)) return -1;
    if (!memcmp(now, PED_CODE, sizeof now)) return 0;
    for (unsigned i = 0; i < sizeof now; i++) if (now[i]) return -1;
    return gm_wr(at, PED_CODE, sizeof PED_CODE) || gm_get(at, now, sizeof now) || memcmp(now, PED_CODE, sizeof now) ? -1 : 0;
}
static int ped_step(uint32_t off, uint32_t locked) {
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + CAVE_RVA + PED_AT + off; c.a[0] = base_addr;
    return run_calls(&c, 1, locked);                        /* creating and switching run under the script lock */
}
/* the ped pool's handle for this ped, 0 when its slot no longer holds it */
static uint32_t ped_handle(uint64_t ped) {
    uint64_t pool = gm_u64(base_addr + D_PPOOL);
    if (!pool || !ped) return 0;
    uint64_t objects = gm_u64(pool), controls = gm_u64(pool + 0x20);
    uint32_t stride = gm_u32(pool + 8), cap = gm_u32(pool + 12), mask = gm_u32(pool + 0x28);
    uint32_t slot = gm_u32(ped + 0x9c) & 0x1ffff;
    if (!objects || !controls || !mask || slot >= cap || objects + (uint64_t)slot * stride != ped) return 0;
    uint32_t state = gm_u32(controls + 4ull * slot);
    return (state & mask) != mask ? 0 : (state & 0x7fe0000) | slot;
}

/* create a ped of this model beside you, dressed. NULL = made, at *made */
static const char *make_ped(uint64_t hash, uint32_t model, uint64_t *made) {
    uint8_t e[0xa0];
    float at[3];
    if (gm_get(gm_u64(base_addr + D_PLAYER), e, sizeof e)) return "load your save first";
    ent_pos(e, at);
    at[0] += 1.5f;
    PedArgs a;
    memset(&a, 0, sizeof a);
    a.hash = hash; a.index = model;
    memcpy(a.pos, at, sizeof a.pos);
    step("model: stream it");
    if (stream_model(model, hash) != SP_OK) { release_request(); return "the model did not load"; }
    const char *error = "the game did not run it (paused?)";
    step("model: ask for its clothes");
    if (gm_wr(BOX_AT(ped), &a, sizeof a) || ped_step(OFF_PED_TOKEN, 0) || gm_get(BOX_AT(ped), &a, sizeof a)) goto out;
    if (!(uint32_t)a.token_lo) { error = "no clothes for that model, not changed"; goto out; }
    int ready = 0;
    for (int i = 0; i < 200 && !ready; i++) {
        uint64_t ask[2] = { a.token_lo, a.token_hi }, r = 0;
        if (nat(NT_APP_READY, ask, 2, 1, &r)) goto drop;
        ready = r & 1;
        if (!ready) gm_sleep(30);
    }
    if (!ready) { error = "its clothes did not load"; goto drop; }
    step("model: create the person");
    error = "could not create that one";
    for (int i = 0; i < 10; i++) {
        if (ped_step(OFF_PED_MAKE, 1) || gm_get(BOX_AT(ped), &a, sizeof a)) break;
        if (a.result == PM_OK && a.target) { *made = a.target; error = NULL; break; }
        gm_sleep(50);
    }
drop:
    call1(FN_APP_RELEASE, BOX_AT(ped) + offsetof(PedArgs, token_lo), NULL);
out:
    release_request();
    return error;
}
/* switch to the ped at target. a->result: a PM_ code, 0 if the game did not run it */
static void become(uint64_t target, PedArgs *a) {
    memset(a, 0, sizeof *a);
    a->target = target;
    step("model: become it");
    for (int i = 0; i < 5; i++) {                            /* a ped made a moment ago may not have all its parts yet */
        a->result = 0;
        if (gm_wr(BOX_AT(ped), a, sizeof *a) || ped_step(OFF_PED_BECOME, 1) || gm_get(BOX_AT(ped), a, sizeof *a)) { a->result = 0; return; }
        if (a->result <= PM_UNFIT) break;
        gm_sleep(100);
    }
    if (a->result == PM_OK) { grace = 5; apply_god(1); }      /* a new ped: god mode goes on again */
}

/* remove a person this made: the call DELETE_PED ends in, without its "script owns it" test (the native alone does
   nothing to these, as with cheat-spawned cars). Never your own character, never whoever you are now. */
static void delete_ped(uint64_t ped) {
    uint32_t handle = ped_handle(ped);
    if (!handle || ped == model_orig || ped == gm_u64(base_addr + D_PLAYER)) return;
    uint64_t pool = gm_u64(base_addr + D_PPOOL);
    Call c;
    memset(&c, 0, sizeof c);
    c.fn = base_addr + FN_PED_REMOVE; c.a[0] = ped;
    c.flags = CALL_IF_CAR;                                  /* only if the slot still holds this one (any entity) */
    c.a[5] = gm_u64(pool + 0x20) + 4ull * (handle & 0x1ffff); c.a[6] = gm_u32(pool + 0x28); c.a[7] = gm_u32(ped + 0x9c);
    step("model: remove the one left behind");
    run_calls(&c, 1, 1);
}

static const char *change_model(int which) {
    static char msg[112];
    uint64_t ped[2], veh[2], made = 0;
    uint32_t model = 0;
    uint64_t player = gm_u64(base_addr + D_PLAYER);
    if (!player || who(ped, veh)) return "load your save first";
    if (veh[0] | veh[1]) return "get out of the car first";
    if (PEDS[which].risky == 1) return "birds crash the game, not allowed";
    if (PEDS[which].risky == 2) return "Jason and Lucia cannot be made this way: use BodySwap";
    if (model_lookup(PEDS[which].hash, &model)) return "this game does not have that model";
    if (ped_code_ready()) return "code space is in use: restart the game";
    uint32_t handle = ped_handle(player);
    if (!handle) return "cannot remember your character, not changed";
    if (!model_orig || player != model_mine || handle != model_mine_handle) {
        model_orig = model_mine = player;
        model_orig_handle = model_mine_handle = handle;
    }
    const char *error = make_ped(PEDS[which].hash, model, &made);
    if (error) return error;
    PedArgs a;
    int was_me = player == model_orig;
    become(made, &a);
    if (a.result == PM_OK) {
        model_mine = made;
        model_mine_handle = ped_handle(made);
        if (was_me) {                                        /* your character waits there: unhurt, and not running off */
            uint64_t safe[3] = { a.old_ref[0], a.old_ref[1], 1 };
            nat(NT_INVINCIBLE, safe, 3, 0, NULL);
            pin(a.old_ref, 1);
        } else {
            delete_ped(player);                              /* the model you were */
        }
        snprintf(msg, sizeof msg, "you are now: %s", PEDS[which].name);
    } else if (a.result > PM_UNFIT) {
        delete_ped(made);
        snprintf(msg, sizeof msg, "%s cannot be played (part %u missing), not changed", PEDS[which].name, a.result - PM_UNFIT);
    } else {
        delete_ped(made);
        snprintf(msg, sizeof msg, "%s: the game would not switch", PEDS[which].name);
    }
    return msg;
}

static const char *restore_model(void) {
    uint64_t player = gm_u64(base_addr + D_PLAYER), mine[2], veh[2];
    uint8_t e[0xa0];
    float at[3];
    if (!player || who(mine, veh)) return "load your save first";
    if (!model_orig) return "you have not changed yet";
    if (player == model_orig && ped_handle(player) == model_orig_handle) return "you are already yourself";
    if (veh[0] | veh[1]) return "get out of the car first";
    if (ped_handle(model_orig) != model_orig_handle) return "your character is gone: reload your save";
    if (ped_code_ready() || gm_get(player, e, sizeof e)) return "the game did not run it (paused?)";
    ent_pos(e, at);
    int made_by_us = player == model_mine && ped_handle(player) == model_mine_handle;
    PedArgs a;
    become(model_orig, &a);
    if (a.result != PM_OK) return "the game would not switch: reload your save";
    model_mine = model_orig;
    model_mine_handle = model_orig_handle;
    pin(a.ref, 0);
    if (made_by_us) delete_ped(player);
    set_pos(a.ref, at[0], at[1], at[2]);                     /* bring your character to where you were */
    return "back to your own character";
}

/* what was typed: a hex hash, or part of a name. -1 = not in the list */
static int find_ped(const char *q) {
    uint64_t hash = 0;
    int digits = 0, len = (int)strlen(q);
    const char *p = q + (q[0] == '0' && (q[1] | 32) == 'x' ? 2 : 0);
    for (; *p; p++, digits++) {
        int c = *p | 32;
        if (*p >= '0' && *p <= '9') hash = hash * 16 + (uint64_t)(*p - '0');
        else if (c >= 'a' && c <= 'f') hash = hash * 16 + (uint64_t)(c - 'a' + 10);
        else break;
    }
    if (!*p && digits >= 7 && digits <= 16) {
        for (int i = 0; i < (int)NPEDS; i++) if (PEDS[i].hash == hash) return i;
        return -1;
    }
    if (len < 3) return -1;
    for (int exact = 1; exact >= 0; exact--)
        for (int i = 0; i < (int)NPEDS; i++)
            for (const char *n = PEDS[i].name; *n; n++) {
                int k = 0;
                while (k < len && n[k] && (n[k] | 32) == (q[k] | 32)) k++;
                if (k == len && (!exact || (n == PEDS[i].name && !n[k]))) return i;
                if (exact) break;
            }
    return -1;
}

#endif /* HAVE_PEDS */

/* one action by name, for both the controller and the web page. Returns what to tell the user. */
static const char *do_action(const char *name, int arg) {
    static char msg[160];
    snprintf(msg, sizeof msg, "action: %s %d", name, arg);
    step(msg);
    if (!strcmp(name, "teleport") || !strcmp(name, "back") || !strcmp(name, "place") || !strcmp(name, "skydive") || !strcmp(name, "jump")
        || !strcmp(name, "model") || !strcmp(name, "find") || !strcmp(name, "restore"))
        sfly_drop();                                        /* not while pinned in the air */
    if (!strcmp(name, "sfly")) {
        if (sfly_on) sfly_drop();
        sfly_on = !sfly_on;
        apply_god(no_damage());
        float none[3] = { 0, 0, 0 };
        sfly_note(sfly_on ? "switched on" : "switched off", none);
        return sfly_on ? "superman fly on" : "superman fly off";
    }
#ifdef HAVE_PEDS
    if (!strcmp(name, "model") && arg >= 0 && arg < (int)NPEDS) return change_model(arg);
    if (!strcmp(name, "find")) {
        int i = find_ped(model_query);
        return i < 0 ? "no model with that name or hash" : change_model(i);
    }
    if (!strcmp(name, "restore")) return restore_model();
#endif
    if (!strcmp(name, "spawn") && arg >= 0 && arg < (int)NCARS) {
        spawn_ahead = CARS[arg].ahead; spawn_lift = CARS[arg].lift;
        int r = spawn_car(CARS[arg].hash);
        snprintf(msg, sizeof msg, "%s: %s", CARS[arg].name, SP_TEXT[r]);
        return msg;
    }
    if (!strcmp(name, "teleport")) return teleport_waypoint();
    if (!strcmp(name, "fix")) return fix_car();
    if (!strcmp(name, "boost")) return boost();
    if (!strcmp(name, "jump")) return jump();
    if (!strcmp(name, "despawn")) return despawn();
    if (!strcmp(name, "npcsky")) return npc_skydive();
    if (!strcmp(name, "people")) { const char *m = list_people(); step(m); return m; }
    if (!strcmp(name, "push")) return move_cars(PUSH);
    if (!strcmp(name, "pull")) return move_cars(PULL);
    if (!strcmp(name, "freeze")) return freeze_toggle();
    if (!strcmp(name, "skydive")) return skydive();
    if (!strcmp(name, "explode")) {
        grace = 5;
        apply_god(1);
        return move_cars(BLOW);
    }
    if (!strcmp(name, "tornado")) {
        tornado_on = !tornado_on;
        apply_god(no_damage());
        return tornado_on ? "tornado on" : "tornado off";
    }
    if (!strcmp(name, "shield")) {
        shield_on = !shield_on;
        return shield_on ? "force field on" : "force field off";
    }
    if (!strcmp(name, "gun") && arg >= 0 && arg < (int)NWEAPONS) return give_weapon(arg);
    if (!strcmp(name, "srun")) {
        srun_on = !srun_on;
        apply_god(no_damage());
        return srun_on ? "super run on" : "super run off";
    }
    if (!strcmp(name, "save")) return save_spot();
    if (!strcmp(name, "back"))
        return spot_set ? teleport_to(spot[0], spot[1], spot[2], 1, "back at your saved place") : "save a place first";
    if (!strcmp(name, "place") && arg >= 0 && arg < (int)NPLACES)
        return teleport_to(PLACES[arg].x, PLACES[arg].y, PLACES[arg].z, 1, "there");
    if (!strcmp(name, "sjump")) {
        sjump_on = !sjump_on;
        apply_god(no_damage());
        return sjump_on ? "super jump on" : "super jump off";
    }
    if (!strcmp(name, "punch")) {
        punch_on = !punch_on;
        return punch_on ? "super punch on" : "super punch off";
    }
    if (!strcmp(name, "god")) {
        god_on = !god_on;
        apply_god(no_damage());
        return god_on ? "god mode on" : "god mode off";
    }
    if (!strcmp(name, "fly")) {
        fly_on = !fly_on;
        return fly_on ? "flying car on" : "flying car off";
    }
    if (!strcmp(name, "wanted")) {
        nowanted_on = !nowanted_on;
        if (nowanted_on) apply_nowanted();
        return nowanted_on ? "never wanted on" : "never wanted off";
    }
    return "unknown action";
}
