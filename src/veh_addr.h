/* made by gen_veh.py */
#include <stdint.h>
#define CAVE_RVA 0x8eca400
#define HOOK_RVA 0x6b98eb0
#define CAVE_STR "0x8eca400"
#define HOOK_BACK_STR "0x6b98eb6"
#define TEXT_END 0x8ec92ccu
#define VT_SET_MATRIX 0x178
#define FN_LOCK 0x1040u
#define FN_UNLOCK 0xff0u
#define FN_SPAWN 0x52565b0u
#define FN_REQUEST 0x1e9b2e0u
#define FN_READY_A 0x613c50u
#define FN_READY_B 0x625110u
#define FN_RELEASE 0x1c70fa0u
#define FN_PHYSICS 0x1183190u
#define FN_PHYSICS_SYNC 0x118ef30u
#define FN_WG_COMPONENT 0x1a43bc0u
#define FN_WG_LOOKUP 0x422700u
#define FN_WG_READY 0x1f9a420u
#define FN_WG_ALLOC 0x207f4e0u
#define FN_WG_ADD 0x2e07f20u
#define FN_WG_SUBMIT 0x1d4e7b0u
#define FN_WG_RESOLVE 0x2dbccf0u
#define FN_REFERENCE 0x740400u
#define FN_WANTED_SET 0x528e540u
#define FN_VEH_CLEANUP 0x2c746c0u
#define FN_DELETE_LATER 0x2707b70u
#define FN_APP_CREATE 0x3042620u
#define FN_APP_START 0x1e9ac40u
#define FN_APP_RELEASE 0x2c3cbc0u
#define FN_PED_CREATE 0x5289fe0u
#define FN_PED_INIT 0x89e4f0u
#define FN_PED_REQUEST_RELEASE 0x1772d40u
#define FN_TYPE_COMP 0x13740u
#define FN_PLAYER_COMP 0x10520u
#define FN_TASK_COMP 0x64cbd0u
#define FN_APPEAR_COMP 0x5b6f0u
#define FN_VEHICLE_COMP 0x10480u
#define FN_RESOLVE 0x5c6ca0u
#define FN_CHANGE 0x6b99480u
#define NT_APP_READY 0x6acff50u
#define FN_PED_REMOVE 0x1201ed0u
#define NT_PLAYER_PED_ID 0x6b98eb0u
#define NT_SET_COORDS 0x6a96a20u
#define NT_GET_VEHICLE 0x6a10cc0u
#define NT_INVINCIBLE 0x6a85440u
#define NT_FIX_VEHICLE 0x6cb0e90u
#define NT_SET_VELOCITY 0x6a82dd0u
#define NT_COLLISION 0x6bec880u
#define NT_GROUND 0x6c8f880u
#define NT_FREEZE 0x6a937f0u
#define NT_ENGINE 0x6cb6720u
#define NT_EXPLODE 0x6a763a0u
#define D_PLAYER 0xdbf8000u
#define D_VPOOL 0xe6b5c30u
#define D_PPOOL 0xdc092b0u
#define D_CAM_FWD 0xd7427c0u
#define D_LOCK 0xe5d3610u
#define D_PAD 0xdf7fce0u
#define D_WAYPOINT 0xaeec338u
#define D_STREAM_CTX 0xcb801f0u
#define D_ARCHETYPES 0xe47df00u
#define D_LAST_VEHICLE 0xa6affccu
#define D_WG_MANAGER 0xdbf7ff8u
#define D_WG_SERVICES 0xdc092c0u
#define D_WG_TABLE 0xc2823f8u
#define D_WG_COUNT 0xc282400u
#define D_WG_ADD_VTABLE 0xa28bb70u
#define D_WG_FAIL 0xd6b1ca0u
#define D_BOX 0xe6e1e00u
#define BOX_MAGIC 0x56454831u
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
#define CAVE_WEAPON_OFF 0x1e0u
