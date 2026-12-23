/* Runs patch/ui.c on a computer against stand-ins for the firmware's LVGL and RAM.

   Reads commands from standard input, one a line:
     set | dial N | swipe up|down | tap X Y | drag X Y DX | power TENTHS | mode 0|1|2
     camera 0|1 | feet 0|1 | rebuild | restart | show TITLE | dump FILE
   show prints the state in words, dump writes the widget tree for tools/render.py. */
typedef struct {
    unsigned mark;
    unsigned char kept[5], sum, sel, page, line, moved;
    short drag;
#ifndef NO_BOUNCE
    unsigned char play, film_was;
#endif
    unsigned char set_used;
    unsigned set_at;
} host_state;
static host_state host_own;
static unsigned host_now;
#ifndef NO_BOUNCE
#include "../patch/bounce.h"
static game host_game;
#endif
#include "../patch/ui.c"

unsigned char host_ram[0x2000];
unsigned char host_ccm[0x200];
struct obj *host_obj[0x800];
static unsigned char indev[0x60];
static int swipe_dir, saves;
typedef struct { obj *target; int code; } event;

static obj *mk(const char *kind, obj *parent)
{
    obj *o = calloc(1, sizeof *o);
    o->kind = kind;
    o->parent = parent;
    o->flags = kind[0] == 'b' ? CLICKABLE | SCROLLABLE : 0;
    if (parent) {
        if (parent->nkids == 64) { fprintf(stderr, "too many children\n"); exit(1); }
        parent->kids[parent->nkids++] = o;
    }
    return o;
}
static obj *h_obj(obj *p)   { return mk("box", p); }
static obj *h_label(obj *p) { return mk("label", p); }
static void h_text(obj *o, const char *t) { snprintf(o->text, sizeof o->text, "%s", t); }
static void h_fmt(obj *o, const char *f, ...) { va_list a; va_start(a, f); vsnprintf(o->text, sizeof o->text, f, a); va_end(a); }
static void h_align(obj *o, int al, int x, int y) { o->align = al; o->dx = x; o->dy = y; }
static void h_size(obj *o, int w, int h) { o->w = w; o->h = h; }
static void h_addf(obj *o, unsigned f) { o->flags |= f; }
static void h_clrf(obj *o, unsigned f) { o->flags &= ~f; }
static void *h_cb(obj *o, void (*cb)(void *), int code, void *u) { (void)u; o->cb[o->ncb] = cb; o->cb_code[o->ncb++] = code; return 0; }
static obj *h_child(obj *o, int i) { return i < o->nkids ? o->kids[i] : 0; }
static void h_prop(obj *o, int id, unsigned v, unsigned sel) { (void)sel; if (id < 0x80) o->style[id] = v; }
static void *h_act(void) { return indev; }
static int h_dir(void *i) { (void)i; return swipe_dir; }
static int h_code(event *e) { return e->code; }
static obj *h_target(event *e) { return e->target; }
static void h_save(void) { saves++; }
static void h_dirty(obj *o, const area *a) { (void)o; (void)a; }

void *host_fn(unsigned a)
{
    static const struct { unsigned a; void *f; } t[] = {
        { LV_OBJ_CREATE, h_obj }, { LV_LABEL_CREATE, h_label }, { LV_LABEL_SET_TEXT, h_text },
        { LV_LABEL_SET_TEXT_FMT, h_fmt }, { LV_OBJ_ALIGN, h_align }, { LV_OBJ_SET_SIZE, h_size },
        { LV_OBJ_ADD_FLAG, h_addf }, { LV_OBJ_CLEAR_FLAG, h_clrf }, { LV_OBJ_ADD_EVENT_CB, h_cb },
        { LV_OBJ_GET_CHILD, h_child }, { LV_OBJ_SET_LOCAL_STYLE_PROP, h_prop }, { LV_INDEV_GET_ACT, h_act },
        { LV_INDEV_GET_GESTURE_DIR, h_dir }, { LV_EVENT_GET_CODE, h_code }, { LV_EVENT_GET_TARGET, h_target },
        { STOCK_SAVE_SOON, h_save }, { LV_OBJ_INVALIDATE_AREA, h_dirty } };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
        if (t[i].a == a)
            return t[i].f;
    fprintf(stderr, "no stand-in for %08x\n", a);
    exit(1);
}

