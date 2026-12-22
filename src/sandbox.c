/* Miami-Menu: phone-controlled sandbox for GTA VI 01.003.001 (PPSA01547 or PPSA38500, same executable). Send it while the game is running with a save loaded.
   Phone: http://<console ip>:8890 (same network, no PIN): god mode, never wanted, super jump / punch / run, skydive, superman fly,
   player model, teleport and places, weapons, your car, cars around you, chaos, and the vehicle spawner.
   Controller: L3 + D-pad Up spawns the chosen vehicle, L3 + D-pad Down picks the next, L3 + L2 + D-pad Up teleports to the waypoint,
   R2 + L3 boosts (driving), L2 + L3 + D-pad Down despawns what this run spawned; hold L3 for flying car / superman fly when on.
   Do not load it in the same game session as BodySwap (both use the same spot). Closing the game removes it. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include "veh_addr.h"
#include "veh_cave.h"
#include "cars.h"
typedef struct { char pad[45]; char msg[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
int sceKernelGetAppInfo(pid_t pid, void *info);
static int notify_rc;                                 /* what the last notification call returned */
static void notify(const char *m) {
    notify_t n; memset(&n, 0, sizeof n); snprintf(n.msg, sizeof n.msg, "Sandbox: %s", m);
    notify_rc = sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}
#include "proc.h"

static uint64_t base_addr;
static int gm_rd(uint64_t addr, void *out, size_t n) { return phys_rw(addr, out, n, 0); }
static int gm_wr(uint64_t addr, const void *in, size_t n) { return phys_rw(addr, (void *)in, n, 1); }
static void gm_sleep(unsigned ms) { usleep(ms * 1000); }
#include "veh_logic.h"
#include "sandbox_logic.h"
#include "web.h"

static FILE *L;
static void lg(const char *fmt, ...) {
    va_list a; va_start(a, fmt); vfprintf(L, fmt, a); va_end(a); fputc('\n', L); fflush(L);
}
static void trace_line(const char *s) { lg("%s", s); }
static int stop(const char *why) { lg("stopped: %s", why); notify(why); fclose(L); return 1; }

static int web_open(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(8890); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) { close(s); return -1; }
    return s;
}
/* wait up to wait_us; serve one request if a phone is asking */
static void web_poll(int s, int wait_us) {
    static char req[2048], resp[14336];
    fd_set r; struct timeval t = { 0, wait_us };
    FD_ZERO(&r);
    if (s >= 0) FD_SET(s, &r);
    if (select(s + 1, &r, NULL, NULL, &t) <= 0 || s < 0) return;
    int c = accept(s, NULL, NULL), one = 1;
    if (c < 0) return;
    struct timeval wait = { 0, 500000 };
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
    setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
    ssize_t n = recv(c, req, sizeof req - 1, 0);
    if (n > 0) {
        req[n] = 0;
        size_t len = web_handle(req, resp, sizeof resp);
        if (len) send(c, resp, len, 0);
        if (!strncmp(req, "POST ", 5)) lg("web: %.40s", req);
    }
    close(c);
}
static void say_address(void) {
    struct ifaddrs *list, *i;
    char ip[INET_ADDRSTRLEN], msg[96];
    if (getifaddrs(&list)) return;
    for (i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        struct sockaddr_in *a = (struct sockaddr_in *)i->ifa_addr;
        if (ntohl(a->sin_addr.s_addr) >> 24 == 127 || !inet_ntop(AF_INET, &a->sin_addr, ip, sizeof ip)) continue;
        snprintf(msg, sizeof msg, "on your phone open http://%s:8890", ip);
        lg("%s", msg);
        notify(msg);
        break;
    }
    freeifaddrs(list);
}

