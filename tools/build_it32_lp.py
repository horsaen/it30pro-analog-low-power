#!/usr/bin/env python3
"""Build a combined Godox iT32 V1.18 firmware with:
  - godox-low-power-firmware's Gr mode (16 groups, Modeling Lamp, Gr Link/Zoom,
    All-Shoot, Step 1/128..1/512 + 0.1/0.3, X5N 16-group, X5S Sony clamp,
    low-power safety guards, without Presets)
  - it30pro-analog's standalone M-mode exposure/distance calculator expanded to 1/512,
    without Bounce, using stock uncompressed 24 px and 33 px fonts.

Requires zig (e.g. 0.17.1) on PATH or via ZIG=/path/to/zig, and the pinned
godox-low-power-firmware Test5 base input image in:
  godox-low-power-firmware/sony-zh/Test7/source/Test5.input
"""

import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
GODOX_LP = HERE / "godox-low-power-firmware"
BASE_INPUT = GODOX_LP / "sony-zh/Test7/source/Test5.input"
BASE_SHA256 = "61f33733caf01e46c1c7ee20a8820a485fff694ddbaa5720cd4c6308ffa7d6f6"

BASE = 0x0800C000
APP_END = BASE + 0xA0000
SEAL = 0xE1000
MAGIC = bytes.fromhex("aa55669977882233")

