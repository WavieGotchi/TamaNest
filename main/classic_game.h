/* TamaNest classic devices (CLASSIC TMGC): glue between the E0C6200 core (classic/epson6200.h, Rurounik's
 * native C core after azya52's BrickEmuPy hardware model) and TamaNest. Same shape as t18_game.c. */
#pragma once
#include <stdint.h>
#include <stdbool.h>

enum { CLS_TAMA = 0, CLS_TAMA_ALT = 1, CLS_DIGI = 2,   /* LCD wiring: icon segments differ */
       CLS_YAS = 3,     /* Yasashii: no LCD icons, six lamp buttons instead (see cls_pad_*) */
       /* (2026-12-07) GPL191X toys (classic/mini191x.c, Rurounik's native 6502-family core after BrickEmuPy):
        * a plain dot matrix, no icons; osc3 = the oscillator (1.5 / 2.4 MHz) */
       CLS_MINI = 4,    /* Tamagotchi Mini (2017): 16x16 dots */
       CLS_DTECT = 5,   /* Digimon D-Tector: 30x32 dots */
       /* (2026-12-07) Connection v3: Paramix Studio's V3 core (classic/v3, mameise, GPL-3.0, after BrickEmuPy's
        * SPLB32 model, CC0); 32x30 dots and ten icons; osc3 = 4 MHz */
       CLS_V3 = 6,
       /* (2026-12-07) Tama-Go / Tamagotchi Friends: Paramix Studio's T7 core (classic/t7, mameise, GPL-3.0, after
        * asterick/tamago, BSD) with Rurounik's in-memory adapter (tn_t7_port.c); 48x31 dots in four shades and ten
        * icons; osc3 = 3.03 MHz (Paramix's T7Emu rate) */
       CLS_T7 = 7,
       /* (2026-12-13) Digimon D-Power (EU 1.01): Rurounik's D-Power core (classic/dpower, from his VPetGO,
        * GPL-3.0); 32x16 dots, no icons */
       CLS_DPOW = 8,
       /* (2026-12-13) Pokemon mini (Pokemon Breeder mini, English): PokeMini by JustBurn (GPL-3.0) through Rurounik's
        * wrapper (classic/pokemini); 96x64 pixels in shades, 72 frames a second, sampled sound (not tones), its own
        * clock; needs the Pokemon mini BIOS (else PokeMini's free BIOS) */
       CLS_PMINI = 9,
       /* (2026-12-15) Uratama (v16.0): Rurounik's Uratama profile of mameise's V3 core (classic/ura, GPL-3.0;
        * 2 KB EEPROM, IR sender, his R20 stable LCD sampling); runs through the Connection V3 paths */
       CLS_URA = 10,
       /* (2026-12-15) Devilgotchi R55: Rurounik's TNX runtime (classic/devil, C++) for his "TNX9" program image
        * (Devilgotchi.tnx, 1 MB); 32x16 dots and eight icons like the P1; 1048576 cycles a second */
       CLS_DEVIL = 11,
       /* (2026-12-22) Pocket Pikachu (1998): Rurounik's M37520 core (classic/pikachu_m37520.h, after BrickEmuPy's
        * M37520 model, CC0); 36x30 dots, five digits and three indicators; 4 MHz; steps from the motion sensor */
       CLS_PIKA = 12 };
/* where the game keeps its clock in RAM (nibbles; found on the Mac 2026-12-07, scratchpad clk/):
 * CLK_24 at 0x010: sec ones, tens, min ones, tens, hour 0..23 as low nibble + high bit (P1, P1J, P2, Angel, Morino)
 * CLK_12 at 0x01a: sec ones, tens, min ones, tens, hour 1..12, PM flag (Genjintchi, Mothra, Digimon V1-V4)
 * CLK_UMI at 0x010: PM flag, sec ones, tens, min ones, tens, 12-hour BCD ones, tens, 24-hour BCD ones, tens (Umino)
 * CLK_OTCH at 0x102: sec ones, tens, min ones, tens, hour ones (0..9), then hour tens (bit 0) + PM (bit 3);
 *   the hour runs 0..11 (Tamaotch, found 2026-12-07)
 *   CLK_MINI (GPL191X, Mini 2017, found 2026-12-07 tools/classic/gpl/clk.c): RAM 0x97 half-seconds 0..119, 0x98 minute,
 *   0x99 hour 0..23 (the screen shows AM/PM) */
