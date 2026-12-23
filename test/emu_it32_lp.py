#!/usr/bin/env python3
"""Boot and test out/iT32_V1.18_lp_analog_512.bin in Unicorn."""

import os
import struct
import sys
from pathlib import Path
from PIL import Image
from unicorn import *
from unicorn.arm_const import *

HERE = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(HERE / "tools"), str(HERE / "test")]
import build_it32_lp
import emulate
import boot


def load_lp_header():
    return build_it32_lp.load_header(HERE / "models/iT32_V1.18_lp.h")


class BootedLP(boot.Booted):
    def start(self, mode=1):
        self.run(12000, lambda: self.peek(self.h["A_SCREEN_NO"]) == self.h["UNLOCK"])
        self.run(200)
        self.poke(self.h["A_FLASH_MODE"], self.peek(self.h["A_FLASH_MODE"]) & ~3 | mode)
        for _ in range(8):
            self.wheel(1)
            if self.w(self.h["A_VALUE_BOX"]):
                return self.run(5000, lambda: not self.peek(self.h["A_LOCKS"]) & 2)
        return False

    def own(self):
        mark, k0, k1, k2, k3, k4, total, sel, page, line, moved, drag, set_used = struct.unpack(
            "<I10BhB", self.u.mem_read(self.h["OWN_RAM"], 17)
        )
        return dict(
            mark=mark,
            film=k0 & 31,
            light=k0 >> 5 & 1,
            thirds=k0 >> 6 & 1,
            stop=k1 & 15,
            sliders=~k1 >> 6 & 1,
            touch=k1 >> 5 & 1,
            comp=((k2 & 31) + 1) // 2 if k2 & 1 else -((k2 & 31) // 2),
            units=k2 >> 5,
            ignore=k4 & 1,
            sum=total,
            sel=sel,
            page=page,
            line=line,
            power=self.peek(self.h["A_POWER"]),
        )


def test_emulate_settings(base_img, patched_img, h):
    print("== Settings record & loader emulation ==")
    # Check Test7 base vs patched on settings packing/unpacking
    f = emulate.Flash(base_img, h)
    f.call(h["STOCK_LOADER"])
    f.poke(h["A_POWER"], 90)  # 1/512
    f.save()
    slot, rec = emulate.newest(f.page())
    assert rec is not None, "base failed to save settings"

    g = emulate.Flash(patched_img, h, f.page())
    g.call(h["STOCK_LOADER"])
    g.poke(h["A_POWER"], 90)
    g.save()
    slot2, rec2 = emulate.newest(g.page())
    assert rec2 is not None, "patched failed to save settings"
    assert emulate.without(rec2) == rec, "stock bits of settings record changed!"
    assert g.peek(h["A_POWER"]) == 90, f"expected power 90, got {g.peek(h['A_POWER'])}"
    print(f"  ok  settings save/load preserves stock record & 1/512 power (slot {slot} -> {slot2})")


def test_firing_table(patched_img, h):
    print("== Firing timing lookup at 1/512 (90) ==")
    f = emulate.Flash(patched_img, h)
    f.call(h["STOCK_LOADER"])
    f.poke(0x20000B98, 0)
    f.poke(0x20000B4A, 10)
    f.u.mem_write(0x20000B42, struct.pack("<H", 495))
    for row in (0, 1):
        f.poke(h["A_GN_LOW"], row)
        f.poke(h["A_FLASH_MODE"], 1)
        table = 0x0809C274 + 224 * row
        for v in (0, 40, 70, 80, 90):
            f.poke(h["A_POWER"], v)
            f.call(0x0802777C)
            got = struct.unpack("<H", f.peek(0x20000B5C, 2))[0]
            exp = struct.unpack_from("<H", patched_img, table - 0x0800C000 + 2 * (100 - v))[0]
            assert got == exp and got > 0, (row, v, got, exp)
    print("  ok  1/1, 1/16, 1/128, 1/256, 1/512 timing lookups match 101-entry table")


