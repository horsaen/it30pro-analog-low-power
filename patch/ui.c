/* A screen for film cameras on the Godox iT30 Pro and iT32: what the patch shows and does.
 *
 * In M, with no camera on the shoe, the flash shows power, aperture and distance
 * together, and setting two of them gives the third:
 *
 *     distance = guide number x film speed / (power x aperture)
 *
 * SET moves the selection: power > aperture > distance > aperture > power, and
 * the wheel changes what is selected. On the aperture, the number SET came from
 * stays as it is and the other one answers.
 *
 * Two layouts. "Sliders", as it comes: the whole screen, power, aperture and
 * distance as three strips with the value in the middle. "Table": the three
 * numbers in a line, and five apertures with what goes with each, under Godox's
 * own top bar.
 *
 * One click past the highest film speed waits a little game, Bounce (bounce.c):
 * SET starts it, MENU leaves it.
 *
 * A swipe up pulls in the settings: film speed, steps (whole stops or thirds),
 * flash compensation, layout, screen (dark or light), touch. A swipe down, or up
 * again, goes back. On the main page a swipe down is Godox's own panel, as ever.
 * With touch on, strips and columns can be dragged and tapped; with it off,
 * only the swipe is read.
 *
 * How it sits on the stock screen: one opaque box of ours, the paper, covers
 * what the firmware drew. Our widgets lie on it. The stock widgets keep working
 * underneath; only the three that take touch are hidden while we are up, and
 * Godox's pull-down panel is kept from scrolling while the settings are. With a
 * camera on the shoe, or in TTL or Multi, all of ours is taken down and the
 * stock screen is as Godox made it.
 *
 * Addresses: models/<image>.h, one per firmware. entry.S calls c_band, c_read,
 * c_dial, c_menu, c_load and c_pack.
 */
#ifndef NO_BOUNCE
#include "bounce.h"
#else
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#endif
typedef struct obj obj;                        /* an LVGL object */

#ifdef HOST_TEST                               /* test/host.c: this file run on a computer */
#include "host_test.h"
#else
#define RAM8(a)  (*(volatile u8 *)(a))
#define S16(p, at) (*(volatile short *)((u8 *)(p) + (at)))
#define OBJ(a)   (*(obj *volatile *)(a))       /* a widget handle the firmware keeps */
#define FW(a, ret, ...) ((ret (*)(__VA_ARGS__))((a) | 1u))
#define DIAL_GROUP  (*(u32 *volatile *)A_DIAL_GROUP)
#define NOW      (*(volatile u32 *)A_TICK)     /* LVGL's clock, ms */
#endif

/* ---- the firmware's LVGL (v8) ------------------------------------------- */
#define lv_obj_create        FW(LV_OBJ_CREATE, obj *, obj *)
#define lv_label_create      FW(LV_LABEL_CREATE, obj *, obj *)
#define lv_label_set_text    FW(LV_LABEL_SET_TEXT, void, obj *, const char *)
#define lv_label_set_text_fmt FW(LV_LABEL_SET_TEXT_FMT, void, obj *, const char *, ...)
#define lv_obj_align         FW(LV_OBJ_ALIGN, void, obj *, int, int, int)
#define lv_obj_set_size      FW(LV_OBJ_SET_SIZE, void, obj *, int, int)
#define lv_obj_add_flag      FW(LV_OBJ_ADD_FLAG, void, obj *, u32)
#define lv_obj_clear_flag    FW(LV_OBJ_CLEAR_FLAG, void, obj *, u32)
#define lv_obj_add_event_cb  FW(LV_OBJ_ADD_EVENT_CB, void *, obj *, void (*)(void *), int, void *)
#define lv_obj_get_child     FW(LV_OBJ_GET_CHILD, obj *, obj *, int)
#define lv_obj_set_local_style_prop FW(LV_OBJ_SET_LOCAL_STYLE_PROP, void, obj *, int, u32, u32)
#define lv_indev_get_act     FW(LV_INDEV_GET_ACT, void *, void)
#define lv_indev_get_gesture_dir FW(LV_INDEV_GET_GESTURE_DIR, int, void *)
#define lv_event_get_code    FW(LV_EVENT_GET_CODE, int, void *)
#define lv_event_get_target  FW(LV_EVENT_GET_TARGET, obj *, void *)
typedef struct { short x0, y0, x1, y1; } area;
#define lv_obj_invalidate_area FW(LV_OBJ_INVALIDATE_AREA, void, obj *, const area *)
/* Inside an event: what it is about; for drawing, where to: the buffer, the area it
   stands for, and the part of that wanted. */
typedef struct { u16 *buf; const area *buf_area, *clip; } draw_ctx;
#define EVENT_PARAM(e) (*(void **)((u8 *)(e) + 0x10))
/* Inside an input device: where the finger is, and how far it went since the last read. */
enum { POINT_X = 0x08, MOVED_X = 0x18 };

enum { TOP_LEFT = 1, TOP_MID = 2, LEFT_MID = 7, RIGHT_MID = 8 };
enum { HIDDEN = 1, CLICKABLE = 2, SCROLLABLE = 0x10 };
enum { ANY_EVENT = 0, PRESSED = 1, PRESSING = 2, SHORT_CLICKED = 4, GESTURE = 12, DRAW_MAIN = 21, SWIPE_UP = 4, SWIPE_DOWN = 8 };
enum { P_RADIUS = 0x0B, P_PAD_TOP = 0x10, P_PAD_BOTTOM, P_PAD_LEFT, P_PAD_RIGHT, P_CLIP_CORNER = 0x17,
       P_BG_COLOR = 0x20, P_BG_OPA, P_BORDER_COLOR = 0x30, P_BORDER_OPA, P_BORDER_WIDTH,
       P_TEXT_COLOR = 0x55, P_TEXT_FONT = 0x57 };

#define TEXT_20  ((const void *)FONT_20)       /* % + - . / 0-9 : A-Z a-z */
#define TEXT_17  ((const void *)FONT_17)       /* the same set */
/* OWN_FONT, OWN_FONT_32: tools/mkfont.py, Godox's big digits at 24 and 32 px: space . 0-9 F L O T.
   Their digits are all one width, a point half of it. */
#ifdef STOCK_FONTS
/* FONT_24 (0x0806FFD0): full ASCII including '-', 24 px.
   FONT_33 (0x0807A6E8): monospaced digits (22.94 px) and '.' (11.62 px), 33 px. */
enum { HALF_24 = 9, HALF_32 = 11 };
#else
enum { HALF_24 = 9, HALF_32 = 12 };
#endif

/* ---- the two looks, RGB565 ------------------------------------------------- */
typedef struct {
    u16 paper, ink, on_cell,                   /* the ground, the digits, digits on a marked cell */
        set, quiet, idle, faint,               /* text that is not the point, labels, the resting outline, lines */
        amber, iso, ap, dist,                  /* power, film speed, aperture, distance */
        ap_row, ap_cell, dist_row, dist_cell,  /* the window's row and its marked cell */
        strip,                                 /* a row that is not the window */
        near, far;                             /* the sliders: a neighbour, the one beyond it */
} look;
static const look DARK  = { 0x0000, 0xFFFF, 0xFFFF, 0xCE9B, 0x6B8F, 0x8C92, 0x31A7, 0xFCE1, 0x9BFA, 0x362B, 0x4CFB, 0x1B47, 0x362B, 0x2AF1, 0x4CFB, 0x18C3, 0x9D14, 0x5B0D };
static const look LIGHT = { 0xFFFF, 0x0000, 0xFFFF, 0x39E8, 0x8C72, 0x9D14, 0xD6BB, 0xE380, 0x6A78, 0x1C68, 0x1B76, 0xD77B, 0x2CEA, 0xD75E, 0x2BF8, 0xEF7D, 0x6B8F, 0xAD76 };