/*   CLK_V3 (Connection v3, from mameise's V3Emu notes): 0x81/0x82 sec, 0x83/0x84 min, 0x85 hour 1..12 (0 = never set),
 *   0x86 PM, day 0x13D/0x13E, month 0x13F
 *   CLK_T7 (Tama-Go / Friends, from mameise's T7Emu notes): work RAM, binary: hour 0x306 (255 = the game asks for the
 *   time), minute 0x307, second 0x396 (Friends 0x136), day 0x305, month 0x304 */
enum { CLS_CLK_NONE = 0, CLS_CLK_24, CLS_CLK_12, CLS_CLK_UMI, CLS_CLK_OTCH, CLS_CLK_MINI, CLS_CLK_V3, CLS_CLK_T7,
       CLS_CLK_SANTA,     /* Santaclautchi R53: RAM 12..17 hour tens/ones, min tens/ones, sec tens/ones (24 h), 0xC0.. MMDDYY digits */
       CLS_CLK_URA,       /* Uratama: Connection V3's clock one byte lower (0x80..0x85), its date 3 bytes higher (0x140..0x142) */
       CLS_CLK_DEVIL };   /* Devilgotchi: nibbles 0x080/0x081 hour tens/ones (24 h), 0x039/0x037 min, 0x038/0x035 sec */
/* a motion input: CLS_MOT_OTCH = Tamaotch's shake switch on K03, read by a sampling loop that wants short pulses
 * (see cls_shake) */
enum { CLS_MOT_NONE = 0, CLS_MOT_OTCH, CLS_MOT_DTECT, CLS_MOT_CASE, CLS_MOT_DPOW,
       CLS_MOT_STEP };   /* CLS_MOT_STEP: steps only (pedometer, cls_dt_step), no touch */   /* CLS_MOT_DTECT: D-Tector's step counter, light sensor and
                                                         * trigger (cls_extra) */

typedef struct {
    const char *name;        /* list name */
    const char *year;
    uint32_t crc, size, osc3;
    uint8_t kind;            /* CLS_* */
    bool tap;                /* A+C together = the toy's 4th input (K03) */
    uint8_t r, g, b;         /* shell colour (AUTO) */
    uint8_t clk;             /* CLS_CLK_* */
    uint8_t icons;           /* CLS_ICO_*: the order the toy lights its 8 icons in (built-in icon set) */
    uint8_t motion;          /* CLS_MOT_* */
    uint32_t age;            /* CLS_AGE(ones, tens): RAM nibbles of the pet's age (decimal digits), 0 = not known */
} ClsInfo;
#define CLS_AGE(ones, tens) (0x80000000u | (uint32_t)(ones) | (uint32_t)(tens) << 12)
#define CLS_AGE_NOTENS 0xFFF
enum { CLS_ICO_TAMA = 0, CLS_ICO_DIGI, CLS_ICO_TAMA2, CLS_ICO_MORINO, CLS_ICO_OTCH, CLS_ICO_SANTA };

uint32_t cls_crc32(const void *p, uint32_t n);
uint32_t cls_crc32_add(uint32_t crc, const void *p, uint32_t n);   /* go on from an earlier result (0 = start) */
bool cls_known_size(uint32_t size);                                 /* some known classic has this file size */
const ClsInfo *cls_identify(uint32_t crc, uint32_t size);
void cls_mod_reset(void);                                            /* (before a new scan) */
uint32_t cls_fnv_add(uint32_t h, const void *p, uint32_t n);                     /* FNV-1a (start 0x811c9dc5) */
const ClsInfo *cls_identify_file(const char *file, uint32_t crc, uint32_t fnv, uint32_t size, int like);   /* incl. MODs; like = cls_like_known() or -1 */
int cls_like_known(const uint8_t *rom, uint32_t size);   /* a patched copy of which KNOWN entry (by content), or -1 */
bool cls_is_mod(const ClsInfo *ci);
int cls_dm_version(const ClsInfo *ci);                               /* Digimon V1..V4 -> 0..3, else -1 */
int cls_known_count(void);
const ClsInfo *cls_known(int i);