int main(void) {
    static const uint8_t site[8] = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56 };
    mkdir("/data/vi-lite", 0777);
    L = fopen("/data/vi-lite/sandbox.log", "a");
    if (!L) return 1;
    int sock = socket(AF_INET, SOCK_DGRAM, 0);                     /* one copy at a time */
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(47994); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (sock < 0 || bind(sock, (struct sockaddr *)&a, sizeof a)) return stop("already running");
    if (ftruncate(fileno(L), 0)) lg("(old log kept)");
    pid_t pid = find_gta();
    if (pid <= 0) return stop("GTA VI is not running");
    base_addr = eboot_base(pid);
    if (!base_addr || !(g_cr3 = proc_cr3(pid))) return stop("cannot reach the game");

    for (unsigned i = 0; i < sizeof SIGS / sizeof SIGS[0]; i++) {
        uint8_t cur[16];
        if (gm_rd(base_addr + SIGS[i].rva, cur, 16) || memcmp(cur, SIGS[i].b, 16)) {
            lg("%s differs at %x", SIGS[i].name, SIGS[i].rva);
            return stop("wrong game version, nothing changed");
        }
    }
    uint8_t jmp[8], cur[8], cave[sizeof CAVE_CODE], back[sizeof CAVE_CODE];
    int32_t rel = (int32_t)(CAVE_RVA - (HOOK_RVA + 5));
    memcpy(jmp, site, 8); jmp[0] = 0xe9; memcpy(jmp + 1, &rel, 4); jmp[5] = 0x90;
    if (gm_rd(base_addr + HOOK_RVA, cur, 8) || gm_rd(base_addr + CAVE_RVA, cave, sizeof cave)) return stop("cannot read the game");
    int hooked = !memcmp(cur, jmp, 8), empty = 1;
    for (unsigned i = 0; i < sizeof cave; i++) if (cave[i]) empty = 0;
    if (!hooked && memcmp(cur, site, 8)) return stop("another patch is there, nothing changed");
    if (hooked && memcmp(cave, CAVE_CODE, sizeof cave))
        return stop("BodySwap or an older copy is loaded: restart the game");
    if (!hooked && !empty && memcmp(cave, CAVE_CODE, 16)) return stop("code space is in use, nothing changed");

    if (!hooked) {
        Box box;
        if (gm_rd(base_addr + D_BOX, &box, sizeof box)) return stop("cannot read the game");
        for (unsigned i = 0; i < sizeof box && box.magic != BOX_MAGIC; i++)
            if (((uint8_t *)&box)[i]) return stop("data space is in use, restart the game");
        memset(&box, 0, sizeof box); box.magic = BOX_MAGIC;
        if (gm_wr(base_addr + D_BOX, &box, sizeof box)) return stop("write failed");
        if (gm_wr(base_addr + CAVE_RVA, CAVE_CODE, sizeof CAVE_CODE) ||
            gm_rd(base_addr + CAVE_RVA, back, sizeof back) || memcmp(back, CAVE_CODE, sizeof back)) return stop("code write failed");
        if (gm_wr(base_addr + HOOK_RVA, jmp, 8) || gm_rd(base_addr + HOOK_RVA, cur, 8) || memcmp(cur, jmp, 8)) return stop("hook write failed");
    }
    lg("installed (base %llx, %s)", (unsigned long long)base_addr, hooked ? "was already in" : "new");
    load_spot();
    sp_trace = trace_line;
    notify("ready: L3 + D-pad Up spawns a car, L3 + D-pad Down changes it");
    lg("notification: %x", (unsigned)notify_rc);
    int web = web_open();
    if (web < 0) lg("web page not available"); else say_address();

    uint32_t was = 0;
    int car = 0, ticks = 0, logged = 0;
    for (;;) {
        web_poll(web, sfly_air == 1 ? 1000 : 50000);    /* no dawdling in flight */
        if (++ticks % 100 == 0 && find_gta() != pid) break;
        if (ticks % 20 == 0) keep_toggles();
        if (shield_on && ticks % 8 == 0) move_cars(SHIELD);
        uint32_t pad = gm_u32(base_addr + D_PAD);
        int up = (pad & 0x1000) && !(was & 0x1000), down = (pad & 0x4000) && !(was & 0x4000);
        uint32_t pressed = pad & ~was;
        if ((sjump_on || punch_on) && (pressed & (PAD_SQUARE | PAD_CIRCLE))) {
            if (logged < 20) { lg("pad %x", pressed); logged++; }        /* to check the button bits on the console */
            button_toggles(pressed);
        }
        was = pad;
        if ((pressed & 0x200) && (pad & 2)) do_action("boost", 0);        /* R2 + L3: boost while driving (does nothing on foot) */
        if (srun_on && (pad & PAD_CROSS)) run_step();
        if (sfly_on) sfly_step(pad);
        if (!(pad & 0x200)) continue;
        if (fly_on && !(pad & 0x5000)) fly_step();              /* L3 held, no D-pad */
        if (down && (pad & 1)) {                              /* L2 + L3 + D-pad Down */
            notify(do_action("despawn", 0));
            was = gm_u32(base_addr + D_PAD);
        } else if (down) {
            car = (car + 1) % (int)NCARS;
            notify(CARS[car].name);
        } else if (up) {
            const char *msg = do_action((pad & 1) ? "teleport" : (pad & 2) ? "boost" : "spawn", car);
            lg("%s (hook ran %u times)", msg, gm_u32(BOX_AT(seen)));
            notify(msg);
            was = gm_u32(base_addr + D_PAD);                 /* presses made while it ran do not count */
        }
    }
    lg("game closed");
    fclose(L);
    return 0;
}
