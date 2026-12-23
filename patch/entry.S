@ The patch's entry points.
@
@ Everything with a calling convention of its own lives here; what the screen
@ shows and does is in ui.c. The stock addresses come from models/<image>.h.
@
@ The seven jumps this starts with are what the patched firmware reaches:
@
@   +0   band    in place of the distance band's drawer, at its one call
@   +4   read    in place of LVGL's encoder input, which carries SET (a pointer)
@   +8   up      in place of the wheel's two handlers, at their one call each
@   +12  down
@   +16  load    in place of the settings unpacker, at its call in the start-up loader
@   +20  pack    in place of the settings packer, at its calls in the save
@                trigger and in the saver
@   +24  menu    in place of what the MENU key does, at the key scan's one jump to it

#ifndef STOCK_UP_CHAIN
#define STOCK_UP_CHAIN STOCK_UP
#endif
#ifndef STOCK_DOWN_CHAIN
#define STOCK_DOWN_CHAIN STOCK_DOWN
#endif
#ifndef STOCK_UNPACK_CHAIN
#define STOCK_UNPACK_CHAIN STOCK_UNPACK
#endif

    .syntax unified
    .thumb
    .section .entry, "ax"

    .global _entries, band, read, up, down, load, pack
#ifndef NO_BOUNCE
    .global menu
#endif
    .thumb_func
_entries:
    b.w     band
    b.w     read
    b.w     up
    b.w     down
    b.w     load
    b.w     pack
#ifndef NO_BOUNCE
    b.w     menu
#endif

@ The band: ours when c_band says so, else the stock drawer, untouched.
    .thumb_func
band:
    push    {r3, lr}
    bl      c_band
    pop     {r3, lr}
    cbnz    r0, 1f
    ldr     r12, =STOCK_DRAWER + 1
    bx      r12
1:  bx      lr

@ The input read: the stock routine first, then ours with the record it filled
@ and SET as it was before.
    .thumb_func
read:
    push    {r4, r5, r6, lr}
    mov     r4, r1
    ldr     r5, =A_SET_KEY
    ldrb    r5, [r5]
    ldr     r12, =STOCK_READ + 1
    blx     r12
    mov     r0, r4
    mov     r1, r5
    bl      c_read
    pop     {r4, r5, r6, pc}

@ The wheel: c_dial takes the step when our screen is up, else the stock
@ handler runs with its argument (the click count in r0) as it came.
    .thumb_func
up:
    push    {r0, lr}
    movs    r0, #1
    bl      c_dial
    mov     r1, r0
    pop     {r0, lr}
    cbnz    r1, 9f
    ldr     r12, =STOCK_UP_CHAIN + 1
    bx      r12
    .thumb_func
down:
    push    {r0, lr}
    mov     r0, #-1
    bl      c_dial
    mov     r1, r0
    pop     {r0, lr}
    cbnz    r1, 9f
    ldr     r12, =STOCK_DOWN_CHAIN + 1
    bx      r12
9:  bx      lr

#ifndef NO_BOUNCE
@ MENU: out of the game when c_menu says it was for us, else what it always does.
    .thumb_func
menu:
    push    {r3, lr}
    bl      c_menu
    pop     {r3, lr}
    cbnz    r0, 1f
    ldr     r12, =STOCK_MENU + 1
    bx      r12
1:  bx      lr
#endif

@ Start-up: either call STOCK_UNPACK then c_load, or (when hooked at Test7's
@ post-unpack tail jump) run c_load then jump to STOCK_UNPACK_TAIL.
    .thumb_func
load:
#ifdef STOCK_UNPACK_TAIL
    push    {r0-r3, lr}
    bl      c_load
    pop     {r0-r3, lr}
    ldr     r12, =STOCK_UNPACK_TAIL + 1
    bx      r12
#else
    push    {r4, lr}
    ldr     r12, =STOCK_UNPACK + 1
    blx     r12
    bl      c_load
    pop     {r4, pc}
#endif

@ Saving: the firmware packs its settings as ever, then c_pack adds our bits.
    .thumb_func
pack:
    push    {r4, lr}
    mov     r4, r0
    ldr     r12, =STOCK_PACK + 1
    blx     r12
    mov     r0, r4
    bl      c_pack
    pop     {r4, pc}

    .ltorg