# Low-power safety guards (from godox-low-power-firmware/sony-zh/hooks.S & diagnostics/it32.S)
GUARDS_S = r"""
.syntax unified
.cpu cortex-m4
.thumb

.section .text.guard, "ax", %progbits
.global guard
.thumb_func
guard:
    ldrh.w  r0, [r11]
    cbnz    r0, 1f
    b.w     cleanup
1:
    str.w   r9, [r6, #24]
    b.w     gate_resume

.section .text.normal, "ax", %progbits
.global normal
.thumb_func
normal:
    cmp     r3, #100
    bhi     2f
    strb    r3, [r6]
    ldrh.w  r0, [r2, r3, lsl #1]
    b.w     post
2:
    movs    r0, #0
    b.w     post

.section .text.aux1, "ax", %progbits
.global aux1
.thumb_func
aux1:
    rsb.w   r0, r0, #80
    bic.w   r0, r0, r0, asr #31
    b.w     return1

.section .text.aux2, "ax", %progbits
.global aux2
.thumb_func
aux2:
    rsb.w   r0, r0, #80
    bic.w   r0, r0, r0, asr #31
    b.w     return2

.section .text.hss, "ax", %progbits
.global hss
.thumb_func
hss:
    rsb.w   r0, r0, #100
    bic.w   r0, r0, r0, asr #31
    b.w     return3

.section .text.aux_guard, "ax", %progbits
.global aux_guard
.thumb_func
aux_guard:
    ldrh.w  r0, [r11]
    cbz     r0, 3f
    b.w     original_aux
3:
    b.w     cleanup

.section .text.lp_draw_post, "ax", %progbits
.global lp_draw_post
.thumb_func
lp_draw_post:
    push    {r0-r3, lr}
    bl      c_analog_active
    cmp     r0, #0
    pop     {r0-r3, lr}
    bne     4f
    b.w     test7_draw_post
4:
    b.w     stock_draw_post

.section .text.lp_touch, "ax", %progbits
.global lp_touch
.thumb_func
lp_touch:
    push    {r0-r3, lr}
    bl      c_analog_active
    cmp     r0, #0
    pop     {r0-r3, lr}
    bne     5f
    b.w     test7_touch
5:
    ldr     r0, [r4]
    ldr     r0, [r0, #16]
    b.w     stock_touch_resume

.section .text.lp_load_step, "ax", %progbits
.global lp_load_step
.thumb_func
lp_load_step:
    push    {lr}
    bl      stock_load_step
    and     r1, r0, #3
    cmp     r1, #3
    itt     eq
    biceq   r0, r0, #3
    orreq   r0, r0, #2
    pop     {pc}

.section .text.lp_choose_step, "ax", %progbits
.global lp_choose_step
.thumb_func
lp_choose_step:
    cbz     r0, 6f
    cmp     r1, #2
    it      gt
    movgt   r1, #2
6:
    b.w     stock_choose_step

.section .text.lp_free_paper, "ax", %progbits
.global lp_free_paper
.thumb_func
lp_free_paper:
    cbz     r4, 9f
    push    {r0-r3, lr}
    bl      c_analog_free
    pop     {r0-r3, lr}
9:
    b.w     stock_0809d698

.section .text.lp_lamp_rect, "ax", %progbits
.global lp_lamp_rect
.thumb_func
lp_lamp_rect:
    cmp     r1, #16
    bgt     1f
    movw    r2, #0xfce9
    movt    r2, #0x1000
    ldrb    r2, [r2, #1]
    subs    r2, r1, r2
    movs    r3, #70
    muls    r2, r2, r3
    adds    r2, r2, #32
    movs    r3, #0
    strh    r3, [r0]
    movw    r3, #313
    strh    r3, [r0, #4]
    strh    r2, [r0, #2]
    adds    r2, r2, #68
    strh    r2, [r0, #6]
    bx      lr
1:
    movs    r3, #0
    strh    r3, [r0]
    movw    r3, #319
    strh    r3, [r0, #4]
    movs    r2, #0
    strh    r2, [r0, #2]
    movs    r2, #30
    strh    r2, [r0, #6]
    bx      lr

.section .text.lp_lamp_hit, "ax", %progbits
.global lp_lamp_hit
.thumb_func
lp_lamp_hit:
    subs    r1, r1, #32
    cmp     r1, #140
    bhs     9f
    movs    r3, #70
    udiv    r1, r1, r3
    ldrb    r0, [r2, #1]
    adds    r0, r0, r1
    cmp     r0, #17
    blo     8f
9:
    movs    r0, #0xff
8:
    bx      lr

.section .text.lp_lamp_swipe_up, "ax", %progbits
.global lp_lamp_swipe_up
.thumb_func
lp_lamp_swipe_up:
    ldrb    r0, [r7]
    cbz     r0, 1f
    @ Reset drag anchor y_start += dy so each 28px step scrolls exactly 1 row!
    ldrsh.w r2, [r7, #0x13]
    add     r2, r2, r6
    strh.w  r2, [r7, #0x13]
    ldrb    r1, [r7, #1]
    cmp     r1, #15
    bhs     2f
    adds    r1, r1, #1
    strb    r1, [r7, #1]
    @ Keep focus within [scroll_idx, scroll_idx + 1]
    ldrb    r2, [r7, #2]
    cmp     r2, r1
    it      lt
    strblt  r1, [r7, #2]
    bl      lamp_redraw
2:
    b.w     lamp_swipe_done
1:
    b.w     lamp_swipe_up_mode0

.section .text.lp_lamp_swipe_dn, "ax", %progbits
.global lp_lamp_swipe_dn
.thumb_func
lp_lamp_swipe_dn:
    ldrb    r0, [r7]
    cbz     r0, 1f
    @ Reset drag anchor y_start += dy so each 28px step scrolls exactly 1 row!
    ldrsh.w r2, [r7, #0x13]
    add     r2, r2, r6
    strh.w  r2, [r7, #0x13]
    ldrb    r1, [r7, #1]
    cbz     r1, 2f
    subs    r1, r1, #1
    strb    r1, [r7, #1]
    @ Keep focus within [scroll_idx, scroll_idx + 1]
    ldrb    r2, [r7, #2]
    adds    r3, r1, #1
    cmp     r2, r3
    it      gt
    strbgt  r3, [r7, #2]
    bl      lamp_redraw
2:
    b.w     lamp_swipe_done
1:
    b.w     lamp_swipe_dn_mode0

.section .text.lp_lamp_wheel, "ax", %progbits
.global lp_lamp_wheel
.thumb_func
lp_lamp_wheel:
    ldrb    r1, [r4, #-2]       @ state->mode
    cmp     r1, #1
    bne     9f
    cbz     r0, 8f
    ldrb    r2, [r4]            @ focus (0..16 or 21)
    ldrb    r3, [r4, #-1]       @ scroll_idx (0..15)
    cmp     r0, #0
    blt     2f
    @ wheel > 0 (move down: 21 -> 0 -> 1 -> ... -> 16)
    cmp     r2, #16
    bhi     1f
    adds    r2, r2, #1
    cmp     r2, #16
    it      gt
    movgt   r2, #16
    b       3f
1:
    movs    r2, #0
    b       3f
2:
    @ wheel < 0 (move up: 16 -> ... -> 0 -> 21)
    cbz     r2, 4f
    cmp     r2, #16
    bhi     5f
    subs    r2, r2, #1
    b       3f
4:
    movs    r2, #21
    movs    r3, #0
    b       6f
5:
    movs    r2, #21
    movs    r3, #0
    b       6f
3:
    cmp     r2, r3
    it      lt
    movlt   r3, r2
    adds    r1, r3, #1
    cmp     r2, r1
    it      gt
    subgt   r3, r2, #1
6:
    cmp     r3, #15
    it      gt
    movgt   r3, #15
    strb    r3, [r4, #-1]
    strb    r2, [r4]
8:
    b.w     lamp_wheel_redraw
9:
    cmp     r0, #0
    mov     r8, r0
    b.w     lamp_wheel_mode0

.section .text.lp_lamp_fill, "ax", %progbits
.global lp_lamp_fill
.thumb_func
lp_lamp_fill:
    str     r7, [sp, #8]
    subs    r0, r5, #10
    it      mi
    movmi   r0, #0
    movs    r1, #214
    muls    r0, r0, r1
    movs    r1, #90
    sdiv    r0, r0, r1
    b.w     lamp_fill_resume

.section .text.lp_lamp_drag, "ax", %progbits
.global lp_lamp_drag
.thumb_func
lp_lamp_drag:
    movs    r2, #90
    muls    r2, r5, r2
    movs    r3, #214
    sdiv    r2, r2, r3
    ldrb    r1, [r7, #0x15]
    b.w     lamp_drag_resume

.section .text.lp_lamp_val_x, "ax", %progbits
.global lp_lamp_val_x
.thumb_func
lp_lamp_val_x:
    addw    r1, r1, #306
    addw    r6, r6, #246
    b.w     lamp_val_x_resume

.section .text.lp_lamp_scrollbar, "ax", %progbits
.global lp_lamp_scrollbar
.thumb_func
lp_lamp_scrollbar:
    beq     1f
    b.w     lamp_loop_top
1:
    push    {r0-r4, lr}
    sub     sp, #8
    ldr     r4, [sp, #0x34]     @ [caller sp + 0x14] = lv_draw_ctx_t*
    @ Track: x=316..318, y=34..168
    movw    r0, #316
    strh    r0, [sp]
    movs    r0, #34
    strh    r0, [sp, #2]
    movw    r0, #318
    strh    r0, [sp, #4]
    movs    r0, #168
    strh    r0, [sp, #6]
    mov     r0, r4
    mov     r1, sp
    movw    r2, #0x2104
    movs    r3, #1
    bl      lamp_fill_rect
    @ Thumb: y1 = 34 + scroll_idx * 118 / 15, y2 = y1 + 16
    movw    r0, #0xfce9
    movt    r0, #0x1000
    ldrb    r0, [r0, #1]
    movs    r1, #118
    muls    r0, r0, r1
    movs    r1, #15
    udiv    r0, r0, r1
    adds    r0, r0, #34
    strh    r0, [sp, #2]
    adds    r0, r0, #16
    strh    r0, [sp, #6]
    mov     r0, r4
    mov     r1, sp
    movw    r2, #0xce79
    movs    r3, #1
    bl      lamp_fill_rect
    add     sp, #8
    pop     {r0-r4, lr}
    b.w     lamp_draw_done

.section .text.lp_lamp_touch_route, "ax", %progbits
.global lp_lamp_touch_route
.thumb_func
lp_lamp_touch_route:
    @ r0 = dx, r1 = dy, r2 = state (0x1000fce9), r3 = hit item (0..16 or 0x15..0xff)
    @ Compute |dx| -> ip, |dy| -> r12? Keep r0, r1, r2, r3 intact!
    push    {r4, r5}
    mov     r4, r0
    cmp     r4, #0
    it      lt
    rsblt   r4, r4, #0          @ r4 = |dx|
    mov     r5, r1
    cmp     r5, #0
    it      lt
    rsblt   r5, r5, #0          @ r5 = |dy|
    cmp     r5, r4
    bhi     1f                  @ |dy| > |dx| -> ALWAYS scroll list (vertical)
    @ |dx| >= |dy| -> horizontal slider drag if touching a group row (0..16)
    cmp     r3, #16
    bhi     2f
    pop     {r4, r5}
    b.w     lamp_touch_slider
1:
    @ Vertical: classify as up/down list scroll in 0x0808fada
    mov     r3, r4
    mov     ip, r5
    pop     {r4, r5}
    b.w     lamp_touch_vscroll
2:
    pop     {r4, r5}
    b.w     lamp_touch_done

.section .text.lp_lock_card_tap, "ax", %progbits
.global lp_lock_card_tap
.thumb_func
lp_lock_card_tap:
    bl      lock_toggle_fn
    b.w     drawer_tap_done

.section .text.lp_lock_or_stock, "ax", %progbits
.global lp_lock_or_stock
.thumb_func
lp_lock_or_stock:
    cmp     r0, #3
    bne     1f
    b.w     lock_toggle_fn
1:
    b.w     stock_080a3aca

.section .text.lp_txrx_wide, "ax", %progbits
.global lp_txrx_wide
.thumb_func
lp_txrx_wide:
    movw    r0, #300
    str     r0, [sp]
    strd    r7, r6, [sp, #4]
    movs    r3, #0xf3
    movs    r2, #0x0a
    b.w     txrx_wide_resume

.section .text.lp_lamp_knob, "ax", %progbits
.global lp_lamp_knob
.thumb_func
lp_lamp_knob:
    subs    r0, r1, #6
    strh.w  r0, [sp, #0x20]
    sub.w   r0, r7, #14
    strh.w  r0, [sp, #0x22]
    adds    r0, r1, #6
    strh.w  r0, [sp, #0x24]
    add.w   r0, r7, #14
    strh.w  r0, [sp, #0x26]
    b.w     lamp_knob_resume
"""