/* ---- the firmware's own variables --------------------------------------- */
#define CAMERA      RAM8(A_CAMERA)             /* 1 = a camera is talking on the shoe */
#define FLASH_MODE  (RAM8(A_FLASH_MODE) & 3)   /* 0 TTL, 1 M, 2 Multi */
#define POWER       RAM8(A_POWER)              /* tenths of a stop under full, 0 ... 70 (thirds are 3 and 7); 0xFF = off */
#define BAND_HOLD   RAM8(A_BAND_HOLD)          /* 1 = the firmware keeps the band off */
#define GN_LOW      RAM8(A_GN_LOW)             /* 1 = the wide panel is out: less far */
#define SCREEN_NO   RAM8(A_SCREEN_NO)          /* 0 = the main screen without wireless */
#define FEET        RAM8(A_FEET)               /* only a camera sets it: the stock menus have no line for it */
#define LOCKED      RAM8(A_LOCKED)             /* 1 = Godox's lock is on: keys do nothing, a held SET (2 s) unlocks */
#define WHEEL_IDLE  (RAM8(A_LOCKS) & 2)        /* just unlocked by the wheel: the clicks too many change nothing */

#define MAIN_SCREEN OBJ(A_MAIN_SCREEN)
#define VALUE_BOX   OBJ(A_VALUE_BOX)
#define PW_SLIDER   OBJ(A_PW_SLIDER)           /* the stock drag-to-set-power area */
#define BTN_PLUS    OBJ(A_BTN_PLUS)
#define BTN_MINUS   OBJ(A_BTN_MINUS)
#define PULL_DOWN   OBJ(A_PULL_DOWN)           /* Godox's pull-down panel: a box that scrolls, with the screen in it */

/* ---- our state ------------------------------------------------------------
 * The firmware's memory map ends where its stack begins (OWN_RAM lies above the
 * stack's top, and nothing in the image points there but one word at 0x2001FFF0):
 * these few bytes are ours alone. Nobody clears them at start-up, so they are
 * only believed once they carry our mark. */
typedef struct {
    u32 mark;
    u8 kept[5];                                /* what survives power-off, 7 bits each */
    u8 sum;                                    /* the distance, as power + aperture, in thirds of a stop (see the arithmetic) */
    u8 sel, page, line;                        /* where SET has put the selection; 1 = the settings are up, and on which line */
    u8 moved;                                  /* this touch has dragged or swiped: lifting the finger is no tap */
    short drag;                                /* pixels dragged that have not made a step yet */
#ifndef NO_BOUNCE
    u8 play;                                   /* Bounce: NO_GAME, or OFFERED in the ISO line, or PLAYING */
    u8 film_was;                               /* the film speed as it was when the settings were opened: the way to the game leads past all of them */
#endif
    u8 set_used;                               /* this press of SET has done its work (or was Godox's, to unlock): letting go does nothing */
    u32 set_at;                                /* when SET went down, on LVGL's clock */
} state;
#ifndef HOST_TEST
#define OWN ((volatile state *)OWN_RAM)
#ifdef NO_BOUNCE
_Static_assert(sizeof(state) <= 0x40, "our RAM");
#else
#define GAME ((game *)(OWN_RAM + 0x40))
_Static_assert(sizeof(state) <= 0x40 && 0x40 + sizeof(game) <= 0x200, "our RAM");
#endif
#endif
enum { MARK = 0x69543402 };
enum { NO_GAME, OFFERED, PLAYING };
enum { HOLD_MS = 800 };                         /* SET held this long: the settings, or back */
enum { ON_POWER = 0, ON_AP_POWER = 1, ON_DISTANCE = 2, ON_AP_DISTANCE = 3 };   /* ..._POWER: the power stays */
enum { LINE_ISO, LINE_STEPS, LINE_COMP, LINE_LAYOUT, LINE_SCREEN, LINE_TOUCH, LINE_UNITS, LINE_CAMERA, LINES };

/* What is kept. The firmware writes its settings to flash as a record of 80 bytes.
   Five of them, 41 to 45, hold one bit each, and its loader masks them with 1: so
   the seven bits above are free, and a record with something in them is a good
   record to the stock firmware too. c_pack puts ours there whenever the firmware
   packs a record, c_load takes them out at start-up. When to save, and the saving,
   stay the firmware's own. All zero means nothing was ever set. */
enum { SPARE = 41 };
enum { FILM = 0x1F, LIGHT_ON = 0x20, THIRDS_ON = 0x40 };       /* kept[0]: film speed, the firmware's code - 5 */
enum { APERTURE = 0x0F, TOUCH_ON = 0x20, TABLE_ON = 0x40 };    /* kept[1]: the marked aperture in stops from f/1. 0x10 meant "Sliders" while Table was the layout it came with */
enum { COMP = 0x1F, IN_FEET = 0x20, IN_METRES = 0x40 };        /* kept[2]: compensation in thirds: 0, +1, -1, +2, -2 ...; neither unit chosen: the firmware's */
enum { BEST = 0x7F };                                          /* kept[3]: the best score in Bounce, in tens: 120 is all there is */
enum { IGNORE_CAMERA = 0x01 };                                 /* kept[4]: ours in M although a camera talks: for film cameras with TTL contacts */
enum { KEPT = 5 };
#define save_soon FW(STOCK_SAVE_SOON, void, void)              /* the firmware's own "a setting changed" */

#ifdef LOW_POWER_512
enum { COLUMNS = 5,                            /* the window: one stop under ... three over */
       STOP_MIN = 1, STOP_MAX = 9, STOP_LAST = 12,   /* full stops from f/1: marked f/1.4 ... f/22, shown up to f/64 */
       POWER_MAX = 27,                         /* 1/512, in thirds of a stop under full */
       POWER_TENTHS_MAX = 100,                 /* accept up to 1/1024 in RAM, clamped to POWER_MAX (90) */
       COMP_MAX = 9,                           /* three stops */
       ISO_MIN = 6, ISO_MAX = 30 };
#else
enum { COLUMNS = 5,                            /* the window: one stop under ... three over */
       STOP_MIN = 1, STOP_MAX = 9, STOP_LAST = 12,   /* full stops from f/1: marked f/1.4 ... f/22, shown up to f/64 */
       POWER_MAX = 21,                         /* 1/128, in thirds of a stop under full */
       POWER_TENTHS_MAX = 70,
       COMP_MAX = 9,                           /* three stops */
       ISO_MIN = 6, ISO_MAX = 30 };
#endif

