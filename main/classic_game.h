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
       CLS_T7 = 7 };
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
enum { CLS_CLK_NONE = 0, CLS_CLK_24, CLS_CLK_12, CLS_CLK_UMI, CLS_CLK_OTCH, CLS_CLK_MINI, CLS_CLK_V3, CLS_CLK_T7 };
/* a motion input: CLS_MOT_OTCH = Tamaotch's shake switch on K03, read by a sampling loop that wants short pulses
 * (see cls_shake) */
enum { CLS_MOT_NONE = 0, CLS_MOT_OTCH, CLS_MOT_DTECT, CLS_MOT_CASE };   /* CLS_MOT_DTECT: D-Tector's step counter, light sensor and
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
} ClsInfo;
enum { CLS_ICO_TAMA = 0, CLS_ICO_DIGI, CLS_ICO_TAMA2, CLS_ICO_MORINO, CLS_ICO_OTCH };

uint32_t cls_crc32(const void *p, uint32_t n);
uint32_t cls_crc32_add(uint32_t crc, const void *p, uint32_t n);   /* go on from an earlier result (0 = start) */
bool cls_known_size(uint32_t size);                                 /* some known classic has this file size */
const ClsInfo *cls_identify(uint32_t crc, uint32_t size);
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
bool cls_dm_make(const uint8_t *rom, unsigned species, void *out_state, volatile bool *stop);   /* builds one (slow) */
unsigned cls_dm_state_size(void);
void cls_dm_set(const uint8_t *const roms[4], const void *opp8);   /* (emulator task) opponents ready: battles possible */
int cls_dm_status(void);                                            /* 0 none, 1 waiting for a connection, 2 battling */
void cls_dm_request(void);                                          /* a touch: battle now (if still waiting) */
bool cls_dm_test_child(void);                                       /* (developer test) make the pet a Child with energy */
int cls_dm_event(int *opp);                                         /* 1 started, 2 finished, 3 stopped (once) */
/* D-Tector's extra inputs (GPL191X key bits, after Rurounik's port): 8 = a step pulse, 16 = light sensor,
 * 32 = trigger. Held until changed; passed on with the next cls_run_us. */
void cls_extra(uint8_t bits);
void cls_dt_step(void);                                /* D-Tector: one footfall (3 pulses on its step input) */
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
/* keyed picture (a screen picture drawn at the panel's full resolution by the caller): background pixels come out
 * as CLS_KEY_BG, segments that are off as CLS_KEY_GH (the caller puts its picture / a darker copy there) */
#define CLS_KEY_BG 0x0001
#define CLS_KEY_GH 0x0002
#define CLS_KEY_ION  0x0003   /* (keyed) the 16x16 cell of an icon that is on */
#define CLS_KEY_IOFF 0x0004   /* (keyed) the 16x16 cell of an icon that is off */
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
void cls_clock_date(int month, int day);              /* board date for clocks that keep one (V3); 0 = unknown */

uint32_t cls_snapshot_crc(void);                     /* (Friends) CRC of the copied state, as the .sav stores it */
bool cls_friends_link(void);                          /* Friends: the local link (menus when the game connects) */
void cls_friends_unlimited(bool on);                  /* Friends: the game's daily bump limit off (emulator task) */
bool cls_snapshot(void);                                /* copy the state (call from the emulator task) */
bool cls_write_snapshot(const char *path);              /* write the copy (any task) */
bool cls_load(const char *path);                        /* false: no save / not for this ROM */
