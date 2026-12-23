/* iT32_V1.18_lp: addresses for godox-low-power-firmware (Test7 base) + it30pro-analog.
 * Based on models/iT32_V1.18.h with A_POWER moved to 0x1000FF20 and Test7 hook chains. */

/* routines */
#define LV_OBJ_CREATE                0x0804C1E0
#define LV_LABEL_CREATE              0x08049E04
#define LV_LABEL_SET_TEXT            0x0804AB8C
#define LV_LABEL_SET_TEXT_FMT        0x0804AC0A
#define LV_OBJ_ALIGN                 0x0804B8CA
#define LV_OBJ_SET_SIZE              0x0804FAE0
#define LV_OBJ_ADD_FLAG              0x0804B792
#define LV_OBJ_CLEAR_FLAG            0x0804C0BE
#define LV_OBJ_ADD_EVENT_CB          0x0804B6F0
#define LV_OBJ_GET_CHILD             0x0804CBC0
#define LV_OBJ_SET_LOCAL_STYLE_PROP  0x0804F900
#define LV_OBJ_INVALIDATE_AREA       0x0804E40C
#define LV_INDEV_GET_ACT             0x080494CC
#define LV_INDEV_GET_GESTURE_DIR     0x080494D8
#define LV_EVENT_GET_CODE            0x08047854
#define LV_EVENT_GET_TARGET          0x080478CC
#define STOCK_DRAWER                 0x0801546C  /* draws the distance band */
#define STOCK_READ                   0x0803B670  /* Test7 encoder_read trampoline */
#define STOCK_UP                     0x0801D860
#define STOCK_DOWN                   0x0801493C
#define STOCK_UP_CHAIN               0x0809D428  /* Test7 wheel wrapper -> STOCK_UP */
#define STOCK_DOWN_CHAIN             0x0809D434  /* Test7 wheel wrapper -> STOCK_DOWN */
#define STOCK_MENU                   0x080209F8
#define STOCK_UNPACK                 0x080407BC
#define STOCK_UNPACK_TAIL            0x08023A1C  /* where Test7's unpack wrapper jumps back */
#define SITE_UNPACK_TAIL             0x0809F542  /* B.W 0x08023A1C at end of Test7 unpack */
#define STOCK_PACK                   0x08014664  /* variables -> settings record */
#define STOCK_SAVE_SOON              0x0802A1D4  /* "a setting changed" */
#define STOCK_SAVER                  0x0802A204
#define STOCK_TRIGGER                0x0801FEBC
#define STOCK_LOADER                 0x080239B0
#define STOCK_SCATTER                0x0800C190
#define STOCK_DELAY_MS               0x08036BB8
#define STOCK_DELAY_US               0x08036C28
#define STOCK_ERROR                  0x08016D64
#define STOCK_REFRESH                0x080580E4

/* stock fonts */
#define FONT_20                      0x080679F0  /* text, 20 px */
#define FONT_17                      0x080651AC  /* text, 17 px */
#define FONT_24                      0x0806FFD0  /* full ASCII + digits + '.' + '-', 24 px */
#define FONT_33                      0x0807A6E8  /* monospaced digits + '.', 33 px */
#define FONT_42                      0x0807ECC8
#define OWN_FONT                     ((const void *)FONT_24)
#define OWN_FONT_32                  ((const void *)FONT_33)

/* variables and widget handles */
#define A_CAMERA                     0x20000AE3  /* 1 = a camera is talking on the shoe */
#define A_FLASH_MODE                 0x20000AF9  /* bits 0-1: 0 TTL, 1 M, 2 Multi */
#define A_POWER                      0x1000FF20  /* Test7: tenths of a stop under full (0..100) */
#define A_BAND_HOLD                  0x20000B7E
#define A_GN_LOW                     0x20000B7F
#define A_SCREEN_NO                  0x20000BE3
#define A_FEET                       0x20001539
#define A_SET_KEY                    0x20001044
#define A_DIAL_GROUP                 0x20001058
#define A_TICK                       0x20001104
#define A_LOCKED                     0x20000B86
#define A_LOCKS                      0x200000A6
#define A_MAIN_SCREEN                0x20000C28
#define A_VALUE_BOX                  0x20001968
#define A_PW_SLIDER                  0x2000197C
#define A_BTN_PLUS                   0x200019A4
#define A_BTN_MINUS                  0x200019AC
#define A_PULL_DOWN                  0x20001854
#define A_PACKED                     0x200011F8
#define A_ERROR                      0x20000B6B
#define A_FINGER                     0x2000104C
#define A_REFRESHED                  0x20001088

/* patch hook sites */
#define SITE_BAND                    0x080542C4
#define SITE_UP                      0x080144FE
#define SITE_DOWN                    0x08014516
#define SITE_MENU                    0x0801E292
#define SITE_UNPACK                  0x08023A18
#define SITE_PACK_SAVER              0x0802A20E
#define SITE_PACK_TRIGGER            0x0801FEFC
#define SITE_READ_PTR                0x080503CC
#define OWN_RAM                      0x2001FC00

#define PAYLOAD_END                  0x000E1000
#define GN_OPEN                      0x0000005F
#define GN_WIDE                      0x0000004C
#define PIN_WHEEL_A                  0x00000027
#define PIN_WHEEL_B                  0x00000029
#define PIN_SET                      0x0000002C
#define PIN_MENU                     0x00000009
#define UNLOCK                       0x0000000D
#define FONT_GLYPH                   0x00000010
#define BOOT_MARK                    0x551A0101
#define PIN_POWER                    0x00000008
#define PORT_A                       0x00000040
#define LV_OBJ_DEL                   0x0804C1F8
#define LV_OBJ_IS_VALID              0x0804E4B4
