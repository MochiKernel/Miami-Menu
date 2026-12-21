/* Give one weapon through the game's own inventory grant, on the script thread. Included by veh_cave.c.
   From firmanjml/gta6-web-menu tools/stub/weapon_give.c (their terms: credit 0x6162 and XeMo, keep public, do not sell), with the addresses of
   01.003.001. args: base, expected player, weapon spec, grant action, operation pointer, direct|preset, kit|quantity,
   flags.  ret: status, item, transaction, failure sentinel, actual player, inventory, identity. */
typedef unsigned char u8;
typedef struct { u64 *args, *ret; u32 nargs, nret; } Ctx;

__attribute__((used)) void weapon_give(Ctx *ctx) {
    u64 *a=ctx->args,*r=ctx->ret,base=a[0];
    ((void (*)(u64))(base+FN_LOCK))(base+D_LOCK);
    u64 player=*(u64 *)(base+D_PLAYER),comp=0,inv=0;
    u32 item=(u32)a[2],action=(u32)a[3],fail=*(u32 *)(base+D_WG_FAIL),out=fail;
    r[0]=WG_CHANGED_PLAYER; r[1]=item; r[2]=fail; r[3]=fail; r[4]=player; r[5]=0; r[6]=0;
    if (!player || player!=a[1]) goto done;
    u32 id=*(u32 *)(player+0x9c);
    r[0]=WG_BAD_PED;
    if (*(u8 *)(player+0x30)!=3 || (id&0x3e0000)!=0x60000 || (id&0x1ffff)==0x1ffff) goto done;
    comp=((u64 (*)(u32))(base+FN_WG_COMPONENT))(id);
    r[0]=WG_NO_INVENTORY;
    if (!comp || (*(u64 *)(comp+8)&~15ULL)!=player || !(inv=*(u64 *)(comp+0x18))) goto done;
    r[5]=inv; r[0]=WG_INVALID_INVENTORY;
    r[6]=*(u32 *)(inv+8);
    u64 manager=*(u64 *)(base+D_WG_MANAGER);
    if (!manager || ((u64 (*)(u64,u32))(base+FN_WG_LOOKUP))(manager,*(u32 *)(inv+8))!=inv) goto done;
    r[0]=WG_NOT_READY;
    u64 view=*(u64 *)(inv+0x10);
    if (!view || !*(u64 *)(view+0x70) || !((u8 (*)(u64))(base+FN_WG_READY))(base+D_WG_SERVICES)) goto done;
    r[0]=WG_UNKNOWN_ITEM;
    u64 table=*(u64 *)(base+D_WG_TABLE);
    u32 count=*(unsigned short *)(base+D_WG_COUNT); /* engine count is u16, not adjacent metadata */
    if (!table || !item || !count || count>8192) goto done;
    u32 lo=0,hi=count;
    while (lo<hi) {
        u32 mid=lo+(hi-lo)/2;
        if (*(u32 *)(table+mid*24ULL)<action) lo=mid+1; else hi=mid;
    }
    if (lo>=count || *(u32 *)(table+lo*24ULL)!=action || !*(u64 *)(table+lo*24ULL+8) || *(unsigned short *)(table+lo*24ULL+16)!=1) goto done;
    r[0]=WG_WRONG_ACTION;
    u64 op=**(u64 **)(table+lo*24ULL+8),spec=0;
    if (!op || op!=a[4] || *(u64 *)op!=base+D_WG_ADD_VTABLE || *(u64 *)(op+16) ||
        *(u64 *)(op+24)!=a[5] || *(u64 *)(op+32)!=a[6] || *(u8 *)(op+40)!=(u8)a[7]) goto done;
    spec=((u64 (*)(u64))(base+FN_WG_RESOLVE))(op);
    if (!spec || *(u32 *)(spec+0x1c)!=item) goto done;
    r[0]=WG_REJECTED;
    u64 transaction=((u64 (*)(u64,u8,u32,u32))(base+FN_WG_ALLOC))(inv,0,WG_DEFAULT,0);
    if (!transaction) goto done;
    u64 state[4]={0};
    ((void (*)(u64,u64,u64,void *,u64,u8,u32))(base+FN_WG_ADD))
        (op,player,0,state,transaction,0,WG_DEFAULT);
    ((void (*)(u32 *,u64,u64 *))(base+FN_WG_SUBMIT))(&out,inv,&transaction);
    r[2]=out; r[4]=*(u64 *)(base+D_PLAYER);
    r[0]=r[4]!=player ? WG_CHANGED_PLAYER : out==fail ? WG_REJECTED : WG_ACCEPTED;
done:
    ((void (*)(u64))(base+FN_UNLOCK))(base+D_LOCK);
}