bool cls_open(const ClsInfo *ci, const uint8_t *rom);   /* rom stays owned by the caller until cls_close */
void cls_close(void);
void cls_reset(void);                                   /* the toy's reset: RAM cleared, starts again */
/* run the game for 'us' microseconds of its time with these buttons (A = 1, B = 2, C = 4);
 * tone(ns, hz) is called at each buzzer change, ns = game time since cls_open / cls_reset / cls_load */
void cls_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz));
uint64_t cls_time_ns(void);
unsigned cls_tone_hz(void);
bool cls_screen_on(void);
bool cls_has_pet(void);                                 /* the menus show a pet picture for this toy */
/* motion (CLS_MOT_*): the game is in its shake activity (keep the sensor running) / listening for a shake now.
 * cls_shake (emulator task, between cls_run_us calls) sends one shake: a short burst of switch pulses. */
/* Yasashii's six lamp buttons (top: food, smile, heart; bottom: duck, bulb, scale), drawn by main.c in the shell
 * border at full resolution. cls_pad_count: 6 for such a toy, else 0. cls_set_pad (any task): which buttons are held
 * (bit k = button k) and which one the A cursor marks (-1 = none). cls_pad_state: lamps lit (bit k), held, cursor.
 * cls_pad_sprite: button k as a 64x64 RGB565 picture + alpha. cls_set_pad_art: a player's buttons.png at 192x256
 * (12 cells of 64x64: rows unlit / lit for the top buttons, then for the bottom ones), NULL = our own drawing. */
int cls_pad_count(void);
void cls_set_pad(uint8_t down, int cursor);
void cls_pad_state(uint8_t *lamps, uint8_t *held, int *cursor);
void cls_pad_sprite(int k, bool lit, bool held, bool cur, uint16_t *rgb64, uint8_t *alpha64);
void cls_set_pad_art(const uint16_t *rgb, const uint8_t *alpha);
bool cls_motion_wanted(void);
bool cls_motion_listening(void);
void cls_shake(void);
/* CLS_MOT_CASE (Angel, Morino, Umino; Rurounik's case tap, 2026-12-08): a tap on the board's case = an 80 ms
 * contact on the toy's 4th input K03 (the same input as A and C together). Emulator task. */
void cls_case_tap(void);
/* Digimon battles (Rurounik's link, classic_dm_link.h): opponents built from the player's Digimon ROMs (V1..V4) */
bool cls_dm_make(const uint8_t *rom, uint32_t size, unsigned species, void *out_state, volatile bool *stop);   /* builds one (slow) */
unsigned cls_dm_state_size(void);
void cls_dm_set(const uint8_t *const roms[4], const uint32_t sizes[4], const void *opp8);   /* (emulator task) opponents ready: battles possible */
int cls_dm_status(void);                                            /* 0 none, 1 waiting for a connection, 2 battling */
void cls_dm_request(void);                                          /* a touch: battle now (if still waiting) */
bool cls_dm_test_child(void);                                       /* (developer test) make the pet a Child with energy */
int cls_dm_event(int *opp);                                         /* 1 started, 2 finished, 3 stopped (once) */
/* D-Tector's extra inputs (GPL191X key bits, after Rurounik's port): 8 = a step pulse, 16 = light sensor,
 * 32 = trigger. Held until changed; passed on with the next cls_run_us. */
void cls_extra(uint8_t bits);
void cls_dt_step(void);                                /* D-Tector / D-Power: one footfall */
/* D-Power: touch areas = its buttons (top = up; bottom / left / right too: DP_* bits), a swipe down = a card slash.
 * cls_dp_card_window: the number of the card wait open now (0 = none); cls_dp_card: a slash of 'us' microseconds made
 * in that window; cls_dp_reader: the game is in a card routine (touch areas are not buttons then) */
void cls_dp_touch(uint8_t bits);
/* Pokemon mini (2026-12-13): cls_pm_bios = the 4 KB BIOS (NULL = PokeMini's free BIOS; before cls_open, kept by the
 * caller while the game runs); cls_pm_touch = the D-pad from the touch screen (CLS_PM_UP..RIGHT); cls_pm_layout: the
 * game square's size in picture pixels (main.c's size tables: the 96x64 screen is placed at ((n-96)/2, (n-64)/2) so it
 * scales by a whole number) */