X5N_HOOKS = (
    (0x08006EF2, bytes.fromhex("00f0d1fd"), "ext16_pogo_acked"),
    (0x08007216, bytes.fromhex("01f06ffa"), "ext16_lookup"),
    (0x08007396, bytes.fromhex("704b2e33"), "rx_buf_mid"),
    (0x0800742C, bytes.fromhex("4a4d2e35"), "rx_buf_last"),
    (0x08007DE6, bytes.fromhex("1b4b0022"), "ext16_pogo_overlay"),
    (0x08007ECA, bytes.fromhex("e02b78d0"), "ext16_dispatch"),
)


def branch(pc, target, link=False):
    offset = target - (pc + 4)
    if offset & 1 or not -(1 << 24) <= offset < (1 << 24):
        raise ValueError(f"Thumb branch out of range at {pc:#010x} to {target:#010x}")
    sign = (offset >> 24) & 1
    j1 = 1 ^ sign ^ ((offset >> 23) & 1)
    j2 = 1 ^ sign ^ ((offset >> 22) & 1)
    return (0xF000 | (sign << 10) | ((offset >> 12) & 0x3FF)).to_bytes(2, "little") + (
        (0xD000 if link else 0x9000) | (j1 << 13) | (j2 << 11) | ((offset >> 1) & 0x7FF)
    ).to_bytes(2, "little")


