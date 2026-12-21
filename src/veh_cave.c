/* Code cave for GTA VI 01.003.001 (PPSA01547): run a short list of the game's functions on the script thread.
   It knows nothing about cars: the payload decides what to call, so new features need no more cave space
   (the one exception is weapon_give.h, which must run as one piece).
   Runs from a jump at the start of PLAYER_PED_ID. Same idea as the mailbox and batch stub in
   firmanjml/gta6-web-menu. The game's code is execute-only: no constants may be read from this section. */
#include <stdint.h>
#include "veh_addr.h"
typedef uint64_t u64;
typedef uint32_t u32;

__asm__(".section .text.entry,\"ax\"\n.globl cave_entry\ncave_entry:\n"
        "  push %rdi\n  push %rsi\n  push %rdx\n  push %rcx\n  push %r8\n  push %r9\n  push %rax\n  push %r10\n  push %r11\n"
        "  lea cave_entry(%rip), %rdi\n  sub $" CAVE_STR ", %rdi\n  call box_run\n"
        "  pop %r11\n  pop %r10\n  pop %rax\n  pop %r9\n  pop %r8\n  pop %rcx\n  pop %rdx\n  pop %rsi\n  pop %rdi\n"
        "  push %rbp\n  mov %rsp, %rbp\n  push %r15\n"                     /* the six displaced bytes */
        "  .byte 0xe9\n  .long (" HOOK_BACK_STR " - " CAVE_STR ") - (. + 4 - cave_entry)\n"
        ".text\n");

typedef u64 (*Fn8)(u64, u64, u64, u64, u64, u64, u64, u64);
typedef void (*Fn1)(u64);

__attribute__((used)) void box_run(u64 base) {
    volatile Box *b = (volatile Box *)(base + D_BOX);
    if (b->magic != BOX_MAGIC) return;
    b->seen++;
    if (!b->go) return;
    if (__sync_lock_test_and_set(&b->busy, 1)) return;      /* also stops our own calls coming back in here */
    if (b->go) {
        u32 n = b->ncalls, locked = b->lock;
        if (n <= MAX_CALLS) {
            u64 r = 0;
            if (locked) ((Fn1)(base + FN_LOCK))(base + D_LOCK);
            for (u32 i = 0; i < n; i++) {
                volatile Call *c = &b->call[i];
                u64 first = (c->flags & CALL_A0_PREV) ? r : c->a[0];
                if ((c->flags & CALL_SKIP_NULL) && !first) continue;
                /* the payload picked the car frames ago: it may have been removed since */
                if ((c->flags & CALL_IF_CAR) && ((*(volatile u32 *)c->a[5] & (u32)c->a[6]) != (u32)c->a[6]
                                                 || *(volatile u32 *)(first + 0x9c) != (u32)c->a[7])) continue;
                r = ((Fn8)c->fn)(first, c->a[1], c->a[2], c->a[3], c->a[4], c->a[5], c->a[6], c->a[7]);
                c->ret = r;
            }
            if (locked) ((Fn1)(base + FN_UNLOCK))(base + D_LOCK);
        }
        b->go = 0;
        b->done++;
    }
    __sync_lock_release(&b->busy);
}

#include "weapon_give.h"