static void send(obj *o, int code)
{
    event e = { o, code };
    for (int i = 0; i < o->ncb; i++)
        if (o->cb_code[i] == 0 || o->cb_code[i] == code)
            o->cb[i](&e);
}
/* the topmost widget of the screen that takes touch at a point: all of ours that do are the screen's children */
static obj *hit(int x, int y)
{
    obj *s = MAIN_SCREEN;
    for (int i = s->nkids - 1; i >= 0; i--) {
        obj *o = s->kids[i];
        if (!(o->flags & HIDDEN) && (o->flags & CLICKABLE) && x >= o->dx && x < o->dx + o->w && y >= o->dy && y < o->dy + o->h)
            return o;
    }
    return 0;
}
/* Is what the screen says what the film would get? The distance it shows, against the one that follows from the
   power the flash is really set to, the aperture, the film speed and the compensation. */
static void refresh(int set);
static int honest(void)
{
    int p = power(), cur = marked(), shown = level() - 4 * (OWN->sel >= ON_DISTANCE ? OWN->sum : p + 3 * cur);
    return OWN->page || shown == level() - 4 * (p + 3 * cur);      /* the settings cover the numbers */
}
static int fuzz(int steps)                     /* a monkey at the wheel and SET; returns how often the screen was wrong */
{
    unsigned r = 1;
    int wrong = 0, first = 1;
    for (int i = 0; i < steps; i++) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        switch (r % 16) {
        case 0: case 1: case 2: refresh(1); break;
        case 3: swipe_dir = SWIPE_UP; send(MAIN_SCREEN, GESTURE); break;
        case 4: POWER = (r >> 8) % (POWER_TENTHS_MAX + 1); break;  /* as another mode or a camera may leave it */
        default: for (int n = (r >> 8) % 6; n >= 0; n--) c_dial(r >> 16 & 1 ? 1 : -1); break;
        }
#ifndef NO_BOUNCE
        OWN->play = NO_GAME;
#endif
        refresh(0);
        if (!honest()) {
            wrong++;
            if (first) { first = 0; printf("first wrong after %d steps: ISO code %d, power %d, aperture %d, sum %d, comp %d\n", i, film(), power(), marked(), OWN->sum, comp()); }
        }
    }
    return wrong;
}
static void refresh(int set) { u8 rec[16] = { 0 }; host_now += 25; rec[0xE] = set; c_read(rec, 0); rec[0xE] = 0; c_read(rec, 1); c_read(rec, 0); }
static void fresh_widgets(void)
{
    static const unsigned slots[] = { A_VALUE_BOX, A_PW_SLIDER, A_BTN_PLUS, A_BTN_MINUS, A_PULL_DOWN };
    OBJ(A_MAIN_SCREEN) = mk("box", 0);
    for (unsigned i = 0; i < sizeof slots / sizeof *slots; i++) {
        OBJ(slots[i]) = mk("box", 0);
        OBJ(slots[i])->flags = CLICKABLE | SCROLLABLE;
    }
}
static void write_tree(FILE *f, obj *o, int depth)
{
    fprintf(f, "%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d", depth, o->kind, o->flags, o->align, o->dx, o->dy, o->w, o->h);
    static const int ids[] = { P_RADIUS, P_CLIP_CORNER, P_BG_COLOR, P_BG_OPA, P_BORDER_COLOR, P_BORDER_OPA, P_BORDER_WIDTH, P_TEXT_COLOR, P_TEXT_FONT };
    for (unsigned i = 0; i < sizeof ids / sizeof *ids; i++)
        fprintf(f, "\t%u", o->style[ids[i]]);
    fprintf(f, "\t%s\n", o->text);
    for (int i = 0; i < o->nkids; i++)
        write_tree(f, o->kids[i], depth + 1);
}
static void show_words(const char *title)
{
    static const char *const at[4] = { "power", "aperture (power stays)", "distance", "aperture (distance stays)" };
    printf("%s\n", title);
    if (!*user_data(VALUE_BOX)) { printf("    nothing of ours made\n"); return; }
    obj *w[W_COUNT];
    collect(w);
    if (w[W_PAPER]->flags & HIDDEN) {
        printf("    ours is down; stock buttons %s, Godox's panel %s, band %s, wheel %s\n", BTN_PLUS->flags & HIDDEN ? "HIDDEN" : "shown",
               PULL_DOWN->flags & SCROLLABLE ? "free" : "HELD", c_band() ? "OURS" : "stock", c_dial(1) ? "OURS" : "stock");
        return;
    }
    printf("    1/%s  f/%s  %s %s", w[W_P_NUM]->text, w[W_F_NUM]->text, w[W_D_NUM]->text, w[W_D_UNIT]->text);
    printf("   on %s; power byte %d, sum %d; kept %02x %02x %02x; Godox's panel %s\n", at[OWN->sel], POWER, OWN->sum,
           OWN->kept[0], OWN->kept[1], OWN->kept[2], PULL_DOWN->flags & SCROLLABLE ? "free" : "held");
    if (OWN->page) {
        printf("    settings:");
        for (int i = 0; i < LINES; i++)
            printf(" %s%s %s", i == OWN->line ? ">" : "", w[W_LINE + i]->kids[0]->text, w[W_LINE + i]->kids[1]->text);
        printf("\n");
    }
}