def iter_sections(blob):
    shoff, = struct.unpack_from("<I", blob, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", blob, 46)
    sections = [struct.unpack_from("<10I", blob, shoff + shentsize * i) for i in range(shnum)]
    strtab = blob[sections[shstrndx][4] : sections[shstrndx][4] + sections[shstrndx][5]]
    for sec in sections:
        name = strtab[sec[0] : strtab.index(0, sec[0])].decode("ascii", errors="replace")
        yield name, sec, blob[sec[4] : sec[4] + sec[5]]


def read_elf(blob):
    payloads, symbols = {}, {}
    for name, sec, data in iter_sections(blob):
        sh_type, sh_flags, sh_addr, _, sh_size, sh_link, _, _, sh_entsize = sec[1:]
        if sh_size and (sh_flags & 2):
            if sh_flags & 1:
                raise ValueError(f"Unexpected writable SHF_ALLOC section {name} ({sh_size} B)")
            if sh_type != 1:
                raise ValueError(f"Unexpected section type {sh_type} for {name}")
            payloads[sh_addr] = data
        if name == ".symtab":
            all_secs = list(iter_sections(blob))
            str_data = all_secs[sh_link][2]
            for off in range(0, len(data), sh_entsize):
                st_name, st_value, _, st_info, _, st_shndx = struct.unpack_from("<IIIBBH", data, off)
                if st_name and st_shndx != 0 and (st_info >> 4) in (1, 2) and (st_info & 0xF) in (0, 1, 2):
                    sym = str_data[st_name : str_data.index(0, st_name)].decode("ascii")
                    symbols[sym] = st_value & ~1
    return payloads, symbols


def decode_font_lz(v):
    out = bytearray()
    i = 0
    while v[i]:
        k = v[i]
        i += 1
        if k < 128:
            out.extend(v[i : i + k])
            i += k
        else:
            for _ in range(k - 125):
                out.append(out[-v[i]])
            i += 1
    assert i + 1 == len(v)
    return bytes(out)


def find_zig():
    zig = os.environ.get("ZIG") or os.environ.get("IT32_ZIG") or shutil.which("zig")
    if not zig:
        sys.exit("zig not found on PATH (or set ZIG=/path/to/zig)")
    return zig


def patch_x5n(out, orig, zig):
    x5n_src = GODOX_LP / "sony-zh/master-ui/x5_ext16.S"
    with tempfile.TemporaryDirectory() as td:
        obj = Path(td) / "x5_ext16.o"
        subprocess.run(
            [zig, "cc", "-target", "thumb-freestanding-eabi", "-mcpu=cortex_m0",
             "-mthumb", "-c", str(x5n_src), "-o", str(obj)],
            check=True,
        )
        raw = obj.read_bytes()
    text = None
    for name, _, data in iter_sections(raw):
        if name in (".rel.text", ".rela.text"):
            raise RuntimeError("Unexpected X5N relocation")
        if name == ".text":
            text = data
    assert text is not None
    origin, rom_base, slice_off = 0x08006EF0, 0x08002000, 0xA0000
    for addr, expected, label in X5N_HOOKS:
        off = slice_off + (addr - rom_base)
        assert orig[off : off + 4] == expected, f"X5N {label} mismatch at {addr:#x}"
        out[off : off + 4] = text[addr - origin : addr - origin + 4]
    cave = text[0x08009400 - origin :]
    cave_off = slice_off + (0x08009400 - rom_base)
    assert len(cave) <= 0xC00 and orig[cave_off : cave_off + len(cave)] == b"\xff" * len(cave)
    out[cave_off : cave_off + len(cave)] = cave


def patch_x5s_sony_clamp(out, orig):
    slice_off, rom_base = 0xC1000, 0x08002000
    hook_va, cave_va, divmod_va = 0x0800A264, 0x0800BE50, 0x080022D8
    hook_off = slice_off + (hook_va - rom_base)
    cave_off = slice_off + (cave_va - rom_base)
    tramp = bytes.fromhex("502800d95020014b1847c046") + struct.pack("<I", divmod_va | 1)
    assert orig[hook_off : hook_off + 4] == branch(hook_va, divmod_va, True)
    assert orig[cave_off : cave_off + len(tramp)] == b"\xff" * len(tramp)
    out[hook_off : hook_off + 4] = branch(hook_va, cave_va, True)
    out[cave_off : cave_off + len(tramp)] = tramp


def load_header(path):
    text = path.read_text()
    return {k: int(v, 16) for k, v in re.findall(r"#define\s+(\w+)\s+0x([0-9A-Fa-f]+)", text)}


def build(stop=6, iso_thirds=6, output=None, verify_only=False):
    if not BASE_INPUT.exists():
        sys.exit(f"Missing Test5 input image: {BASE_INPUT}")
    orig = BASE_INPUT.read_bytes()
    if hashlib.sha256(orig).hexdigest() != BASE_SHA256:
        sys.exit(f"Unexpected SHA-256 for {BASE_INPUT}")

    zig = find_zig()
    h = load_header(HERE / "models/iT32_V1.18_lp.h")
    out = bytearray(orig)
    edits = []

    def write(a, b, label, expected=None):
        off = a - BASE
        end = off + len(b)
        assert 0 <= off < end <= 0xA0000, f"{label} out of range at {a:#x}"
        if expected is not None:
            assert orig[off:end] == expected, f"{label} at {a:#x}: got {orig[off:end].hex()}, expected {expected.hex()}"
        for lo, hi, prev in edits:
            if off < hi and end > lo:
                raise RuntimeError(f"{label} at {a:#x} overlaps {prev}")
        edits.append((off, end, label))
        out[off:end] = b

    pool = []

    def add_pool(a, b, label):
        a = (a + 3) & ~3
        if b - a >= 32:
            assert all(b <= l or a >= r for l, r, _ in pool), f"Pool overlap {label}"
            pool.append((a, b, label))

    # 1. Existing >=32 B 0xFF runs in [0x0800C000..0x080AC000] (fonts stay 100% uncompressed stock)
    i = 0
    while i < 0xA0000:
        if orig[i] == 0xFF:
            j = i
            while j < 0xA0000 and orig[j] == 0xFF:
                j += 1
            if j - i >= 32:
                add_pool(BASE + i, BASE + j, "ff")
            i = j
        else:
            i += 1

    # 2. Remove Preset UI/dialog/strip/handler and reclaim its flash regions
    write(0x08015D32, branch(0x08015D32, 0x08015D26), "preset card tap -> return",
          bytes.fromhex("79f0e5bf"))
    write(0x0808DCB6, bytes.fromhex("704700bf"), "All-Shoot sync skip preset_handler",
          bytes.fromhex("11f0f5bf"))
    write(0x080A08CE, bytes.fromhex("00bf00bf"), "drawer skip preset_strip_ensure",
          bytes.fromhex("fff7c5fb"))
    write(0x080A0902, bytes.fromhex("00bf00bf"), "All-Shoot skip preset_strip_cancel",
          bytes.fromhex("fff76ffe"))
    write(0x080A0936, bytes.fromhex("00bf00bf"), "All-Shoot skip preset_handler",
          bytes.fromhex("fff7b5f9"))
    write(0x08090EB6, bytes.fromhex("704700bf"), "preset_open stub",
          bytes.fromhex("fff7a3b8"))
    write(0x08015BF0, branch(0x08015BF0, 0x08061B6C, True), "drawer hide skip preset_strip",
          bytes.fromhex("8af0f6fc"))
    write(0x0803E11C, branch(0x0803E11C, 0x0809725C), "drawer del skip preset_strip",
          bytes.fromhex("62f05aba"))
    write(0x0808EAA2, branch(0x0808EAA2, 0x080A26A8), "key up skip preset_strip",
          bytes.fromhex("11f099bd"))
    write(0x0808EAAC, branch(0x0808EAAC, 0x080A26AC), "key down skip preset_strip",
          bytes.fromhex("11f096bd"))
    write(0x080963B0, branch(0x080963B0, 0x0808C960), "touch skip preset_dialog",
          bytes.fromhex("faf7e0b8"))
    write(0x08096572, branch(0x08096572, 0x0808BD3A), "enc skip preset_dialog",
          bytes.fromhex("faf73bba"))
    write(0x0809FCA4, bytes.fromhex("00207047"), "preset_handler stub",
          bytes.fromhex("08f016bd"))
    write(0x0808FE70, bytes.fromhex("00bf00bf"), "preset card never clickable",
          branch(0x0808FE70, 0x0804B792, True))

    add_pool(0x08090000, 0x08090E80, "reclaimed preset_dialog")
    add_pool(0x08091460, 0x08092374, "reclaimed preset_glyphs")
    add_pool(0x080A0060, 0x080A0706, "reclaimed preset_strip")
    add_pool(0x080A86D4, 0x080A8C58, "reclaimed preset_handler")

    # 3. Cap Gr mode and Step menu at 1/512 (90 tenths; never 1/1024)
    # All active_cap() sites: sub #0x65 / cmn #0x1f / cmp #0xe1 / movlo #0x64 -> #0x5b / #0x15 / #0xeb / #0x5a
    cap_patches = [
        (0x0809FAB4, "a0f16501c9b2e12938bf6420", "a0f15b01c9b2eb2938bf5a20"),
        (0x080A3070, "a2f16503dbb2d0e91960e12b38bf6422", "a2f15b03dbb2d0e91960eb2b38bf5a22"),
        (0x080A311C, "a3f16506f6b2d0e90340e12e38bf6423", "a3f15b06f6b2d0e90340eb2e38bf5a23"),
        (0x080A31BA, "38bf6421", "38bf5a21"),
        (0x080A31EE, "38bf6421", "38bf5a21"),
        (0x080A3270, "38bf6421", "38bf5a21"),
        (0x080A330E, "a2f1650717f11f0f38bf6422", "a2f15b0717f1150f38bf5a22"),
        (0x080A38A8, "a0f1650111f11f0f38bf6420", "a0f15b0111f1150f38bf5a20"),
        (0x080A441C, "a6f1650010f11f0f38bf6426", "a6f15b0010f1150f38bf5a26"),
        (0x080A58F8, "a1f16502d2b2e12a0ceb000292f87e7138bf6421", "a1f15b02d2b2eb2a0ceb000292f87e7138bf5a21"),
        (0x080A5BA2, "a4f1650010f11f0fc8ebc80009eb8000d0f8f86938bf6424", "a4f15b0010f1150fc8ebc80009eb8000d0f8f86938bf5a24"),
        (0x080A73E6, "a3f1650616f11f0f49f69a16c1f6991638bf6423", "a3f15b0616f1150f49f69a16c1f6991638bf5a23"),
        (0x080A7462, "a4f1650111f11f0f9af8be1038bf6424", "a4f15b0111f1150f9af8be1038bf5a24"),
        (0x080A76C4, "a2f1650111f11f0f38bf6422", "a2f15b0111f1150f38bf5a22"),
        (0x080A9D22, "a1f16502d2b2e12a38bf6421", "a1f15b02d2b2eb2a38bf5a21"),
        (0x080AA0DC, "a3f1650212f11f0f49f69a1238bf6423", "a3f15b0212f1150f49f69a1238bf5a23"),
        (0x080AA806, "a0f16501c9b2e12938bf6420", "a0f15b01c9b2eb2938bf5a20"),
        (0x080AAF9A, "a1f1650212f11f0f", "a1f15b0212f1150f"),
        (0x08094D6E, "aef16502c2f2000cc1f20000d2b26e1d00254f46e12a38bf4ff0640e",
                     "aef15b02c2f2000cc1f20000d2b26e1d00254f46eb2a38bf4ff05a0e"),
    ]
    for va, exp_hex, new_hex in cap_patches:
        write(va, bytes.fromhex(new_hex), f"active_cap 1/512 @ {va:#x}", bytes.fromhex(exp_hex))
    write(0x080A3666, bytes.fromhex("0620"), "default empty step -> 1/512", bytes.fromhex("0720"))
    write(0x080A4704, bytes.fromhex("032e"), "draw_step hide 1/1024", bytes.fromhex("042e"))
    write(0x080A63CE, bytes.fromhex("0329"), "update_step ignore 1/1024", bytes.fromhex("0429"))

    # Make Gr group list finite (no infinite wheel wrap or infinite touch scroll loop)
    write(0x080483D2, bytes.fromhex("41f00401"), "lv_group_create wrap=0", bytes.fromhex("41f00c01"))
    write(0x080A263E, bytes.fromhex("00207047"), "Gr disable wheel wrap", bytes.fromhex("10b5a6f7"))
    write(0x080A28EE, bytes.fromhex("00207047"), "Gr disable infinite scroll", bytes.fromhex("88b17949"))

    # Restore stock padlock card (+0xf4, glyph U+E6B0) in place of Link, keep Preset (+0x54)
    # completely deleted, and center TX/RX (+0x74) as a full-width card (x=10..310, y=0xf3)
    # above All-Shoot OFF & Step (y=0x144).
    write(0x0801614A, bytes.fromhex("9ca1"), "point lock card label at U+E6B0 padlock glyph",
          bytes.fromhex("94a1"))
    write(0x08016150, branch(0x08016150, 0x0804AB8C, True), "draw padlock glyph U+E6B0 on lock card",
          bytes.fromhex("8df075fe"))
    write(0x080162D6, branch(0x080162D6, 0x0801633A), "skip Preset card creation",
          bytes.fromhex("cdf80080"))
    # Skip lv_obj_clear_flag, lv_group_add_obj, and lv_obj_add_event_cb on deleted Preset (+0x54) only
    write(0x08016452, bytes.fromhex("00bf" * 5), "skip clear_flag on deleted Preset card",
          bytes.fromhex("40f20441606d35f031fe"))
    write(0x080164A2, bytes.fromhex("00bf" * 3), "skip group_add on deleted Preset card",
          bytes.fromhex("606d32f0b2f8"))
    write(0x080164F8, bytes.fromhex("00bf" * 6), "skip event_cb on deleted Preset card",
          bytes.fromhex("00231a462349606d35f0f6f8"))
    # Skip adding deleted Preset (+0x54) to drawer focus groups (keep padlock +0xf4!)
    write(0x0803E10C, bytes.fromhex("00bf" * 4), "skip focus_group add 1 for deleted Preset",
          bytes.fromhex("696d206852f0d3fe"))
    write(0x0803E09E, bytes.fromhex("00bf" * 4), "skip focus_group add 2 for deleted Preset",
          bytes.fromhex("616d28680af045f9"))
    # Skip updating deleted Preset (+0x54) and Link overwrite (+0xf4) in drawer refresh
    write(0x0803B306, bytes.fromhex("00bf00bf"), "skip refresh for deleted Preset card",
          bytes.fromhex("daf723fe"))
    write(0x0803B3CC, bytes.fromhex("00bf00bf"), "keep padlock glyph (skip Link overwrite on refresh)",
          bytes.fromhex("68f037fd"))
    # Disable Link card updater completely so padlock (+0xf4) keeps its stock U+E6B0 icon everywhere
    write(0x080A3E3E, bytes.fromhex("704700bf"), "disable Link updater (keep padlock icon)",
          bytes.fromhex("70b541f6"))

    # Revert Chinese boot splash overlay ('固件改编-汪洋') to stock splash
    write(0x0802D6F2, branch(0x0802D6F2, 0x0805B6F4, True), "splash 1 -> stock",
          branch(0x0802D6F2, 0x080A1C88, True))
    write(0x0805756C, branch(0x0805756C, 0x0805B6F4, True), "splash 2 -> stock",
          branch(0x0805756C, 0x080A1C88, True))
    write(0x080A1D38, bytes.fromhex("4ae000bf"), "skip boot Chinese overlay",
          bytes.fromhex("0020a1f7"))

    # Modeling lamp level screen: single scrollable list (no pages) of Gr-flash-sized rows
    # (320x68, 2 visible at a time across scroll_idx 0..15 for all 17 groups M, A-F, 0-9).
    write(0x0808B854, bytes.fromhex("4978401a0228002038bf0120704700bf"), "lamp page_ok window 2",
          bytes.fromhex("46f26762c6f2666250fb02f082104978"))
    write(0x0808BAE8, bytes.fromhex("4978401a02280cd311e000bf00bf00bf"), "lamp vis_ok window 2",
          bytes.fromhex("46f26760c6f2666054fb00f082104978"))
    write(0x0808B96E, bytes.fromhex("1520704700bf00bf"), "lamp top bar full-width back",
          bytes.fromhex("a028152028bf0130"))
    write(0x0808C11E, bytes.fromhex("11e000bf"), "lamp hide next-page button",
          bytes.fromhex("dde90a12"))
    write(0x0808C0F2, bytes.fromhex("00bf"), "lamp full-width back bar edge",
          bytes.fromhex("0138"))
    write(0x0808BF60, bytes.fromhex("43e000bf"), "lamp disable L/R page swipe",
          bytes.fromhex("15f11c0f"))
    write(0x0808BA30, bytes.fromhex("0020"), "lamp initial focus -> M (0)",
          bytes.fromhex("1620"))
    write(0x0808FAE0, bytes.fromhex("9c4500bf"), "lamp relax vertical swipe |dy|>=|dx|",
          bytes.fromhex("bceb430f"))
    write(0x0808C53A, bytes.fromhex("1a22"), "lamp group label y center", bytes.fromhex("0622"))
    write(0x0808C54A, bytes.fromhex("04f12205"), "lamp track left x+34", bytes.fromhex("04f11905"))
    write(0x0808C556, bytes.fromhex("04f12000"), "lamp group label right x+32", bytes.fromhex("04f11800"))
    write(0x0808C566, bytes.fromhex("04f1f80b"), "lamp track right x+248", bytes.fromhex("04f1740b"))
    write(0x0808C574, bytes.fromhex("6ff00300"), "lamp track half-h top -4", bytes.fromhex("4ff0ff30"))
    write(0x0808C528, bytes.fromhex("4ff00409"), "lamp track half-h bot +4", bytes.fromhex("4ff00109"))
    write(0x0808C5E4, bytes.fromhex("04f1f20104f12800"), "lamp knob clamp 40..242",
          bytes.fromhex("04f1720104f11b00"))

    # 4. In-place Gr/stability fixes + X5N/X5S foot fixes
    write(0x0801828A, bytes.fromhex("002850d0022816d0"), "Gr TEST M=OFF no pre-flash",
          bytes.fromhex("002818bf02284ed0"))
    write(0x08033244, bytes.fromhex("704700bf"), "Disable style transition alloc",
          bytes.fromhex("2de9f047"))
    patch_x5n(out, orig, zig)
    patch_x5s_sony_clamp(out, orig)

    # 5. Compile safety guards + it30pro-analog (NO_BOUNCE, LOW_POWER_512, STOCK_FONTS)
    with tempfile.TemporaryDirectory() as td:
        t = Path(td)
        (t / "guards.S").write_text(GUARDS_S)
        cc = [
            zig, "cc", "-target", "thumb-freestanding-eabi", "-mcpu=cortex_m4", "-mthumb",
            "-mfloat-abi=soft", "-Oz", "-g", "-ffreestanding", "-fno-builtin",
            "-fno-stack-protector", "-nostdlib", "-fno-unwind-tables",
            "-fno-asynchronous-unwind-tables", "-ffunction-sections", "-fdata-sections",
        ]
        objs = ["guards.o", "entry.o", "ui.o"]
        subprocess.run(cc + ["-c", "guards.S", "-o", "guards.o"], cwd=t, check=True)
        subprocess.run(
            cc + [
                "-x", "assembler-with-cpp", "-include", str(HERE / "models/iT32_V1.18_lp.h"),
                "-DNO_BOUNCE", "-c", str(HERE / "patch/entry.S"), "-o", str(t / "entry.o"),
            ],
            cwd=t, check=True,
        )
        subprocess.run(
            cc + [
                "-Wall", "-Wextra", "-Werror",
                "-include", str(HERE / "models/iT32_V1.18_lp.h"),
                f"-DDEFAULT_STOP={stop}", f"-DISO_THIRDS={iso_thirds}", "-DVERSION=27",
                "-DNO_BOUNCE", "-DLOW_POWER_512", "-DSTOCK_FONTS", "-DKEEP_STOCK_LOCK",
                "-c", str(HERE / "patch/ui.c"), "-o", str(t / "ui.o"),
            ],
            cwd=t, check=True,
        )

        # Collect sections from object files
        secs = []
        for o in objs:
            for name, sec, data in iter_sections((t / o).read_bytes()):
                if sec[5] and (sec[2] & 2) and name != ".record":
                    assert not (sec[2] & 1), f"Writable section {name} in {o}"
                    secs.append((name, sec[5]))
        # Deduplicate while preserving total sizes (each -ffunction-sections is unique)
        parts = sorted([(sz, name) for name, sz in secs], reverse=True)
        total_code = sum(sz for sz, _ in parts)
        total_pool = sum(b - a for a, b, _ in pool)

        # First-fit decreasing bin-packing into pool slots (with 4-byte alignment per slot)
        alloc = {a: [] for a, _, _ in pool}
        rem = {a: b - a for a, b, _ in pool}
        for sz, name in parts:
            # 4-byte align padding inside section
            candidates = [(rem[a], a) for a, _, _ in pool if rem[a] >= ((sz + 3) & ~3) + 4]
            if not candidates:
                raise RuntimeError(f"Out of flash for {name} ({sz} B); max rem={max(rem.values())}, total rem={sum(rem.values())}")
            _, chosen = min(candidates)  # best-fit
            alloc[chosen].append((sz, name))
            rem[chosen] -= (sz + 3) & ~3

        # Link with exact addresses
        defs = {
            "cleanup": 0x08010E68,
            "gate_resume": 0x08010DE0,
            "post": 0x08027A2E,
            "return1": 0x0801704C,
            "return2": 0x0803C494,
            "return3": 0x08027CE2,
            "original_aux": 0x0803C484,
            "test7_draw_post": 0x0808C826,
            "stock_draw_post": 0x080478E0,
            "test7_touch": 0x080AB106,
            "stock_touch_resume": 0x080496E4,
            "stock_load_step": 0x080A360F,
            "stock_choose_step": 0x080AACB4,
            "lv_label_set_text_fn": 0x0804AB8D,
            "lv_obj_add_flag_fn": 0x0804B793,
            "lv_obj_clear_flag_fn": 0x0804C0BF,
            "lv_obj_is_valid_fn": 0x0804E4B5,
            "stock_0809d698": 0x0809D698,
            "lamp_redraw": 0x0808B0EE,
            "lamp_swipe_done": 0x0808BFEA,
            "lamp_swipe_consumed": 0x0808BF84,
            "lamp_swipe_up_mode0": 0x0808FA46,
            "lamp_swipe_dn_mode0": 0x0808D090,
            "lamp_swipe_dn_exit": 0x0808FA54,
            "lamp_wheel_redraw": 0x0808BEB4,
            "lamp_wheel_mode0": 0x0808BE72,
            "lamp_fill_resume": 0x0808C5BE,
            "lamp_drag_resume": 0x0808BFA8,
            "lamp_val_x_resume": 0x0808C6B8,
            "lamp_knob_resume": 0x0808C610,
            "lamp_loop_top": 0x0808C148,
            "lamp_fill_rect": 0x0808C41C,
            "lamp_draw_done": 0x0808C390,
            "lamp_touch_slider": 0x0808FB2E,
            "lamp_touch_vscroll": 0x0808FADA,
            "lamp_touch_done": 0x0808FAEA,
            "lock_toggle_fn": 0x0808FDBE,
            "stock_080a3aca": 0x080A3ACA,
            "drawer_tap_done": 0x08015D26,
            "txrx_wide_resume": 0x080161C4,
            "card_draw_resume": 0x0801633A,
        }
        ld = "".join(f"{k} = {v:#x};\n" for k, v in defs.items()) + "SECTIONS {\n"
        for a, _, _ in sorted(pool):
            if alloc[a]:
                # Keep code (.entry, .text*) before .rodata* and 4-byte aligned so Thumb functions never land at odd addresses.
                ordered = sorted(alloc[a], key=lambda item: (0 if item[1].startswith((".entry", ".text")) else 1, -item[0]))
                body = " . = ALIGN(4); ".join(f"*({name})" for _, name in ordered)
                ld += f".link{a:x} {a:#x} : {{ {body} }}\n"
        ld += "/DISCARD/ : { *(.record*) *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) *(.note*) *(.ARM.attributes*) }\n}\n"
        (t / "link.ld").write_text(ld)
        subprocess.run(
            cc + ["-Wl,--no-gc-sections", "-Wl,-e,band", "-Wl,-T,link.ld", *objs, "-o", "combined.elf"],
            cwd=t, check=True,
        )
        chunks, syms = read_elf((t / "combined.elf").read_bytes())

    for a, b, label in pool:
        blob = chunks.pop(a, b"")
        if blob:
            assert len(blob) <= b - a, f"Overflow in {label}"
            write(a, blob, f"payload ({label})")
    assert not chunks, f"Unplaced chunks: {[hex(k) for k in chunks]}"

    # 6. Wire safety guard hooks
    write(0x08010DDC, branch(0x08010DDC, syms["guard"]), "safety guard", bytes.fromhex("c6f81890"))
    write(0x08027A28, branch(0x08027A28, syms["normal"]) + b"\x00\xbf", "table clamp", bytes.fromhex("337032f81300"))
    write(0x08017048, branch(0x08017048, syms["aux1"]), "aux1 clamp", bytes.fromhex("c0f15000"))
    write(0x0803C490, branch(0x0803C490, syms["aux2"]), "aux2 clamp", bytes.fromhex("c0f15000"))
    write(0x08027CDE, branch(0x08027CDE, syms["hss"]), "hss clamp", bytes.fromhex("c0f16400"))
    write(0x080113F0, branch(0x080113F0, syms["aux_guard"], True), "aux_guard", branch(0x080113F0, 0x0803C484, True))
    write(0x0804E98C, branch(0x0804E98C, syms["lp_draw_post"], True), "lp_draw_post 1", branch(0x0804E98C, 0x0808C826, True))
    write(0x08058B86, branch(0x08058B86, syms["lp_draw_post"], True), "lp_draw_post 2", branch(0x08058B86, 0x0808C826, True))
    write(0x080496E0, branch(0x080496E0, syms["lp_touch"], False), "lp_touch", branch(0x080496E0, 0x080AB106, False))
    write(0x080A35C0, branch(0x080A35C0, syms["lp_load_step"], True), "lp_load_step", branch(0x080A35C0, 0x080A360E, True))
    write(0x080A81DC, branch(0x080A81DC, syms["lp_choose_step"], True), "lp_choose_step", branch(0x080A81DC, 0x080AACB4, True))
    write(0x0802D64C, branch(0x0802D64C, syms["lp_free_paper"], True), "lp_free_paper", branch(0x0802D64C, 0x0809D698, True))
    write(0x0808B8B2, branch(0x0808B8B2, syms["lp_lamp_rect"]), "lp_lamp_rect", bytes.fromhex("10290fdc"))
    write(0x0808B94C, branch(0x0808B94C, syms["lp_lamp_hit"]), "lp_lamp_hit", bytes.fromhex("20398c29"))
    write(0x0808FA38, branch(0x0808FA38, syms["lp_lamp_swipe_up"]), "lp_lamp_swipe_up", bytes.fromhex("387820b1"))
    write(0x0808FA4C, branch(0x0808FA4C, syms["lp_lamp_swipe_dn"]), "lp_lamp_swipe_dn", bytes.fromhex("387808b9"))
    write(0x0808BE6E, branch(0x0808BE6E, syms["lp_lamp_wheel"]), "lp_lamp_wheel", bytes.fromhex("00288046"))
    write(0x0808C5A8, branch(0x0808C5A8, syms["lp_lamp_fill"]), "lp_lamp_fill", bytes.fromhex("5b206843"))
    write(0x0808BF90, branch(0x0808BF90, syms["lp_lamp_drag"]), "lp_lamp_drag", bytes.fromhex("5a224af6"))
    write(0x0808C6B4, branch(0x0808C6B4, syms["lp_lamp_val_x"]), "lp_lamp_val_x", bytes.fromhex("9b317536"))
    write(0x0808C5F8, branch(0x0808C5F8, syms["lp_lamp_knob"]), "lp_lamp_knob", bytes.fromhex("881eadf8"))
    write(0x0808C15E, branch(0x0808C15E, syms["lp_lamp_scrollbar"]), "lp_lamp_scrollbar", bytes.fromhex("f3d116e1"))
    write(0x0808FA96, branch(0x0808FA96, syms["lp_lamp_touch_route"]), "lp_lamp_touch_route", bytes.fromhex("b2f911c0"))
    write(0x08015E60, branch(0x08015E60, syms["lp_lock_card_tap"]), "lp_lock_card_tap", bytes.fromhex("95f04cb9"))
    write(0x080A629A, branch(0x080A629A, syms["lp_lock_or_stock"], True), "lp_lock_or_stock (Gr padlock tap)", bytes.fromhex("fdf716fc"))
    write(0x080A8F6C, branch(0x080A8F6C, 0x0808FDBE), "Link entry -> padlock toggle", bytes.fromhex("faf7adbd"))
    write(0x080161B8, branch(0x080161B8, syms["lp_txrx_wide"]), "lp_txrx_wide", bytes.fromhex("cdf80080"))

    # 7. Wire it30pro-analog hooks (chained onto Test7 wrappers)
    write(h["SITE_BAND"], branch(h["SITE_BAND"], syms["band"], True),
          "SITE_BAND", branch(h["SITE_BAND"], h["STOCK_DRAWER"], True))
    write(h["SITE_UP"], branch(h["SITE_UP"], syms["up"], True),
          "SITE_UP", branch(h["SITE_UP"], h["STOCK_UP_CHAIN"], True))
    write(h["SITE_DOWN"], branch(h["SITE_DOWN"], syms["down"], True),
          "SITE_DOWN", branch(h["SITE_DOWN"], h["STOCK_DOWN_CHAIN"], True))
    write(h["SITE_UNPACK_TAIL"], branch(h["SITE_UNPACK_TAIL"], syms["load"], False),
          "SITE_UNPACK_TAIL", branch(h["SITE_UNPACK_TAIL"], h["STOCK_UNPACK_TAIL"], False))
    write(h["SITE_PACK_TRIGGER"], branch(h["SITE_PACK_TRIGGER"], syms["pack"], True),
          "SITE_PACK_TRIGGER", branch(h["SITE_PACK_TRIGGER"], h["STOCK_PACK"], True))
    write(h["SITE_PACK_SAVER"], branch(h["SITE_PACK_SAVER"], syms["pack"], True),
          "SITE_PACK_SAVER", branch(h["SITE_PACK_SAVER"], h["STOCK_PACK"], True))
    write(h["SITE_READ_PTR"], struct.pack("<I", syms["read"] | 1),
          "SITE_READ_PTR", struct.pack("<I", h["STOCK_READ"] | 1))

    # 8. Update MD5 trailer
    out[SEAL : SEAL + 16] = hashlib.md5(out[:SEAL]).digest()
    assert len(out) == len(orig) and out.endswith(MAGIC)

    free_total = sum(rem.values())
    print(f"Code linked: {total_code} B / {total_pool} B pool ({free_total} B free, max slot left {max(rem.values())} B)")
    if not verify_only:
        out_path = Path(output) if output else HERE / "out/iT32_V1.18_lp_analog_512.bin"
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(out)
        print(f"Wrote {out_path} ({len(out)} B, SHA-256 {hashlib.sha256(out).hexdigest()})")
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--fnumber", type=float, default=8)
    ap.add_argument("--iso", type=float, default=400)
    ap.add_argument("-o", "--output", help="Output .bin path")
    ap.add_argument("--check", action="store_true", help="Build in memory and verify without writing")
    args = ap.parse_args()
    import math
    stop = round(2 * math.log2(args.fnumber))
    thirds = round(3 * math.log2(args.iso / 100))
    if not 1 <= stop <= 9 or not -6 <= thirds <= 18:
        sys.exit("f/1.4 to f/22 and ISO 25 to 6400, please")
    build(stop, thirds, args.output, args.check)


if __name__ == "__main__":
    main()
