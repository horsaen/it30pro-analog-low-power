/* Stand-ins for the firmware, so patch/ui.c runs on a computer (test/host.c). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct obj {
    const char *kind;
    struct obj *parent;
    struct obj *ud;                            /* at 0x10, where the firmware's LVGL keeps user data */
    int align, dx, dy, w, h, flags;
    unsigned style[0x80];
    char text[32];
    struct obj *kids[64];
    int nkids;
    void (*cb[4])(void *);
    int cb_code[4], ncb;
};
extern unsigned char host_ram[0x2000];
extern unsigned char host_ccm[0x200];
extern struct obj *host_obj[0x800];
void *host_fn(unsigned addr);
#define RAM8(a)  (*((a) >= 0x20000000 ? &host_ram[(a) - 0x20000000] : &host_ccm[(a) - 0x1000FE00]))
#define OBJ(a)   (host_obj[((a) - 0x20000000) >> 2])
#define S16(p, at) (*(short *)((unsigned char *)(p) + (at)))
#define FW(a, ret, ...) ((ret (*)(__VA_ARGS__))host_fn(a))
#define OWN (&host_own)
#ifndef NO_BOUNCE
#define GAME (&host_game)
#endif
#define NOW host_now