int main(void)
{
    char l[200], a[180];
    int x, y, n;
    fresh_widgets();
    RAM8(A_FLASH_MODE) = 1;
    POWER = 40;
    own();
    refresh(0);
    while (fgets(l, sizeof l, stdin)) {
        l[strcspn(l, "\n")] = 0;
        if (!*l || *l == '#') continue;
        if (!strcmp(l, "set")) refresh(1);
        else if (sscanf(l, "fuzz %d", &n) == 1) printf("fuzz: %d steps, the screen was wrong %d times\n", n, fuzz(n));
        else if (sscanf(l, "dial %d", &n) == 1) { for (; n > 0; n--) c_dial(1); for (; n < 0; n++) c_dial(-1); }
        else if (!strncmp(l, "swipe ", 6)) {
            obj *o = hit(160, 90);             /* a swipe starts on whatever is there */
            swipe_dir = l[6] == 'u' ? 4 : 8;
            S16(indev, POINT_X) = 160;
            if (o) { send(o, 1); S16(indev, MOVED_X) = 3; send(o, 2); }
            send(MAIN_SCREEN, 12);
            if (o) { send(o, 2); send(o, 4); }
        } else if (sscanf(l, "tap %d %d", &x, &y) == 2) {
            obj *o = hit(x, y);
            S16(indev, POINT_X) = x;
            S16(indev, MOVED_X) = 0;
            if (o) { send(o, 1); send(o, 2); send(o, 4); }
        } else if (sscanf(l, "drag %d %d %d", &x, &y, &n) == 3) {
            obj *o = hit(x, y);
            if (o) {
                S16(indev, POINT_X) = x;
                send(o, 1);
                for (int i = 0; i < abs(n); i++) {
                    S16(indev, MOVED_X) = n > 0 ? 1 : -1;
                    S16(indev, POINT_X) += S16(indev, MOVED_X);
                    send(o, 2);
                }
                send(o, 4);
            }
        } else if (sscanf(l, "power %d", &n) == 1) POWER = n;
        else if (sscanf(l, "mode %d", &n) == 1) RAM8(A_FLASH_MODE) = n;
        else if (sscanf(l, "camera %d", &n) == 1) CAMERA = n;
        else if (sscanf(l, "feet %d", &n) == 1) FEET = n;
        else if (!strcmp(l, "rebuild")) fresh_widgets();
        else if (!strcmp(l, "restart")) {
            /* the firmware saves (its packer, then ours), the power goes, the loader reads the record back */
            for (n = 0; n < 80; n++) RAM8(A_PACKED + n) = n == 42;       /* one stock flag set */
            c_pack(&RAM8(A_PACKED));
            unsigned char rec[80], pw = POWER, m = RAM8(A_FLASH_MODE);
            memcpy(rec, &RAM8(A_PACKED), 80);
            memset(host_ram, 0, sizeof host_ram);
            memset(&host_own, 0xA5, sizeof host_own);                    /* RAM comes up with anything in it */
            memcpy(&RAM8(A_PACKED - 80), rec, 80);
            POWER = pw;
            RAM8(A_FLASH_MODE) = m;
            printf("    record bytes 41-45: %02x %02x %02x %02x %02x, as stock reads them: %d %d %d %d %d\n", rec[41], rec[42], rec[43],
                   rec[44], rec[45], rec[41] & 1, rec[42] & 1, rec[43] & 1, rec[44] & 1, rec[45] & 1);
            fresh_widgets();
            c_load();
        } else if (sscanf(l, "dump %179s", a) == 1) {
            refresh(0);
            FILE *f = fopen(a, "w");
            write_tree(f, MAIN_SCREEN, 0);
            fclose(f);
        } else if (!strncmp(l, "show ", 5)) { refresh(0); show_words(l + 5); }
        else { fprintf(stderr, "? %s\n", l); return 1; }
        refresh(0);
    }
    return 0;
}