static void own(void)                          /* before anything else that is called from outside */
{
    if (OWN->mark != MARK) {
        OWN->kept[0] = OWN->kept[1] = OWN->kept[2] = OWN->kept[3] = OWN->kept[4] = 0;
#ifndef NO_BOUNCE
        OWN->play = NO_GAME;
#endif
        OWN->sum = OWN->sel = OWN->page = OWN->line = OWN->moved = 0;
        OWN->drag = 0;
        OWN->mark = MARK;
    }
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void keep(int which, int mask, int bits)
{
    OWN->kept[which] = (OWN->kept[which] & ~mask) | bits;
    save_soon();
}
static int light(void) { return (OWN->kept[0] & LIGHT_ON) != 0; }
static int sliders(void) { return (OWN->kept[1] & TABLE_ON) == 0; }
static int ignoring(void) { return (OWN->kept[4] & IGNORE_CAMERA) != 0; }
static int talking(void) { return CAMERA && !ignoring(); }    /* a camera that our screen gives way to */
static int touch(void) { return (OWN->kept[1] & TOUCH_ON) != 0; }
static int feet(void) { int u = OWN->kept[2] & (IN_FEET | IN_METRES); return u ? u == IN_FEET : FEET != 0; }
static int step(void)  { return OWN->kept[0] & THIRDS_ON ? 1 : 3; }   /* what one click of the wheel is, in thirds */
static int whole(int thirds)                   /* on a whole stop, if that is the step */
{
    return step() == 1 ? thirds : thirds < 0 ? -((1 - thirds) / 3 * 3) : (thirds + 1) / 3 * 3;
}
static int film(void)                          /* the firmware's code: 12 = ISO 100 */
{
    int i = OWN->kept[0] & FILM;
    return clamp(i ? i + 5 : 12 + ISO_THIRDS, ISO_MIN, ISO_MAX);
}
static void set_film(int code) { keep(0, FILM, clamp(code, ISO_MIN, ISO_MAX) - 5); }
static int comp(void)                          /* flash compensation in thirds: + is more light on the film */
{
    int z = OWN->kept[2] & COMP;
    return whole(clamp(z & 1 ? (z + 1) / 2 : -(z / 2), -COMP_MAX, COMP_MAX));
}
static int marked(void)                        /* the marked aperture in full stops from f/1 */
{
    int s = OWN->kept[1] & APERTURE;
    return s ? clamp(s, STOP_MIN, STOP_MAX) : DEFAULT_STOP;
}
static void mark(int stop) { keep(1, APERTURE, clamp(stop, STOP_MIN, STOP_MAX)); }

/* The firmware's own steps of the power byte, tenths -> thirds. */
static const u8 LADDER[POWER_MAX] = {
    2, 6, 9, 12, 16, 19, 22, 26, 29, 32, 36, 39, 42, 46, 49, 52, 56, 59, 62, 66, 69
#ifdef LOW_POWER_512
    , 72, 76, 79, 82, 86, 89
#endif
};

static int power(void)                         /* the flash's power in thirds of a stop under full */
{
    int p = POWER, thirds = 0, i;
    for (i = 0; i < POWER_MAX; i++)
        thirds += p > LADDER[i];
    return thirds;
}
static void set_power(int thirds)
{
    static const u8 tenths[3] = { 0, 3, 7 };
    int p;
    thirds = clamp(thirds, 0, POWER_MAX);
    p = thirds / 3 * 10 + tenths[thirds % 3];
    if (POWER != p)
        POWER = p;
}
/* The three numbers on the screen are always ones the flash can give. While the
   distance is what stays, the flash follows the marked aperture; where that would
   ask for more than all of its light, or less than the least, the distance ends.
   Else the power is only kept on the steps in use (it may come from TTL or a
   camera with a tenth on it). */
static void follow(void)
{
    if (OWN->sel >= ON_DISTANCE) {
        OWN->sum = clamp(whole(OWN->sum), 3 * marked(), 3 * marked() + POWER_MAX);
        set_power(OWN->sum - 3 * marked());
    } else if (POWER <= POWER_TENTHS_MAX)
        set_power(whole(power()));
}

/* ---- our widgets, in the order they are made (later ones lie on top) ------
   The two layouts share them: what is a row of the table in one is a slider in
   the other, and the cells are the sliders' small neighbours. */
enum { W_PAPER,                                /* covers the stock screen, or all of it below Godox's top bar */
       W_BAR_ISO,                              /* the film speed, written into Godox's top bar */
#ifndef NO_BOUNCE
       W_STAGE,                                /* Bounce: the whole screen, made last so that it lies on top of everything */
#endif
       W_TAPE_P,                               /* sliders: the power's ground */
       W_ROW_F, W_ROW_V,                       /* the aperture's and the distance's ground: a table row, or a slider. Child 0: its marked cell, or the shaded stretch */
       W_BOX_P, W_BOX_F, W_BOX_D,              /* the outlines of the three large numbers */
       W_P_PRE, W_P_NUM, W_F_PRE, W_F_NUM, W_D_NUM, W_D_UNIT,   /* 1/ 16   f/ 8   0.9 m */
       W_LBL_F, W_LBL_V,                       /* table: the rows' labels at the left */
       W_F0, W_V0 = W_F0 + COLUMNS,            /* table: the cells, apertures then values. Sliders: the neighbours, */
       W_X0 = W_V0 + COLUMNS, W_X1,            /* four to a slider, with these two more */
       W_OUTLINE,                              /* table: around the marked column. Sliders: the frame of the one the wheel is on */
       W_LINE,                                 /* the settings: a box per line. Child 0: its name, 1: its value; compensation also 2: track, 3: fill, 4: middle, 5: knob */
       W_COUNT = W_LINE + LINES };

static obj **user_data(obj *o) { return (obj **)((u8 *)o + 0x10); }

static void collect(obj **w)                   /* walk the chain once */
{
    obj *o = *user_data(VALUE_BOX);
    int i;
    for (i = 0; i < W_COUNT; i++) {
        w[i] = o;
        if (i < W_COUNT - 1)
            o = *user_data(o);
    }
}

static void prop(obj *o, int id, u32 value) { lv_obj_set_local_style_prop(o, id, value, 0); }

static void show(obj *o, int on)
{
    if (on) lv_obj_clear_flag(o, HIDDEN);
    else    lv_obj_add_flag(o, HIDDEN);
}

static void place(obj *o, int x, int y, int w, int h)
{
    lv_obj_set_size(o, w, h);
    lv_obj_align(o, TOP_LEFT, x, y);
}

/* a box with nothing drawn until it is given a colour; a touch goes through it */
static obj *new_box(obj *parent, int radius, int border)
{
    obj *o = lv_obj_create(parent);
    lv_obj_clear_flag(o, SCROLLABLE | CLICKABLE);
    prop(o, P_RADIUS, radius);
    prop(o, P_BG_OPA, 0);
    prop(o, P_BORDER_WIDTH, border);
    prop(o, P_BORDER_OPA, 0);
    prop(o, P_PAD_TOP, 0);
    prop(o, P_PAD_BOTTOM, 0);
    prop(o, P_PAD_LEFT, 0);
    prop(o, P_PAD_RIGHT, 0);
    return o;
}

static obj *filled(obj *box) { prop(box, P_BG_OPA, 255); return box; }

static obj *new_label(obj *parent, const void *font, const char *text)
{
    obj *o = lv_label_create(parent);
    prop(o, P_TEXT_FONT, (u32)(unsigned long)font);
    lv_label_set_text(o, text);
    return o;
}

static void outline(obj *box, int on, u32 colour)
{
    prop(box, P_BORDER_COLOR, colour);
    prop(box, P_BORDER_OPA, on ? 255 : 0);
}

static void tint(obj *label, u32 colour) { prop(label, P_TEXT_COLOR, colour); }
static void ground(obj *box, u32 colour) { prop(box, P_BG_COLOR, colour); }
static void typeface(obj *label, const void *font) { prop(label, P_TEXT_FONT, (u32)(unsigned long)font); }

/* everything's place, in screen pixels (320 x 172, rounded glass: keep the corners clear) */
enum { TOP_BAR = 30,                           /* Godox's own: nothing in it reaches below y 26 */
       PRE_1_W = 17 + 3, PRE_F_W = 13 + 3, UNIT_M_W = 14 + 3, UNIT_FT_W = 11 + 3,   /* "1/", "f/", "m", "ft" with their gap */
       /* the table */
       LINE_Y = 34, LINE_H = 44, BOX_P_X = 12, BOX_P_W = 104, BOX_F_X = 120, BOX_F_W = 92, BOX_D_X = 216, BOX_D_W = 94,
       TABLE_X = 30, PITCH = 56, ROW_F = 84, ROW_V = 122, ROW_H = 36, CELL_Y = 6, LABEL_Y = 12,
       /* the sliders */
       TAPE_X = 8, TAPE_W = 304, TAPE_H = 48, TAPE_P = 10, TAPE_F = 62, TAPE_D = 114, SIDE = 51, MID = 100, MID_X = TAPE_X + 2 * SIDE,
       /* the settings: x, width and height of a box; where they are is in LINE_AT */
       S_LEFT = 8, S_RIGHT = 162, S_HALF = 150, S_FULL = 304, S_H = 25, S_Y = 29, S_DY = 28,   /* five rows */
       KNOB_MID = 160, KNOB_STEP = 8 };        /* compensation: its zero, and pixels to a third */

static const struct { u8 x, y; u16 w; const char *name; } LINE_AT[LINES] = {
    { S_LEFT, S_Y, S_HALF, "ISO" },    { S_RIGHT, S_Y, S_HALF, "Steps" },
    { S_LEFT, S_Y + S_DY, S_FULL, "Comp." },
    { S_LEFT, S_Y + 2 * S_DY, S_HALF, "Layout" }, { S_RIGHT, S_Y + 2 * S_DY, S_HALF, "Screen" },
    { S_LEFT, S_Y + 3 * S_DY, S_HALF, "Touch" },  { S_RIGHT, S_Y + 3 * S_DY, S_HALF, "Units" },
    { S_LEFT, S_Y + 4 * S_DY, S_FULL, "On a TTL camera" } };

static void c_swipe(void *event);
static void flip(int up);
static void c_touch(void *event);
#ifndef NO_BOUNCE
static void c_paint(void *event);
#endif

/* the widgets a finger can work, when touch is on */
static int is_touchable(int i) { return (i >= W_TAPE_P && i <= W_BOX_D) || i >= W_LINE; }

static void build(void)
{
    obj *w[W_COUNT], *scr = MAIN_SCREEN;
    int i;

    w[W_PAPER] = filled(new_box(scr, 0, 0));
    w[W_BAR_ISO] = new_label(scr, TEXT_17, "");
    lv_obj_align(w[W_BAR_ISO], TOP_LEFT, 84, 6);
    tint(w[W_BAR_ISO], DARK.set);              /* the bar stays dark in both looks */

    for (i = W_TAPE_P; i <= W_ROW_V; i++) {
        w[i] = filled(new_box(scr, 6, 0));
        prop(w[i], P_CLIP_CORNER, 1);          /* what lies in it ends at its round corners */
    }
    filled(new_box(w[W_ROW_F], 0, 0));
    filled(new_box(w[W_ROW_V], 0, 0));
    for (i = W_BOX_P; i <= W_BOX_D; i++)
        w[i] = new_box(scr, 10, 2);
    w[W_P_PRE]  = new_label(scr, TEXT_20, "1/");
    w[W_P_NUM]  = new_label(scr, OWN_FONT_32, "");
    w[W_F_PRE]  = new_label(scr, TEXT_20, "f/");
    w[W_F_NUM]  = new_label(scr, OWN_FONT_32, "");
    w[W_D_NUM]  = new_label(scr, OWN_FONT_32, "");
    w[W_D_UNIT] = new_label(scr, TEXT_17, "m");
    w[W_LBL_F] = new_label(scr, TEXT_17, "f/");
    lv_obj_align(w[W_LBL_F], TOP_LEFT, 10, ROW_F + LABEL_Y);
    w[W_LBL_V] = new_label(scr, TEXT_17, "m");
    for (i = W_F0; i <= W_X1; i++)
        w[i] = new_label(scr, OWN_FONT, "");
    w[W_OUTLINE] = new_box(scr, 8, 2);
    prop(w[W_OUTLINE], P_BORDER_OPA, 255);

    for (i = 0; i < LINES; i++) {
        obj *box = w[W_LINE + i] = new_box(scr, 9, 2);
        place(box, LINE_AT[i].x, LINE_AT[i].y, LINE_AT[i].w, S_H);
        lv_obj_align(new_label(box, TEXT_17, LINE_AT[i].name), LEFT_MID, 8, 0);
        lv_obj_align(new_label(box, TEXT_20, ""), RIGHT_MID, -8, 0);
        if (i == LINE_COMP) {
            place(filled(new_box(box, 2, 0)), KNOB_MID - COMP_MAX * KNOB_STEP, 9, 2 * COMP_MAX * KNOB_STEP, 4);
            filled(new_box(box, 2, 0));
            place(filled(new_box(box, 0, 0)), KNOB_MID - 1, 4, 2, 14);
            filled(new_box(box, 5, 0));
        }
    }
    for (i = 0; i < W_COUNT; i++)
        if (is_touchable(i))
            lv_obj_add_event_cb(w[i], c_touch, ANY_EVENT, 0);
#ifndef NO_BOUNCE
    w[W_STAGE] = filled(new_box(scr, 0, 0));
    ground(w[W_STAGE], 0);
    place(w[W_STAGE], 0, 0, 320, 172);
    lv_obj_add_event_cb(w[W_STAGE], c_paint, DRAW_MAIN, 0);
#endif

    for (i = 0; i < W_COUNT - 1; i++)
        *user_data(w[i]) = w[i + 1];
    *user_data(w[W_COUNT - 1]) = (obj *)(unsigned long)0xFFFFFFFFu;   /* the last one keeps what was drawn; this is "nothing yet" */
    *user_data(VALUE_BOX) = w[0];

    /* swipes go to the screen. Its own user-data word says the screen has our
       routine already, should the firmware keep the screen and remake only
       what is on it. */
    if (!*user_data(scr)) {
        lv_obj_add_event_cb(scr, c_swipe, GESTURE, 0);
        *user_data(scr) = scr;
    }
}

/* ---- the arithmetic --------------------------------------------------------
 * Thirds of a stop. A third of a stop of light is 4 "h"; a distance doubles
 * every 24 h and counts from 1 m:
 *     distance = level - 4 x (power + aperture), both in thirds of a stop
 * where level is guide number x film speed, less the compensation. So one
 * number, the sum of power and aperture, is the distance: that is what sum keeps
 * while the distance stays. Apertures are whole stops always; power and distance
 * step by the stop or by the third. */
static const u8 ROOT24[24] = { 100, 103, 106, 109, 112, 116, 119, 122, 126, 130, 133, 137,
                               141, 146, 150, 154, 159, 163, 168, 173, 178, 183, 189, 194 };  /* 100 x 2^(k/24) */
/* GN_OPEN, GN_WIDE: 24 x log2 of the guide number in metres, as Godox's own tables have it (models/) */

static int level(void) { return (GN_LOW ? GN_WIDE : GN_OPEN) + 4 * (film() - 12 - comp()); }

static int centimetres(int h)
{
    int octave = h >= 0 ? h / 24 : -((23 - h) / 24);
    int cm = ROOT24[h - 24 * octave];
    return octave >= 0 ? cm << octave : cm >> -octave;
}

/* 5.6, or 11 from ten up; metres or feet. Returns how wide it is, in half digits. */
static int show_distance(obj *label, int sum)
{
    int cm = centimetres(level() - 4 * sum);
    int tenths = feet() ? (cm * 328 + 500) / 1000 : (cm + 5) / 10;
    if (tenths < 100) {
        lv_label_set_text_fmt(label, "%d.%d", tenths / 10, tenths % 10);
        return 5;
    }
    tenths = (tenths + 5) / 10;
    lv_label_set_text_fmt(label, "%d", tenths);
    return tenths < 100 ? 4 : 6;
}

static int show_name(obj *label, const char *name)   /* the same for a name from a table */
{
    int halves = 0;
    const char *s;
    for (s = name; *s; s++)
        halves += *s == '.' ? 1 : 2;
    lv_label_set_text(label, name);
    return halves;
}

static const char *const STOP_NAME[STOP_LAST + 1] = { "1", "1.4", "2", "2.8", "4", "5.6", "8", "11", "16", "22",
    "32", "45", "64" };
static const char *const POWER_NAME[POWER_MAX + 1] = {
    "1", "1.3", "1.6", "2", "2.5", "3.2", "4", "5", "6.3", "8",
    "10", "13", "16", "20", "25", "32", "40", "50", "64", "80", "100", "128"
#ifdef LOW_POWER_512
    , "160", "200", "256", "320", "400", "512"
#endif
};   /* thirds, written like shutter speeds */

/* ---- drawing -------------------------------------------------------------- */

/* a large number with its sign in front or its unit behind, as one group in the
   middle of a box x, w, its digits' top at y */
static void group(obj *pre, int pre_w, obj *num, int halves, obj *unit, int unit_w, int x, int w, int y)
{
#ifdef STOCK_FONTS
    int num_w = (halves * 23 + 1) / 2, at = x + (w - pre_w - num_w - unit_w) / 2;
    if (pre)
        lv_obj_align(pre, TOP_LEFT, at, y + 14);
    lv_obj_align(num, TOP_LEFT, at + pre_w, y);
    if (unit)
        lv_obj_align(unit, TOP_LEFT, at + pre_w + num_w + 3, y + 16);
#else
    int num_w = halves * HALF_32, at = x + (w - pre_w - num_w - unit_w) / 2;
    if (pre)
        lv_obj_align(pre, TOP_LEFT, at, y + 13);   /* 32, 20 and 17 px text on one baseline */
    lv_obj_align(num, TOP_LEFT, at + pre_w, y);
    if (unit)
        lv_obj_align(unit, TOP_LEFT, at + pre_w + num_w + 3, y + 15);
#endif
}

/* The three large numbers, each in the box x[i], w[i], y[i], h, digits from text_y down. */
typedef struct { u16 x[3], w[3], y[3], h, text_y; } boxes;
static void numbers(obj **w, const boxes *b, int p, int cur, int sum)
{
    int i;
    for (i = 0; i < 3; i++)
        place(w[W_BOX_P + i], b->x[i], b->y[i], b->w[i], b->h);
    group(w[W_P_PRE], PRE_1_W, w[W_P_NUM], show_name(w[W_P_NUM], POWER_NAME[p]), 0, 0, b->x[0], b->w[0], b->y[0] + b->text_y);
    group(w[W_F_PRE], PRE_F_W, w[W_F_NUM], show_name(w[W_F_NUM], STOP_NAME[cur]), 0, 0, b->x[1], b->w[1], b->y[1] + b->text_y);
    lv_label_set_text(w[W_D_UNIT], feet() ? "ft" : "m");
    group(0, 0, w[W_D_NUM], show_distance(w[W_D_NUM], sum), w[W_D_UNIT], feet() ? UNIT_FT_W : UNIT_M_W,
          b->x[2], b->w[2], b->y[2] + b->text_y);
}

static void colour3(obj **w, u32 power, u32 aperture, u32 distance)
{
    tint(w[W_P_PRE], power);
    tint(w[W_P_NUM], power);
    tint(w[W_F_PRE], aperture);
    tint(w[W_F_NUM], aperture);
    tint(w[W_D_NUM], distance);
    tint(w[W_D_UNIT], distance);
}

/* The layout "Table": the three numbers in a line, and under them five columns
   of apertures with what goes with each. The marked column stands still, the
   apertures move through it. The window is the row that can vary around it: the
   distances while the power stays, the apertures while the distance stays.
   Under is towards the far distances (the left) or the small apertures (the
   right), so the marked column's place differs. */
static void draw_table(obj **w, const look *c, int p, int cur, int sum)
{
    static const boxes line = { { BOX_P_X, BOX_F_X, BOX_D_X }, { BOX_P_W, BOX_F_W, BOX_D_W }, { LINE_Y, LINE_Y, LINE_Y }, LINE_H, 6 };
    int s = OWN->sel, md = s >= ON_DISTANCE, on_f = s & 1, at = md ? 3 : 1, small = 0, i;
    obj *o;

    numbers(w, &line, p, cur, sum);
    for (i = W_BOX_P; i <= W_BOX_D; i++)
        prop(w[i], P_BG_OPA, 0);
    /* what has the wheel has the outline; the answer is the one in colour */
    outline(w[W_BOX_P], s == ON_POWER, c->amber);
    outline(w[W_BOX_F], on_f, c->ap);
    outline(w[W_BOX_D], s == ON_DISTANCE, c->dist);
    colour3(w, md ? c->amber : s == ON_POWER ? c->ink : c->set, on_f ? c->ink : c->set,
            !md ? c->dist : s == ON_DISTANCE ? c->ink : c->set);

    show(w[W_TAPE_P], 0);
    show(w[W_X0], 0);
    show(w[W_X1], 0);
    tint(w[W_LBL_F], c->quiet);
    tint(w[W_LBL_V], c->quiet);
    lv_label_set_text(w[W_LBL_V], md ? "1/" : feet() ? "ft" : "m");
    lv_obj_align(w[W_LBL_V], TOP_LEFT, md ? 10 : 12, ROW_V + LABEL_Y);
    /* a row's marked cell is 1 px in at the sides and taller than the row on the
       side of the other row, where the row cuts it off: only its outer corners
       are round, like the outline's */
    for (i = 0; i < 2; i++) {
        o = w[W_ROW_F + i];
        place(o, TABLE_X, i ? ROW_V : ROW_F, PITCH * COLUMNS, ROW_H);
        prop(o, P_RADIUS, 6);
        o = lv_obj_get_child(o, 0);
        place(o, at * PITCH + 1, i ? -8 : 0, PITCH - 2, ROW_H + 8);
        prop(o, P_RADIUS, 8);
    }
    prop(w[W_ROW_F], P_BG_OPA, md ? 255 : 0);  /* unseen while the power stays, but there for a finger */
    ground(w[W_ROW_F], c->ap_row);
    o = lv_obj_get_child(w[W_ROW_F], 0);
    show(o, md);
    ground(o, c->ap_cell);
    ground(w[W_ROW_V], md ? c->strip : c->dist_row);
    o = lv_obj_get_child(w[W_ROW_V], 0);
    show(o, !md);                              /* while the distance stays, the marked power is in colour instead */
    ground(o, c->dist_cell);
    for (i = 0; i < COLUMNS; i++) {
        int st = cur - at + i, here = i == at, centre = TABLE_X + i * PITCH + PITCH / 2 - 160, dash = 0;
        obj *f = w[W_F0 + i], *v = w[W_V0 + i];
        lv_obj_align(f, TOP_MID, centre, ROW_F + CELL_Y);
        lv_obj_align(v, TOP_MID, centre, ROW_V + CELL_Y);
        typeface(f, OWN_FONT);
        tint(f, md ? (here ? c->on_cell : c->ink) : (here ? c->ink : c->set));
        tint(v, md ? (here ? c->amber : c->ink) : (here ? c->on_cell : c->ink));
        if (st < 0 || st > STOP_LAST) {        /* off the end of the aperture scale: an empty column */
            lv_label_set_text(f, "");
            lv_label_set_text(v, "");
            continue;
        }
        lv_label_set_text(f, STOP_NAME[st]);
        if (!md) {                             /* three digits and more run into each other: then the row is in small ones */
            if (show_distance(v, p + 3 * st) >= 6)
                small = 1;                     /* the first column is the farthest, so this is known in time */
        }
        else if (sum - 3 * st < 0 || sum - 3 * st > POWER_MAX)
            dash = 1;                          /* more, or less, than the flash has */
        else
            lv_label_set_text(v, POWER_NAME[sum - 3 * st]);
        typeface(v, dash || small ? TEXT_20 : OWN_FONT);   /* our digits have no dash */
        lv_obj_align(v, TOP_MID, centre, ROW_V + CELL_Y + small);
        if (dash)
            lv_label_set_text(v, "-");
    }
    place(w[W_OUTLINE], TABLE_X + at * PITCH + 1, ROW_F - 1, PITCH - 2, ROW_V + ROW_H - ROW_F + 2);
    prop(w[W_OUTLINE], P_RADIUS, 8);
    prop(w[W_OUTLINE], P_BORDER_WIDTH, 2);
    outline(w[W_OUTLINE], 1, on_f ? c->ink : c->idle);
}

/* The layout "Sliders": power, aperture and distance one under the other, each
   with its value large in the middle and the next two steps small on either
   side. More light is to the left on all three: more power, a wider aperture,
   a farther distance. Each has its own colour, whatever SET does: power orange,
   aperture green, distance blue, with black digits. The one the wheel is on has
   a thick frame, white on the dark screen and black on the light one. The shaded
   stretch is what negative film still takes, one stop under to three over, along
   the apertures and along the distances. */
static void draw_sliders(obj **w, const look *c, int p, int cur, int sum)
{
    static const boxes mid = { { MID_X, MID_X, MID_X }, { MID, MID, MID }, { TAPE_P, TAPE_F, TAPE_D }, TAPE_H, 8 };
    static const u16 tape_y[3] = { TAPE_P, TAPE_F, TAPE_D };
    static const signed char steps[4] = { -2, -1, 1, 2 };
    static const u16 cell_x[4] = { TAPE_X, TAPE_X + SIDE, MID_X + MID, MID_X + MID + SIDE };
    const u32 own[3] = { c->amber, c->ap_cell, c->dist_cell };
    int s = OWN->sel, st = step(), t, j;
    int wheel = s == ON_POWER ? 0 : s == ON_DISTANCE ? 2 : 1;  /* which slider: 0 power, 1 aperture, 2 distance */
    obj *o;

    numbers(w, &mid, p, cur, sum);
    for (t = 0; t < 3; t++) {
        o = w[W_BOX_P + t];
        ground(o, own[t]);
        prop(o, P_BG_OPA, 255);
        outline(o, 1, own[t]);
    }
    colour3(w, 0x0000, 0x0000, 0x0000);

    show(w[W_LBL_F], 0);
    show(w[W_LBL_V], 0);
    o = w[W_OUTLINE];                          /* here: the frame around the slider the wheel is on */
    place(o, TAPE_X, tape_y[wheel], TAPE_W, TAPE_H);
    prop(o, P_RADIUS, 10);
    prop(o, P_BORDER_WIDTH, 3);
    outline(o, 1, c->ink);
    /* the shaded stretch, in steps either side of the middle: on the aperture
       three stops wider to one smaller, on the distance one stop farther to
       three closer. A slider shows two steps each way; the rest runs off it. */
    for (t = 0; t < 3; t++) {
        int lo = t == 1 ? -2 : clamp(-3 / st, -2, 2), hi = t == 1 ? 1 : 2;
        o = w[W_TAPE_P + t];
        show(o, 1);
        place(o, TAPE_X, tape_y[t], TAPE_W, TAPE_H);
        prop(o, P_RADIUS, 10);
        prop(o, P_BG_OPA, 255);
        ground(o, c->strip);
        if (t) {
            int from = lo == -2 ? 0 : SIDE, to = hi == 2 ? TAPE_W : TAPE_W - SIDE;
            o = lv_obj_get_child(o, 0);
            show(o, 1);
            place(o, from, 0, to - from, TAPE_H);
            prop(o, P_RADIUS, 0);
            ground(o, t == 1 ? c->ap_row : c->dist_row);
        }
        for (j = 0; j < 4; j++) {
            int k = steps[j], v;
            o = w[W_F0 + 4 * t + j];
            show(o, 1);
            typeface(o, TEXT_20);
            lv_obj_align(o, TOP_MID, cell_x[j] + SIDE / 2 - 160, tape_y[t] + 14);
            tint(o, t && k >= lo && k <= hi ? c->ink : k == 1 || k == -1 ? c->near : c->far);
            if (t == 2) {
                show_distance(o, sum + k * st);
                continue;
            }
            v = t ? cur + k : p + k * st;
            lv_label_set_text(o, v < 0 || v > (t ? STOP_LAST : POWER_MAX) ? "" : t ? STOP_NAME[v] : POWER_NAME[v]);
        }
    }
}

#ifndef NO_BOUNCE
static int playing(void) { return OWN->play == PLAYING; }
#else
static int playing(void) { return 0; }
#endif

static void draw_settings(obj **w, const look *c, int iso)
{
    int i, k = comp(), part = k < 0 ? -k : k;
    for (i = 0; i < LINES; i++) {
        obj *box = w[W_LINE + i], *value = lv_obj_get_child(box, 1);
        int on = OWN->line == i;
        outline(box, 1, on ? c->amber : c->faint);
        tint(lv_obj_get_child(box, 0), on ? c->set : c->quiet);
        tint(value, on ? c->ink : c->set);
        switch (i) {
        case LINE_ISO:
#ifndef NO_BOUNCE
            if (OWN->play == OFFERED) lv_label_set_text(value, "Bounce");
            else                      lv_label_set_text_fmt(value, "%d", iso);
#else
            lv_label_set_text_fmt(value, "%d", iso);
#endif
            break;
        case LINE_STEPS:  lv_label_set_text(value, step() == 3 ? "1 stop" : "1/3 stop"); break;
        case LINE_LAYOUT: lv_label_set_text(value, sliders() ? "Sliders" : "Table"); break;
        case LINE_SCREEN: lv_label_set_text(value, light() ? "Light" : "Dark"); break;
        case LINE_TOUCH:  lv_label_set_text(value, touch() ? "On" : "Off"); break;
        case LINE_UNITS:  lv_label_set_text(value, feet() ? "Feet" : "Meters"); break;
        case LINE_CAMERA: lv_label_set_text(value, ignoring() ? "Calculator" : "Godox"); break;
        case LINE_COMP:
            if (k)
                lv_label_set_text_fmt(value, "%s%d.%d", k < 0 ? "-" : "+", part / 3, part % 3 * 10 / 3);
            else
                lv_label_set_text(value, "0");
            ground(lv_obj_get_child(box, 2), c->faint);
            ground(lv_obj_get_child(box, 3), c->amber);
            place(lv_obj_get_child(box, 3), KNOB_MID + (k < 0 ? k * KNOB_STEP : 0), 9, part * KNOB_STEP, 4);
            show(lv_obj_get_child(box, 3), k != 0);
            ground(lv_obj_get_child(box, 4), c->idle);
            ground(lv_obj_get_child(box, 5), k || on ? c->amber : c->set);
            place(lv_obj_get_child(box, 5), KNOB_MID + k * KNOB_STEP - 5, 2, 10, 18);
        }
    }
}

static void draw(int active)
{
    static const u16 iso[ISO_MAX - ISO_MIN + 1] = { 25, 32, 40, 50, 64, 80, 100, 125, 160, 200, 250, 320, 400,
        500, 640, 800, 1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6400 };
    const look *c = light() ? &LIGHT : &DARK;
    int second = OWN->page, whole_screen = !second && sliders(), i;
    obj *w[W_COUNT];

    collect(w);
    for (i = 0; i < W_COUNT; i++)
#ifndef NO_BOUNCE
        show(w[i], playing() ? active && i == W_STAGE : active && i != W_STAGE && (i == W_PAPER || (i == W_BAR_ISO ? !whole_screen : (i >= W_LINE) == second)));
#else
        show(w[i], active && (i == W_PAPER || (i == W_BAR_ISO ? !whole_screen : (i >= W_LINE) == second)));
#endif
    show(BTN_MINUS, !active);                  /* the three stock parts that take touch */
    show(BTN_PLUS, !active);
    show(PW_SLIDER, !active);
    if (PULL_DOWN) {                           /* on the settings a swipe down is ours: Godox's panel stays up */
        if (active && (second || playing()))
            lv_obj_clear_flag(PULL_DOWN, SCROLLABLE);
        else
            lv_obj_add_flag(PULL_DOWN, SCROLLABLE);
    }
    if (!active || playing())
        return;
    for (i = 0; i < W_COUNT; i++)              /* in the sliders the strips take the finger, not the boxes on them */
        if (is_touchable(i)) {
            if (touch() && !(whole_screen && i >= W_BOX_P && i <= W_BOX_D))
                lv_obj_add_flag(w[i], CLICKABLE);
            else
                lv_obj_clear_flag(w[i], CLICKABLE);
        }
    ground(w[W_PAPER], c->paper);
    place(w[W_PAPER], 0, whole_screen ? 0 : TOP_BAR, 320, whole_screen ? 172 : 172 - TOP_BAR);
    lv_label_set_text_fmt(w[W_BAR_ISO], "ISO %d", iso[film() - ISO_MIN]);
    if (second)
        draw_settings(w, c, iso[film() - ISO_MIN]);
    else {
        int p, cur = marked();
        follow();
        p = power();
        (sliders() ? draw_sliders : draw_table)(w, c, p, cur, OWN->sel >= ON_DISTANCE ? OWN->sum : p + 3 * cur);
    }
}

/* The main screen is up, and alive, when its value box (or the power slider
   under it) holds SET's focus. */
static int main_screen_up(void)
{
#ifdef HOST_TEST
    return SCREEN_NO == 0;
#else
    u32 *group = DIAL_GROUP, *entry;
    obj *focus;
    if (SCREEN_NO != 0 || !group)
        return 0;
    entry = (u32 *)group[3];
    if (!entry || !(focus = (obj *)*entry))
        return 0;
    return focus == VALUE_BOX || focus == PW_SLIDER;
#endif
}

static int ours_now(void) { return !talking() && FLASH_MODE == 1 && main_screen_up() && *user_data(VALUE_BOX); }

#ifdef LOW_POWER_512
int c_analog_active(void) { own(); return ours_now(); }
#endif

/* ---- changing things ------------------------------------------------------ */

enum { Q_POWER, Q_APERTURE, Q_DISTANCE };

/* Put the selection on one of the three. */
static void choose(int q)
{
    if (q == Q_POWER)
        OWN->sel = ON_POWER;
    else if (q == Q_APERTURE)
        OWN->sel = OWN->sel >= ON_DISTANCE ? ON_AP_DISTANCE : ON_AP_POWER;
    else {
        if (OWN->sel < ON_DISTANCE)
            OWN->sum = power() + 3 * marked();     /* the distance takes over as it stands: nothing jumps */
        OWN->sel = ON_DISTANCE;
    }
}

/* Move one of the three by k steps towards its right-hand neighbour: less power,
   a smaller aperture, a nearer distance. */
static void shift(int q, int k)
{
    if (q == Q_POWER)
        set_power(power() + k * step());
    else if (q == Q_APERTURE && OWN->sel >= ON_DISTANCE)
        mark(clamp(marked() + k, (OWN->sum - POWER_MAX + 2) / 3, OWN->sum / 3));   /* no farther than the flash can follow */
    else if (q == Q_APERTURE)
        mark(marked() + k);
    else
        OWN->sum = clamp(OWN->sum + k * step(), 3 * marked(), 3 * marked() + POWER_MAX);
    follow();                                  /* the flash is right at once, not at the next redraw */
}

static void set_comp(int thirds)
{
    int was = comp(), now = whole(clamp(thirds, -COMP_MAX, COMP_MAX));
    keep(2, COMP, now > 0 ? 2 * now - 1 : -2 * now);
    if (OWN->sel >= ON_DISTANCE)               /* the distance stays, so the power makes the difference */
        OWN->sum = clamp(OWN->sum - (now - was), 3 * STOP_MIN, 3 * STOP_MAX + POWER_MAX);
    follow();
}

#ifndef NO_BOUNCE
/* Bounce. Offered: one click past the highest film speed; SET there starts it. The
   film speed goes back to what it was before all those clicks, whether it was played
   or only found. */
static void no_game(void)
{
    if (OWN->play != NO_GAME) {
        OWN->play = NO_GAME;
        keep(0, FILM, OWN->film_was);
    }
}
static void new_game(void)
{
    keep(0, FILM, OWN->film_was);
    OWN->page = OWN->line = 0;
    OWN->play = PLAYING;
    bounce_start(GAME, NOW);
    GAME->best_before = OWN->kept[3] & BEST;
}
void bounce_dirty(int x0, int y0, int x1, int y1)
{
    area a;
    obj *w[W_COUNT];
    a.x0 = clamp(x0, 0, 319), a.y0 = clamp(y0, 0, 171), a.x1 = clamp(x1, 0, 319), a.y1 = clamp(y1, 0, 171);
    if (a.x0 > a.x1 || a.y0 > a.y1)
        return;
    collect(w);
    lv_obj_invalidate_area(w[W_STAGE], &a);
}
static void c_paint(void *event)
{
    const draw_ctx *d = EVENT_PARAM(event);
    canvas c;
    own();
    if (!playing() || !d)
        return;
    c.pixels = d->buf;
    c.left = d->buf_area->x0, c.top = d->buf_area->y0;
    c.stride = d->buf_area->x1 - d->buf_area->x0 + 1;
    c.x0 = d->clip->x0, c.y0 = d->clip->y0, c.x1 = d->clip->x1, c.y1 = d->clip->y1;
    bounce_paint(GAME, &c);
}
static void game_time(void)                    /* every 25 ms or so */
{
    int over = GAME->phase == OVER;
    bounce_frame(GAME, NOW);
    if (GAME->phase == OVER && !over && bounce_score(GAME) > (OWN->kept[3] & BEST))
        keep(3, BEST, bounce_score(GAME));     /* only now: one save a game at the most */
}
#else
static void no_game(void) {}
#endif

static void change(int line, int dir)          /* one click on a line of the settings */
{
    switch (line) {
    case LINE_ISO:
#ifndef NO_BOUNCE
        if (OWN->play == OFFERED) {
            if (dir < 0)
                OWN->play = NO_GAME;           /* the highest film speed again */
        } else if (dir > 0 && film() == ISO_MAX)
            OWN->play = OFFERED;
        else
            set_film(film() + dir);
#else
        set_film(film() + dir);
#endif
        break;
    case LINE_COMP:   set_comp(comp() + dir * step()); break;
    case LINE_STEPS:  keep(0, THIRDS_ON, ~OWN->kept[0] & THIRDS_ON); follow(); break;   /* back on whole stops at once */
    case LINE_SCREEN: keep(0, LIGHT_ON, ~OWN->kept[0] & LIGHT_ON); break;
    case LINE_LAYOUT: keep(1, TABLE_ON, ~OWN->kept[1] & TABLE_ON); break;
    case LINE_TOUCH:  keep(1, TOUCH_ON, ~OWN->kept[1] & TOUCH_ON); break;
    case LINE_CAMERA: keep(4, IGNORE_CAMERA, ~OWN->kept[4] & IGNORE_CAMERA); break;
    case LINE_UNITS:  keep(2, IN_FEET | IN_METRES, feet() ? IN_METRES : IN_FEET); break;
    }
}

/* ---- called from entry.S, and by LVGL ------------------------------------- */

/* After every read of SET, from LVGL's own timer: so widgets may be touched here. */
void c_read(u8 *record, int set_before)
{
    int active, i;
    u32 now = 0;
    obj *w[W_COUNT];

    own();
    if (!main_screen_up()) {
#ifdef KEEP_STOCK_LOCK
        /* Allow 2s hold-SET to lock/unlock with the padlock overlay on Gr/RX screens too. */
        if (SCREEN_NO == 1 || SCREEN_NO == 2) {
            if (record[0xE] == 1 && !set_before) {
                OWN->set_at = NOW;
                OWN->set_used = 0;
            } else if (record[0xE] == 1 && !OWN->set_used && NOW - OWN->set_at >= 2000) {
                OWN->set_used = 1;
                FW(0x0808FDBE, void, void)();
            }
        }
#endif
        return;                                /* another screen: nothing here is ours */
    }
    active = !talking() && FLASH_MODE == 1;
    if (!active) {
        no_game();
        OWN->sel = OWN->page = OWN->line = 0;  /* next time M starts at the power again */
#ifdef KEEP_STOCK_LOCK
        if (record[0xE] == 1 && !set_before) {
            OWN->set_at = NOW;
            OWN->set_used = 0;
        } else if (record[0xE] == 1 && !OWN->set_used && NOW - OWN->set_at >= 2000) {
            OWN->set_used = 1;
            FW(0x0808FDBE, void, void)();
        }
#endif
    } else if (record[0xE] == 1 && !set_before) {  /* SET just went down */
        OWN->set_at = NOW;
#ifdef KEEP_STOCK_LOCK
        OWN->set_used = 0;
#else
        OWN->set_used = LOCKED != 0;           /* locked: this press is Godox's, to unlock */
#endif
#ifndef NO_BOUNCE
        if (OWN->set_used)
            ;
        else if (playing()) {                  /* the game fires at once */
            int over = GAME->phase == OVER;
            OWN->set_used = 1;
            bounce_set(GAME, NOW);
            if (over && GAME->phase != OVER)   /* another game: what there is to beat now */
                GAME->best_before = OWN->kept[3] & BEST;
        } else if (OWN->play == OFFERED) {
            OWN->set_used = 1;
            new_game();
        }
#endif
    } else if (record[0xE] == 1) {             /* SET held */
#ifndef KEEP_STOCK_LOCK
        if (!OWN->set_used && !LOCKED && NOW - OWN->set_at >= HOLD_MS) {
            OWN->set_used = 1;
            flip(!OWN->page);                  /* the settings, or back: no swipe needed */
        }
#else
        if (!OWN->set_used && NOW - OWN->set_at >= 2000) {
            OWN->set_used = 1;
            FW(0x0808FDBE, void, void)();
        } else if (LOCKED) {
            OWN->set_used = 1;                 /* Godox locked on this hold: don't step on release */
        }
#endif
    } else if (set_before && !OWN->set_used && !LOCKED) {   /* let go before that: one step */
        OWN->set_used = 1;
        if (OWN->page)
            OWN->line = (OWN->line + 1) % LINES;
        else if (OWN->sel == ON_AP_POWER)
            choose(Q_DISTANCE);
        else
            OWN->sel = (OWN->sel + 1) & 3;
    }

    if (!*user_data(VALUE_BOX)) {
        if (!active)
            return;                            /* nothing to show, nothing to make */
        build();
    }
    collect(w);
    /* Redraw only when something the widgets show has changed: the last widget
       keeps a number made of all of it. Down is 0: one drawing takes ours away. */
    if (active) {
        const u8 shown[] = { OWN->kept[0], OWN->kept[1], OWN->kept[2], OWN->kept[4], OWN->sum, OWN->sel, OWN->page, OWN->line,
                             POWER, FEET, GN_LOW
#ifndef NO_BOUNCE
                             , OWN->play
#endif
                           };
        for (i = 0; i < (int)sizeof shown; i++)
            now = (now ^ shown[i]) * 0x01000193u;
        now = (now & 0x3FFFFFFFu) | 0x40000000u;
    }
    if ((u32)(unsigned long)*user_data(w[W_COUNT - 1]) != now) {
        *user_data(w[W_COUNT - 1]) = (obj *)(unsigned long)now;
        draw(active);
    }
#ifndef NO_BOUNCE
    if (active && playing())
        game_time();
#endif
}

/* A swipe. Up: the settings, or back. Down: back (on the main page it is Godox's panel that comes). */
/* Our settings up (1) or down (0): by a swipe, or by holding SET. */
static void flip(int up)
{
    no_game();
#ifndef NO_BOUNCE
    if (up && !OWN->page)
        OWN->film_was = OWN->kept[0] & FILM;
#endif
    OWN->page = up;
}

static void c_swipe(void *event)
{
    int dir;
    (void)event;
    own();
    if (!ours_now())
        return;
    dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    if (playing() || (dir != SWIPE_UP && dir != SWIPE_DOWN))
        return;                                /* sideways: a finger on a strip, c_touch has it */
    OWN->moved = 1;                            /* lifting the finger is no tap */
    OWN->drag = 0;
    flip(dir == SWIPE_UP && !OWN->page);
}

/* A finger on one of our boxes, when touch is on. What is dragged follows the
   finger, a step at a time; a tap on a neighbour brings it to the middle, a tap
   on a number only selects it. */
static void c_touch(void *event)
{
    int code = lv_event_get_code(event), i, x, q, k, width, table = !sliders();
    void *indev = lv_indev_get_act();
    obj *w[W_COUNT], *at = lv_event_get_target(event);

    if (code == PRESSED) {
        OWN->moved = 0;
        OWN->drag = 0;
    }
    if ((code != PRESSING && code != SHORT_CLICKED) || !indev || !touch() || !ours_now() || playing())
        return;
    collect(w);
    for (i = 0; i < W_COUNT && w[i] != at; i++)
        ;
    if (i == W_COUNT || (i >= W_LINE) != OWN->page)
        return;
    x = S16(indev, POINT_X);
    if (code == PRESSING)
        OWN->drag += S16(indev, MOVED_X);
    else if (OWN->moved)
        return;                                /* the end of a drag or a swipe */

    if (i >= W_LINE) {
        int line = i - W_LINE, v;
        if (line != LINE_ISO && (code == SHORT_CLICKED || OWN->moved))
            no_game();                         /* on to another line: not that, then */
        if (code == SHORT_CLICKED) {
            OWN->line = line;
            if (line == LINE_COMP && x > LINE_AT[line].x + 70 && x < LINE_AT[line].x + 250)
                OWN->moved = 1;                /* on the track: the knob comes to the finger, below */
            else if (line != LINE_ISO && line != LINE_COMP)
                change(line, 1);
        }
        if (line == LINE_COMP && (OWN->moved || OWN->drag >= 2 * KNOB_STEP || OWN->drag <= -2 * KNOB_STEP)) {
            x -= LINE_AT[line].x + 2 + KNOB_MID;
            v = x >= 0 ? (x + KNOB_STEP / 2) / KNOB_STEP : -((KNOB_STEP / 2 - x) / KNOB_STEP);
            OWN->moved = 1;
            OWN->line = line;
            if (whole(clamp(v, -COMP_MAX, COMP_MAX)) != comp())
                set_comp(v);
        }
        if (line == LINE_ISO)
            for (; OWN->drag >= 20 || OWN->drag <= -20; OWN->drag += OWN->drag > 0 ? -20 : 20) {
                OWN->moved = 1;
                OWN->line = line;
                change(line, OWN->drag > 0 ? 1 : -1);
            }
        return;
    }

    q = i <= W_ROW_V ? i - W_TAPE_P : i - W_BOX_P;
    if (table && i <= W_ROW_V)
        q = Q_APERTURE;                        /* both rows of the table are its apertures' columns */
    if (code == SHORT_CLICKED) {
        if (!table)
            k = x < TAPE_X + SIDE ? -2 : x < MID_X ? -1 : x < MID_X + MID ? 0 : x < MID_X + MID + SIDE ? 1 : 2;
        else
            k = i <= W_ROW_V ? clamp((x - TABLE_X) / PITCH, 0, COLUMNS - 1) - (OWN->sel >= ON_DISTANCE ? 3 : 1) : 0;
        choose(q);
        if (k)
            shift(q, k);
        return;
    }
    width = table && i <= W_ROW_V ? PITCH : SIDE;
    for (; OWN->drag >= width || OWN->drag <= -width; OWN->drag += OWN->drag > 0 ? -width : width) {
        if (!OWN->moved)
            choose(q);
        OWN->moved = 1;
        shift(q, OWN->drag > 0 ? -1 : 1);
    }
}

/* One step of the wheel. Returns 1 when our screen took it. Up is more power
   (as the stock wheel has it), a smaller aperture, a farther distance. */
int c_dial(int dir)
{
    own();
    if (!ours_now() || WHEEL_IDLE || LOCKED)
        return 0;                              /* the stock handler knows what to do, or not to */
#ifndef NO_BOUNCE
    if (playing())
        bounce_dial(GAME, dir, NOW);
    else
#endif
    if (OWN->page)
        change(OWN->line, dir);
    else if (OWN->sel & 1)
        shift(Q_APERTURE, dir);
    else
        shift(OWN->sel == ON_POWER ? Q_POWER : Q_DISTANCE, -dir);
    return 1;
}

#ifndef NO_BOUNCE
/* MENU. Returns 1 when it was for us: out of the game. Anywhere else it is Godox's. */
int c_menu(void)
{
    own();
    if (!playing() || !ours_now())
        return 0;
    no_game();
    return 1;
}
#endif

/* Start-up, right after the firmware has unpacked its settings record. */
void c_load(void)
{
    int i;
    OWN->mark = 0;                             /* whatever the RAM came up with, or kept from before */
    own();
    for (i = 0; i < KEPT; i++)
        OWN->kept[i] = RAM8(A_PACKED - 80 + SPARE + i) >> 1;
}

/* The firmware has just packed its settings into buffer: ours go on top. */
void c_pack(u8 *buffer)
{
    int i;
    own();
    for (i = 0; i < KEPT; i++)
        buffer[SPARE + i] = (buffer[SPARE + i] & 1) | OWN->kept[i] << 1;
}

/* In place of the stock band drawer, on every pass of the screen refresh.
   Returns 1 when our screen is up and the strip is not to be drawn; on 0
   entry.S runs the stock drawer. */
int c_band(void)
{
    return !talking() && FLASH_MODE == 1 && BAND_HOLD != 1 && *user_data(VALUE_BOX);
}

#if !defined(HOST_TEST) && defined(LV_OBJ_DEL) && defined(LV_OBJ_IS_VALID)
void c_analog_free(void)
{
    obj *box = VALUE_BOX, *cur;
    int i;
    if (!box || !FW(LV_OBJ_IS_VALID, int, obj *)(box)) return;
    cur = *user_data(box);
    *user_data(box) = 0;
    for (i = 0; i < W_COUNT && cur && (unsigned long)cur != 0xFFFFFFFFu; i++) {
        obj *next = (i + 1 < W_COUNT) ? *user_data(cur) : 0;
        if (FW(LV_OBJ_IS_VALID, int, obj *)(cur))
            FW(LV_OBJ_DEL, void, obj *)(cur);
        cur = next;
    }
}
#endif

/* What this build was made with; tools/build.py --verify reads it back. */
#ifndef HOST_TEST
__attribute__((section(".record"), used))
static const u8 build_record[8] = { 'i', 'T', '3', 'd', DEFAULT_STOP, ISO_THIRDS & 0xFF, 0, VERSION };
#endif