enum { CLS_PM_UP = 8, CLS_PM_DOWN = 16, CLS_PM_LEFT = 32, CLS_PM_RIGHT = 64, CLS_PM_SELECT = 128 };   /* (SELECT: Pocket Pikachu) */
/* (Rurounik R78, used by the Digivice touch gestures) touch_panel has already rotated and scaled these coordinates.
 * A single nearest edge wins, including at corners. No SELECT on a drag across center. */
static inline uint8_t cls_pm_point(int x, int y, int side, bool select, bool *from_edge)
{
    if (x < 0 || x >= side || y < 0 || y >= side) { *from_edge = false; return 0; }
    int d = x;
    uint8_t key = CLS_PM_LEFT;
    if (side - 1 - x < d) { d = side - 1 - x; key = CLS_PM_RIGHT; }
    if (y < d) { d = y; key = CLS_PM_UP; }
    if (side - 1 - y < d) { d = side - 1 - y; key = CLS_PM_DOWN; }
    if (d >= side / 3) return select && !*from_edge ? CLS_PM_SELECT : 0;
    *from_edge = true;
    return key;
}
void cls_pm_bios(const uint8_t *bios);
void cls_pm_touch(uint8_t bits);
void cls_pm_layout(int n);
bool cls_is_pmini(void);
long cls_pm_clock_forward(long now);
bool cls_pm_clock_partly(void);   /* (2026-12-31) Pokemon mini: its clock moved forward to `now` (pmm_core_clock_forward) */
void cls_dp_card(uint32_t us, uint32_t window);
uint32_t cls_dp_card_window(void);
bool cls_dp_reader(void);
bool cls_has_figures(void);                             /* the game takes figures (Tama-Go) */
void cls_figure(uint8_t *data, uint32_t len);           /* (emulator task) put a figure on, NULL = take it off; takes the
                                                         * malloc'd data */
void cls_figure_now(uint8_t *data, uint32_t len);       /* emulator stopped: put a figure on at once (it never left) */
int cls_figure_state(void);                             /* 0 none, 1 going on, 2 on */
bool cls_has_bump(void);                                /* Friends: the pretend Bump partner (tap) */
void cls_tap(void);                                     /* Friends: one tap on the screen */
int cls_bump(int *event);                               /* 0 / 1 game waits for a tap / 2 exchange running; event: last
                                                         * 1 started, 2 finished, 3 cancelled (cleared when read) */
/* the LCD as a 128x128 RGB565 picture (dot matrix + icons); true when it changed since the last call */
bool cls_picture(uint16_t *pic128);
void cls_force_picture(void);
/* PALETTE (2026-12-08): the LCD's colours - paper, light, mid, dark (RGB565); NULL = TamaNest's original colours.
 * 1-bit toys use paper and dark; Tama-Go / Friends all four. cls_ink / cls_paper: the colours in use. */
void cls_set_palette(const uint16_t *p4);
uint16_t cls_ink(void);
uint16_t cls_paper(void);
/* a player's own skin (copied; NULL = the plain look): bg 128x128 RGB565 behind the dots with alpha (NULL = opaque),
 * icons[8][16] bit masks (bit 15 = left pixel) in the toy's order, top row then bottom row */
void cls_set_skin(const uint16_t *bg, const uint8_t *alpha, const uint16_t (*icons)[16]);
/* (2026-12-15) Connection V3 / Uratama: the skin's 10 icons as 20x20 masks (bit 0x80000 = left), NULL = built-in */
void cls_set_skin_icons20(const uint32_t (*icons)[20]);
/* the icon cells on the 128x128 picture (game px, x y w h; may reach past its edges): 8 (E0C6200 toys, Devilgotchi),
 * 10 (V3, Uratama) or 0 (no skin icons); cls_icon_px = whether pixel (x, y) of icon k's cell is ink */
int cls_icon_cells(int16_t (*cell)[4]);
/* (2026-12-15) the dot matrix as last shown, shades 0 (off) .. 3, w x h dots into out (max bytes); 0 = this toy has
 * none to look at (Pokemon mini, D-Power, Yasashii). cls_dot_colour = the colour of shade v (1..3). */