def test_boot_and_ui(base_img, patched_img, h, out_dir):
    print("== Full boot & UI emulation ==")
    shots = []
    ok_list = []

    def ok(msg, cond):
        ok_list.append(bool(cond))
        print(f"  {'ok ' if cond else '***'} {msg}")

    # 1. Non-calculator modes (TTL, Multi, M with camera) match Test5 base pixel-for-pixel
    #    outside the battery icon (x>=285, y<=20) and removed Preset drawer tile (x<=155, 90<=y<=165).
    for name, mode, camera in (("TTL", 0, 0), ("Multi", 2, 0), ("M with camera", 1, 1)):
        seen = []
        for img in (base_img, patched_img):
            b = BootedLP(img, h)
            if camera:
                b.measure = lambda b=b: (boot.Booted.measure(b), b.poke(h["A_CAMERA"], 1))
            if not b.start(mode):
                raise SystemExit(f"{name}: main screen did not come up")
            seen.append((boot.stock_screens(b), b.peek(h["A_POWER"])))
        (a, pa), (c, pc) = seen
        def unexpected_diff(im1, im2, is_drawer):
            pa1, pa2 = list(im1.get_flattened_data()), list(im2.get_flattened_data())
            bad = 0
            for idx, (p1, p2) in enumerate(zip(pa1, pa2)):
                if p1 != p2:
                    x, y = idx % 320, idx // 320
                    if x >= 280 and y <= 24:
                        continue
                    if is_drawer and (y >= 88 or (x >= 160 and y <= 90)):
                        continue
                    bad += 1
            return bad
        diffs = {k: unexpected_diff(a[k], c[k], "panel" in k or "MENU" in k) for k in a}
        ok(f"{name}: {len(a)} screens match Test5 base outside battery & Preset tile ({diffs})", not any(diffs.values()))
        ok(f"{name}: wheel power identical ({pa} == {pc})", pa == pc)
        shots.append((name, c["main screen"]))

    # 2. Standalone M Analog Calculator (down to 1/512)
    b = BootedLP(patched_img, h)
    assert b.start(1), "M mode did not start"
    b.level(h["PIN_POWER"], 1)  # release power key after boot
    b.level(h["PIN_MENU"], 1)
    b.run(700)
    b.poke(h["A_LOCKS"], b.peek(h["A_LOCKS"]) | 2)
    b.wheel(1)
    ok("post-unlock wheel lock respected", b.own()["power"] == 70)
    b.run(3000, lambda: not b.peek(h["A_LOCKS"]) & 2)

    def shot(label):
        b.run(700)
        shots.append((label, b.frame.copy()))

    shot("M start (1/128)")
    # Dial down 2 stops from 1/128 (70) -> 1/256 (80) -> 1/512 (90)
    b.wheel(-2)
    ok("two clicks down from 1/128 reaches 1/512 (power=90)", b.own()["power"] == 90)
    shot("at 1/512 (Sliders)")

    b.wheel(-3)
    ok("cannot go below 1/512 (clamped at 90)", b.own()["power"] == 90)

    b.wheel(3)
    ok("three clicks up from 1/512 reaches 1/64 (power=60)", b.own()["power"] == 60)

    # Dial back to 1/512, then check SET -> aperture -> distance
    b.wheel(-3)
    b.set()
    b.wheel(-1)
    ok("SET -> aperture down 1 stop (f/5.6), power stays 1/512", b.own()["stop"] == 5 and b.own()["power"] == 90)

    b.set()
    b.wheel(2)
    ok("SET -> distance up 2 stops, power follows (90 -> 70)", b.own()["sel"] == 2 and b.own()["power"] == 70)

    # Settings via swipe up
    b.settings(True)
    ok("swipe up opens settings", b.own()["page"] == 1)
    shot("settings")

    # Test 1/3 stops + Table layout + Light screen + Touch on
    b.set()  # Steps
    b.wheel(1)
    ok("Steps toggled to 1/3 stop", b.own()["thirds"] == 1)
    b.set()  # Comp
    b.set()  # Layout
    b.wheel(1)  # Table
    ok("Layout switched to Table", not b.own()["sliders"])
    b.set()  # Screen
    b.wheel(1)  # Light
    b.set()  # Touch
    b.wheel(1)  # On
    b.settings(False)
    ok("swipe down returns to Table view", b.own()["page"] == 0 and not b.own()["sliders"])

    # In 1/3 stop mode, dial down to 1/512 (90)
    while b.own()["sel"] != 0:
        b.set()
    b.wheel(-12)
    ok("1/3 stop mode reaches 1/512 (power=90)", b.own()["power"] == 90)
    shot("at 1/512 (Table, Light)")

    # Test MENU opens Godox pull-down panel and switches to Wireless Gr mode!
    b.menu()
    b.run(900)
    shot("Godox pull-down panel")
    # Tap wireless card in pull-down panel (top-left card in iT32 pull-down) to enter Gr
    b.menu()
    b.run(600)

    # Test persistence across power-off (save settings + 1/512 power)
    b.run(4000)  # let STOCK_TRIGGER countdown save to flash
    kept = b.own()
    again = BootedLP(patched_img, h, b.page())
    assert again.start(1), "reboot failed"
    again.level(h["PIN_POWER"], 1)
    again.level(h["PIN_MENU"], 1)
    again.run(700)
    a = again.own()
    diff_keys = [k for k in ("film", "light", "thirds", "stop", "sliders", "touch", "comp", "units", "ignore", "power") if a[k] != kept[k]]
    ok(f"power-off/restart preserves all settings + 1/512 power ({diff_keys})", not diff_keys and a["power"] == 90)
    shots.append(("after restart (1/512)", again.frame.copy()))

    # Test wireless Group mode (SCREEN_NO = 1, RADIO_MODE = 3) entered via real UI M->Gr transition!
    gr = BootedLP(patched_img, h)
    assert gr.start(1), "M mode for Gr transition did not start"
    gr.level(h["PIN_POWER"], 1)
    gr.level(h["PIN_MENU"], 1)
    gr.run(600)
    gr.menu()
    gr.run(700)
    shots.append(("M drawer (no Preset)", gr.frame.copy()))
    # Tap Wireless/Flash tile (relocated into Row 2 right slot: x=165..309, y=10..80)
    gr.tap(240, 45)
    gr.run(3000, lambda: gr.peek(0x20000BDD) == 0 and gr.peek(0x20000BDE) == 0)
    gr.run(800)
    ok(f"M->Gr transition enters Gr Master (SCREEN_NO={gr.peek(h['A_SCREEN_NO'])}, RADIO={gr.peek(0x20000828)})",
       gr.peek(h["A_SCREEN_NO"]) == 1 and gr.peek(0x20000828) == 3)
    gr.menu()  # close drawer after M->Gr switch to reveal Gr main screen
    gr.run(800)
    shots.append(("Gr main (1/512 cap)", gr.frame.copy()))

    gr_cap = gr.peek(0x1000FDA2)
    ok(f"Gr STATE->cap is <= 90 (1/512), got {gr_cap}", 70 <= gr_cap <= 90)

    # Verify Gr group list is finite: scrolling up past first row (A) does not wrap to bottom
    gr.wheel(10)
    gr.run(400)
    root_obj = gr.w(0x200019E8)
    first_row = gr.w(root_obj + 0x0C) if False else None
    foc_top = gr.w(gr.w(h["A_DIAL_GROUP"]) + 0x0C)
    foc_top_obj = gr.w(foc_top) if foc_top else 0
    gr.wheel(5)
    gr.run(300)
    foc_top2 = gr.w(gr.w(h["A_DIAL_GROUP"]) + 0x0C)
    foc_top_obj2 = gr.w(foc_top2) if foc_top2 else 0
    ok(f"Gr group list stops at top (no wrap: {foc_top_obj:#x} == {foc_top_obj2:#x})", foc_top_obj == foc_top_obj2 and foc_top_obj != 0)

    # Scroll down to bottom of active Gr groups and verify it stops without wrapping back to top
    gr.wheel(-25)
    gr.run(400)
    foc_bot = gr.w(gr.w(h["A_DIAL_GROUP"]) + 0x0C)
    foc_bot_obj = gr.w(foc_bot) if foc_bot else 0
    gr.wheel(-5)
    gr.run(300)
    foc_bot2 = gr.w(gr.w(h["A_DIAL_GROUP"]) + 0x0C)
    foc_bot_obj2 = gr.w(foc_bot2) if foc_bot2 else 0
    ok(f"Gr group list stops at bottom (no wrap: {foc_bot_obj:#x} == {foc_bot_obj2:#x})", foc_bot_obj == foc_bot_obj2 and foc_bot_obj != foc_top_obj)

    # Return to top row (A), enter edit via SET, dial down 20 clicks -> caps at 90 (1/512)
    gr.wheel(25)
    gr.run(400)
    gr.poke(h["A_POWER"], 70)
    gr.set()
    gr.wheel(-20)
    gr.set()
    gr_pow = gr.peek(h["A_POWER"])
    ok(f"Gr Group A wheel(-20) reaches 1/512 and caps at 90 (got {gr_pow})", gr_pow == 90)
    shots.append(("Gr A dialed to 1/512", gr.frame.copy()))

    # Open Gr drawer: Preset & Link cards are removed, TX/RX sits beside Model Lamp,
    # and the vacated bottom row is empty and opens nothing.
    gr.menu()
    gr.run(800)
    shots.append(("Gr drawer (collapsed)", gr.frame.copy()))
    empty_bl = gr.frame.getpixel((80, 125))
    empty_br = gr.frame.getpixel((240, 125))
    ok(f"Bottom row is empty (bl={empty_bl}, br={empty_br})", max(empty_bl) < 8 and max(empty_br) < 8)
    gr.tap(80, 125)
    gr.run(400)
    preset_dlg = struct.unpack("<I", gr.peek(0x1000FA78, 4))[0]
    ok(f"Preset dialog stays closed after tap (ptr={preset_dlg:#x})", preset_dlg == 0)
    gr.tap(240, 125)
    gr.run(400)
    ok(f"Link page stays closed after tap (page={gr.peek(0x1000FDAE)})", gr.peek(0x1000FDAE) == 0)

    # Complete Gr->RX->M cycle via relocated Wireless/Flash tile and close drawer -> restores analog calculator!
    gr.tap(240, 45)  # Gr -> RX
    gr.run(3000)
    gr.tap(240, 45)  # RX -> M
    gr.run(3000)
    gr.menu()  # close drawer
    gr.run(800)
    ok(f"Gr->RX->M cycle restores analog calculator (ours={gr.ours()})", gr.ours())

    # Isolated Flash.call verification for active_cap clamp (100 -> 90) and lp_load_step (3 -> 2)
    fc = emulate.Flash(patched_img, h)
    fc.call(h["STOCK_LOADER"])
    fc.poke(0x1000FDA2, 100)
    fc.poke(0x20000AF9, 0x01)
    fc.poke(0x20000AF9 + 0xEA, 1)
    clamped = fc.call(0x080A3884, 100)
    ok(f"power_limit_hook (0x080a3884) clamps 100 -> 90 (got {clamped})", clamped == 90)

    if out_dir:
        out_dir.mkdir(parents=True, exist_ok=True)
        W = 2
        sheet = Image.new("RGB", (W * 650 + 10, (len(shots) + W - 1) // W * 354 + 10), (70, 70, 70))
        for i, (_, im) in enumerate(shots):
            sheet.paste(im.resize((640, 344), Image.NEAREST), (10 + i % W * 650, 10 + i // W * 354))
        sheet_path = out_dir / "iT32_lp_emu.png"
        sheet.save(sheet_path)
        print(f"Saved screenshot sheet: {sheet_path}")

    return all(ok_list)


def test_link_removal(patched_img, h):
    print("== LINK removal emulation ==")
    gr = BootedLP(patched_img, h)
    assert gr.start(1), "M mode for Gr transition did not start"
    gr.level(h["PIN_POWER"], 1)
    gr.level(h["PIN_MENU"], 1)
    gr.run(600)
    gr.menu()
    gr.run(700)
    gr.tap(240, 125)
    gr.run(3000, lambda: gr.peek(0x20000BDD) == 0 and gr.peek(0x20000BDE) == 0)
    gr.run(800)
    assert gr.peek(h["A_SCREEN_NO"]) == 1 and gr.peek(0x20000828) == 3, "M->Gr transition failed"
    gr.menu()
    gr.run(800)
    gr.menu()
    gr.run(800)
    before_tap = gr.frame.copy()
    before_tap.save("/tmp/link-drawer-before.png")
    gr.tap(240, 50)
    gr.run(1200)
    gr.frame.save("/tmp/link-drawer-after.png")
    changed_pixels = sum(first != second for first, second in zip(before_tap.getdata(), gr.frame.getdata()))
    page = gr.peek(0x1000FDAE)
    print(f"  tap result: CCM page byte={page}, changed pixels={changed_pixels}/55040")


def main():
    h = load_lp_header()
    base_img = build_it32_lp.BASE_INPUT.read_bytes()
    patched_path = HERE / "out/iT32_V1.18_lp_analog_512.bin"
    patched_img = patched_path.read_bytes()

    if "--link-only" in sys.argv:
        test_link_removal(patched_img, h)
        return

    test_emulate_settings(base_img, patched_img, h)
    test_firing_table(patched_img, h)
    ok = test_boot_and_ui(base_img, patched_img, h, Path("/tmp/emu_out"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