int cls_dots(uint8_t *out, int max, int *w, int *h);
uint16_t cls_dot_colour(int v);
bool cls_icon_px(int k, int x, int y);
bool cls_care(int *hun, int *hap, int *cm, int *nh);   /* classic status bars: HALF hearts 0..2*nh (nh hearts: 4, Tama-Go/Friends 5) and care mistakes; false = not known */
int cls_pet_age(void);              /* the pet's age from the last snapshot (cls_snapshot), -1 = not known */
/* keyed picture (a screen picture drawn at the panel's full resolution by the caller): background pixels come out
 * as CLS_KEY_BG, segments that are off as CLS_KEY_GH (the caller puts its picture / a darker copy there) */
#define CLS_KEY_BG 0x0001
#define CLS_KEY_GH 0x0002
#define CLS_KEY_ION  0x0003   /* (keyed) the 16x16 cell of an icon that is on */
#define CLS_KEY_IOFF 0x0004   /* (keyed) the 16x16 cell of an icon that is off */
#define CLS_KEY_GHOST0 0x0004 /* (keyed, GHOSTING) 0x0005..0x000B: a dot fading out, level 1..7 (the caller mixes ink in) */
/* (2027-01-02) Tama-Go / Friends BIG SCREEN: dots one game pixel each in rows CLS_T7B_Y..+30 (x 1..48), icons in rows
 * 0..19 / 108..127; main.c scales the band on its own */
#define CLS_T7B_Y 40
void cls_set_t7_big(bool on);
bool cls_t7_big(void);
void cls_set_lcd(bool gaps, bool ghost);                /* LCD GAPS / GHOSTING (2026-12-31) */
bool cls_ghost_only(void);                              /* the last cls_picture only redrew fading dots */
bool cls_dot_grid(int *x0, int *y0, int *pitch, int *w, int *h, int *gapa);   /* GAPS on: the dot cells (game px); gapa = background share of the line /64 */
void cls_set_keyed(bool on);
void cls_skin_icons_off(bool off);                      /* developer builds: built-in icons even with icons.png */
bool cls_skin_icons_have(void);                         /* the skin has its own icons */
const uint16_t (*cls_icon_art(void))[16];               /* the icons in use (the player's or the built-in ones) */

/* the game's clock as seconds of the day; false while it holds no valid time (not set yet) */
bool cls_clock_get(int *secs);
void cls_clock_set(int secs);                           /* write a time of day into the game's clock (emulator task) */
/* Keep the game's clock on the board time, like the colour games: call about once a second of game time with the
 * board's time of day (board < 0 = not known). The game's clock is set to it once the game's clock is running after a
 * start / reset / save load, and again after the game changed its own clock (the player set it in the game).
 * Returns true when it wrote the time (*was = the game's time before). */
bool cls_clock_follow(int board, int *was);
void cls_clock_follow_reset(void);
void cls_devil_menu(void);        /* Devilgotchi: the game's own menu key (the phone game's menu soft key) */
bool cls_take_exit(void);         /* Devilgotchi asked to leave the game (true once) */
enum { CLS_EZ_CARE = 1, CLS_EZ_GROW = 2, CLS_EZ_POINTS = 4, CLS_EZ_HOURLY = 8 };   /* cls_ez_tools(): what this game offers */
enum { CLS_EZC_CARE = 1, CLS_EZC_GROW, CLS_EZC_READ, CLS_EZC_WRITE };
int cls_ez_tools(void);           /* classic EZTOOLS (Rurounik R45, exact dumps): 0 = none */
uint32_t cls_ez_points_max(void);
int cls_ez(unsigned cmd, uint32_t *value);   /* emulator task: 1 done, 0 not now, -1 wait (Uratama animation) */
bool cls_devil_ez(unsigned cmd);  /* Devilgotchi EZTOOLS: 1 care, 2 grow, 3 half care (developer builds) (emulator task) */
bool cls_is_devil(void);
const uint8_t *cls_devil_ram(void);   /* (tests) */
void cls_clock_date(int month, int day, int year);    /* board date for clocks that keep one (V3, T7, Santaclautchi); 0 = unknown */

uint32_t cls_snapshot_crc(void);                     /* (Friends) CRC of the copied state, as the .sav stores it */
bool cls_friends_link(void);                          /* Friends: the local link (menus when the game connects) */
void cls_friends_unlimited(bool on);                  /* Friends: the game's daily bump limit off (emulator task) */
bool cls_snapshot(void);                                /* copy the state (call from the emulator task) */
bool cls_write_snapshot(const char *path);              /* write the copy (any task) */
bool cls_load(const char *path);                        /* false: no save / not for this ROM */
