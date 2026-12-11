/* TamaNest classic devices: glue for the E0C6200 core (see classic_game.h).
 * The core (classic/epson6200.h) is Rurounik's native C E0C6200, written after azya52's BrickEmuPy hardware
 * model (CC0); TamaNest only drives it: time, buttons, buzzer, the LCD picture and saves. */
#include "classic_game.h"
#include "classic/epson6200.h"
#include "classic/classic_dm_link.h"   /* (Digimon battles: a second copy of the core, Rurounik) */
#include "classic/mini191x.h"
#include "classic/v3/v3cpu.h"
#include "classic/v3/v3lcd.inc"
#include "classic/t7/tn_6502_api.h"
#include "classic/t7/tn_t7_port.h"
#include "classic/friends_link.h"   /* (Friends: the local link, after Rurounik's Friends V8) */
/* (from classic/t7/t7.h; not included whole: its FLAG_* names would clash) */
uint16_t t7_rtc_sec_addr(void);
uint8_t t7_ram_read(uint16_t addr);
void t7_ram_write(uint16_t addr, uint8_t val);
#include "classic/classic_icons.h"
#include "classic/paramix_icons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef CLS_HOST
#define CLS_ALLOC_FAST(n) calloc(1, n)
#define CLS_ALLOC_BIG(n)  calloc(1, n)
#define CLS_FREE(p)       free(p)
#else
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <unistd.h>
#define CLS_ALLOC_FAST(n) heap_caps_calloc(1, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#define CLS_ALLOC_BIG(n)  heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM)
#define CLS_FREE(p)       heap_caps_free(p)
#endif

/* The classics (exact dumps by CRC-32, from Rurounik's ROM list). Shell colours are only a starting point
 * (SHELL picks others). */
static const ClsInfo KNOWN[] = {
    { "P1",             "1997", 0x5c864cb1u, 12288, 1600000, CLS_TAMA_ALT, false, 168, 200, 232, CLS_CLK_24, CLS_ICO_TAMA, 0 },
    { "P1 JAPAN",       "1996", 0x15647a14u, 12288, 1600000, CLS_TAMA_ALT, false, 236, 184, 204, CLS_CLK_24, CLS_ICO_TAMA, 0 },
    { "P2",             "1997", 0x9f97539eu, 12288, 1600000, CLS_TAMA_ALT, false, 176, 220, 188, CLS_CLK_24, CLS_ICO_TAMA, 0 },
    { "ANGEL",          "1997", 0x87bcb59fu, 16384, 1060000, CLS_TAMA_ALT, true,  214, 200, 236, CLS_CLK_24, CLS_ICO_TAMA2, CLS_MOT_CASE },
    { "MORINO",         "1998", 0x647ea772u, 16384, 1060000, CLS_TAMA_ALT, true,  190, 214, 160, CLS_CLK_24, CLS_ICO_MORINO, CLS_MOT_CASE },
    { "UMINO",          "1998", 0xbaae4199u, 16384, 1060000, CLS_TAMA,     true,  160, 206, 220, CLS_CLK_UMI, CLS_ICO_TAMA2, CLS_MOT_CASE },
    { "GENJINTCHI",     "1997", 0xbbf6b4feu, 16384, 1060000, CLS_TAMA,     true,  222, 196, 160, CLS_CLK_12, CLS_ICO_TAMA2, 0 },
    { "MOTHRA",         "1997", 0x85e4bee9u, 16384, 1060000, CLS_TAMA,     false, 232, 210, 150, CLS_CLK_12, CLS_ICO_TAMA2, 0 },
    { "DIGIMON V1",     "1997", 0xbd56e590u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 },
    { "DIGIMON V1 JP",  "1997", 0x08ffac1bu, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 },
    { "DIGIMON V2",     "1997", 0x19a9e54eu, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 },
    { "DIGIMON V3",     "1998", 0x3000cf30u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 },
    { "DIGIMON V4",     "1998", 0x27df4fd6u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 },
    /* Tamaotch (1998, themed on actress Tamao Nakamura): its 4th menu item is a shake activity, read from a
     * vibration switch on K03 (CLS_MOT_OTCH) */
    { "TAMAOTCH",       "1998", 0xa491fb55u, 16384, 1060000, CLS_TAMA,     false, 240, 196, 178, CLS_CLK_OTCH, CLS_ICO_OTCH, CLS_MOT_OTCH },
    /* Yasashii (1998, "kind" Tamagotchi): six buttons with lamps that light when the pet wants something, plus
     * Select / Cancel; no LCD icons (CLS_YAS) */
    { "YASASHII",       "1998", 0x0549477au, 16384, 1060000, CLS_YAS,      false, 236, 206, 110, CLS_CLK_12, CLS_ICO_TAMA, 0 },
    /* (2026-12-07) GPL191X toys: Rurounik's mini191x.c core (after BrickEmuPy's GPL191X model, CC0); osc3 = the
     * oscillator. No icons, clocks not mapped yet. */
    { "MINI 2017",      "2017", 0x00200c10u, 262144, 1500000, CLS_MINI,     false, 240, 190, 210, CLS_CLK_MINI, CLS_ICO_TAMA, 0 },
    { "D-TECTOR",       "2002", 0x09ff669fu, 262144, 2400000, CLS_DTECT,    false, 150, 170, 200, CLS_CLK_NONE, CLS_ICO_TAMA, CLS_MOT_DTECT },
    /* Connection v3 (US/EU dump): Paramix Studio's V3 core */
    { "CONNECTION V3",  "2005", 0x301f0e87u, 524288, 4000000, CLS_V3,       false, 120, 200, 230, CLS_CLK_V3,   CLS_ICO_TAMA, 0 },
    /* Tamagotchi Friends (768 KB) and Tama-Go (640 KB): Paramix Studio's T7 core */
    { "FRIENDS",        "2014", 0xe9b7ab38u, 786432, 3030300, CLS_T7,       false, 246, 186, 210, CLS_CLK_T7,   CLS_ICO_TAMA, 0 },
    { "TAMA-GO",        "2016", 0x57401bedu, 655360, 3030300, CLS_T7,       false, 150, 214, 236, CLS_CLK_T7,   CLS_ICO_TAMA, 0 },
};
#define NKNOWN ((int)(sizeof KNOWN / sizeof KNOWN[0]))
int cls_known_count(void) { return NKNOWN; }
const ClsInfo *cls_known(int i) { return i >= 0 && i < NKNOWN ? &KNOWN[i] : NULL; }

uint32_t cls_crc32_add(uint32_t crc, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    uint32_t c = ~crc;
    for (uint32_t i = 0; i < n; i++) {
        c ^= b[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
uint32_t cls_crc32(const void *p, uint32_t n) { return cls_crc32_add(0, p, n); }
bool cls_known_size(uint32_t size)
{
    for (int i = 0; i < NKNOWN; i++) if (KNOWN[i].size == size) return true;
    return false;
}
const ClsInfo *cls_identify(uint32_t crc, uint32_t size)
{
    for (int i = 0; i < NKNOWN; i++) if (KNOWN[i].crc == crc && KNOWN[i].size == size) return &KNOWN[i];
    return NULL;
}

static ep_cpu *s_c;                 /* internal RAM: touched by every instruction */
static cl_dm_link *s_dm;            /* Digimon battles (see cls_dm_make): internal RAM if it fits */
static ep_state *s_snap;            /* PSRAM: copy for saving while the game runs */
static const ClsInfo *s_ci;
static const uint8_t *s_rom;
static uint64_t s_base, s_us;       /* ticks at the start, game microseconds run since */
static unsigned s_hz;
static uint32_t s_rows[16]; static uint8_t s_icons; static bool s_force = true;
static uint16_t *s_sk_bg;                       /* PSRAM: the player's screen picture (NULL = plain) */
static uint16_t s_sk_icons[8][16]; static bool s_sk_has_icons, s_keyed;
/* GPL191X toys (CLS_MINI, CLS_DTECT): the core keeps its state itself (mini191x.c, ~1 KB); s_g = one is open */
static bool s_g;
static uint8_t *s_gsnap;                        /* PSRAM: copy for saving */
static uint8_t s_gkeys;
static bool gpl(const ClsInfo *ci) { return ci && (ci->kind == CLS_MINI || ci->kind == CLS_DTECT); }
/* Connection v3 (CLS_V3): the core keeps its state itself (v3cpu.c, ~3 KB incl. its 1 KB EEPROM) */
static bool s_v3;
static uint8_t *s_vsnap;                        /* PSRAM: copy for saving */
/* Tama-Go / Friends (CLS_T7): the core keeps its state itself (classic/t7); a save = its state + the toy's EEPROM
 * (16 pages of 256 bytes, kept in RAM by Rurounik's adapter) */
static bool s_t7;
static uint8_t *s_tsnap;                        /* PSRAM: copy for saving */
static uint32_t s_tcore;                        /* the core's state size (the EEPROM follows it) */
static uint64_t s_tcyc;                         /* T7 cycles run since cls_rebase */
#define T7_SAVE_SIZE (s_tcore + TN_T7_EE_BYTES)
/* Tama-Go figures (2026-12-08, after Rurounik's ClassicDLC21 and Paramix's T7Emu): a figure is a dump of the chip
 * inside it, read by the toy over SPI. Changing figures takes the old one off, then puts the new one on 2.5 s of game
 * time later, like on the real toy. Not in the save file: main.c remembers the figure per game and puts it back with
 * cls_figure_now when the save loads or after RESTART (it stayed on the toy, so no gap). */
void figure_rom_set_active(const unsigned char *p, unsigned int n);
void tn_t7_figure_disconnect(void);
static uint8_t *s_fig, *s_fig_next;             /* (malloc'd; owned here) on the toy / waiting to go on */
static uint32_t s_fig_len, s_fig_next_len;
static uint64_t s_fig_at;                       /* (s_us) when the waiting one goes on */
static void fig_drop(void)
{
    tn_t7_figure_disconnect(); figure_rom_set_active(NULL, 0);
    free(s_fig); free(s_fig_next); s_fig = s_fig_next = NULL; s_fig_len = s_fig_next_len = 0;
}
bool cls_has_figures(void) { return s_t7 && s_ci && s_ci->size == 655360; }   /* the Tama-Go (Friends has no port) */
void cls_figure(uint8_t *data, uint32_t len)
{
    if (!cls_has_figures()) { free(data); return; }
    tn_t7_figure_disconnect(); figure_rom_set_active(NULL, 0);
    free(s_fig); s_fig = NULL; s_fig_len = 0;
    free(s_fig_next); s_fig_next = data; s_fig_next_len = data ? len : 0;
    s_fig_at = s_us + 2500000u;
}
int cls_figure_state(void) { return s_fig ? 2 : s_fig_next ? 1 : 0; }
void cls_figure_now(uint8_t *data, uint32_t len)   /* (emulator stopped) a figure that never left the toy */
{
    if (!cls_has_figures() || !data) { free(data); return; }
    fig_drop();
    s_fig = data; s_fig_len = len;
    figure_rom_set_active(s_fig, s_fig_len); t7_figure_set(1);
}
/* Friends Bump (2026-12-08, Rurounik's FriendsBump22; classic/t7/friends_bump.h): a tap in the game's own Bump screen
 * makes a pretend friend (BFF) or Special kiosk answer. cls_tap() from the game loop; the exchange runs in game time. */
extern void tn_friends_bump_reset(void);
extern unsigned tn_friends_bump_wait(void), tn_friends_bump_active(void);
extern unsigned tn_friends_bump_tick(uint64_t now, unsigned tap, bool paused, uint32_t seed);
static volatile uint8_t s_fb_tap;
static volatile uint8_t s_fb_state, s_fb_event;    /* 0 / 1 waiting for a tap / 2 exchanging; last event (1 start, 2 done, 3 cancelled) */
bool cls_has_bump(void) { return s_t7 && s_ci && s_ci->size == 786432; }
void cls_tap(void) { s_fb_tap = 1; }
int cls_bump(int *event) { if (event) { *event = s_fb_event; s_fb_event = 0; } return s_fb_state; }
static void fb_tick(void)
{
    unsigned tap = 0;
    if (s_fb_tap) { s_fb_tap = 0; tap = tn_friends_bump_wait(); }
    extern unsigned tn_friends_local_drive(uint64_t, bool, uint32_t);
    /* (the link's partner answers through the game's radio code; times in 4 MHz units, as Rurounik's core counts) */
    const unsigned ev = fl_on() ? tn_friends_local_drive(s_us * 4u, false, fl_seed())
                                : tn_friends_bump_tick(s_us * 4u, tap, false, tap ? (uint32_t)(s_us * 2654435761u ^ s_tcyc) : 0);
    if (ev) s_fb_event = (uint8_t)ev;
    s_fb_state = tn_friends_bump_active() || fl_busy() ? 2 : tn_friends_bump_wait() ? 1 : 0;
}
static void fig_tick(void)
{
    if (!s_fig_next || s_us < s_fig_at) return;
    s_fig = s_fig_next; s_fig_len = s_fig_next_len; s_fig_next = NULL; s_fig_next_len = 0;
    figure_rom_set_active(s_fig, s_fig_len); t7_figure_set(1);
}

/* start the core (ee = the toy's EEPROM from a save, NULL = fresh); the order is Rurounik's (classic_6502.inc) */
static bool s_fl_unlimited;                    /* Friends: the game's daily bump limit off (quick menu) */
static bool t7_snap_now(void);
static bool t7_start(const uint8_t *ee)
{
    fig_drop(); tn_friends_bump_reset(); s_fb_tap = s_fb_state = s_fb_event = 0;
    t7_release();
    tn_t7_bind(s_rom, s_ci->size);
    if (ee) tn_t7_ee_import(ee);
    t7_snd_set_mode(0);
    if (!t7_init()) { t7_release(); return false; }
    if (t7_is_friends() != (s_ci->size == 786432)) { t7_release(); return false; }
    t7_figure_set(0); t7_ir_bridge_enable(0); t7_snd_capture(0);
    t7_snd_config(s_ci->osc3, 32000); t7_snd_set_mode(1);
    if (s_ci->size == 786432) fl_cpu_start(s_rom, s_ci->size, s_fl_unlimited); else fl_cpu_stop();
    return true;
}

static void cls_rebase(void);
static void dt_reset_inputs(void);
bool cls_open(const ClsInfo *ci, const uint8_t *rom)
{
    cls_close();
    if (ci->kind == CLS_V3) {
        s_vsnap = CLS_ALLOC_BIG(v3_state_size());
        if (!s_vsnap) return false;
        s_ci = ci; s_rom = rom; s_v3 = true;
        v3_init(rom, ci->size);                 /* (a fresh EEPROM; a save brings its own) */
        cls_rebase();
        return true;
    }
    if (ci->kind == CLS_T7) {
        s_ci = ci; s_rom = rom;
        if (!t7_start(NULL)) { s_ci = NULL; s_rom = NULL; return false; }
        s_tcore = t7_serialize_state(NULL, 0);
        s_tsnap = CLS_ALLOC_BIG(T7_SAVE_SIZE);
        if (!s_tsnap) { t7_release(); tn_t7_bind(NULL, 0); s_ci = NULL; s_rom = NULL; return false; }
        s_t7 = true;
        cls_rebase();
        return true;
    }
    if (gpl(ci)) {
        s_gsnap = CLS_ALLOC_BIG(mini_state_size());
        if (!s_gsnap) return false;
        s_ci = ci; s_rom = rom; s_g = true;
        cls_reset();
        if (!s_g) { cls_close(); return false; }   /* (the core refused the ROM) */
        return true;
    }
    s_c = CLS_ALLOC_FAST(sizeof *s_c);
    s_snap = CLS_ALLOC_BIG(sizeof *s_snap);
    if (!s_c || !s_snap) { cls_close(); return false; }
    s_ci = ci; s_rom = rom;
    cls_reset();
    return true;
}
static uint16_t *s_pad_art; static uint8_t *s_pad_a;   /* PSRAM: the player's buttons.png (12 cells of 64x64) */
void cls_close(void)
{
    CLS_FREE(s_sk_bg); s_sk_bg = NULL; s_sk_has_icons = false; s_keyed = false;
    CLS_FREE(s_pad_art); s_pad_art = NULL; CLS_FREE(s_pad_a); s_pad_a = NULL;
    CLS_FREE(s_dm); s_dm = NULL;
    CLS_FREE(s_c); s_c = NULL;
    CLS_FREE(s_snap); s_snap = NULL;
    CLS_FREE(s_gsnap); s_gsnap = NULL; s_g = false;
    CLS_FREE(s_vsnap); s_vsnap = NULL; s_v3 = false;
    if (s_t7) { fl_cpu_stop(); fig_drop(); t7_snd_set_mode(0); t7_release(); tn_t7_bind(NULL, 0); }
    CLS_FREE(s_tsnap); s_tsnap = NULL; s_t7 = false;
    s_ci = NULL; s_rom = NULL;
}
/* (motion, see cls_shake) */
static uint8_t s_sh_left, s_sh_phase;      /* pulses still to send; 1 = waiting to switch on, 2 = on */
static uint64_t s_sh_next, s_sh_until;     /* (ticks) next pulse may start / give the pulse up */
static uint8_t s_keys_prev;
static volatile uint8_t s_ct_req;          /* (case tap) a tap is waiting / contact ends at s_ct_until (ticks) */
static uint64_t s_ct_until;
/* ---- Digimon battles (2026-12-08, Rurounik's R3i design and code, classic_dm_link.h): when the player's Digimon
 * waits for a connection (battle menu > connect), a second E0C6200 runs an opponent Digimon (a Child of one of the
 * player's Digimon ROMs, V1-V4) and the two are wired together on the toys' link pin, so the ROMs fight the battle
 * themselves; nothing is decided or written by TamaNest. The opponent is not saved. main.c builds the opponents
 * in the background (cls_dm_make) and hands them over with cls_dm_set once they are ready. */
static volatile uint8_t s_dm_req;          /* a touch asked for a battle */
static volatile int s_dm_ev, s_dm_opp;     /* last event for main.c's log: 1 started, 2 finished, 3 stopped */
unsigned cls_dm_state_size(void) { return sizeof(ep_state); }
bool cls_dm_make(const uint8_t *rom, unsigned species, void *out_state, volatile bool *stop)
{
    ep_state *out = out_state;
    /* Rurounik's dm_matrix.c fixture: power on, set the clock (B, A+C, A, B, C), let the egg hatch and grow (420 s),
     * make it a Child of the given species with energy, then battle menu > connect (A x4, B) */
    ep_cpu *c = CLS_ALLOC_BIG(sizeof *c);
    if (!c) return false;
    ep_reset(c, rom);
    static const struct { uint16_t ms; uint8_t keys; } S[] = {
        {1000,0}, {100,2},{200,0}, {100,5},{200,0}, {100,4},{200,0}, {100,2},{200,0}, {100,1},{200,0} };
    bool ok = true;
    for (int phase = 0; phase < 4 && ok; phase++) {
        unsigned n = phase == 0 ? sizeof S / sizeof S[0] : phase == 1 ? 1 : phase == 2 ? 1 : 10;
        for (unsigned i = 0; i < n && ok; i++) {
            unsigned ms, k;
            if (phase == 0) { ms = S[i].ms; k = S[i].keys; }
            else if (phase == 1) { ms = 420000; k = 0; }
            else if (phase == 2) { c->s.ram[0xb] = (uint8_t)species; c->s.ram[0x8c] = 1; ms = 1000; k = 0; }
            else { ms = (i & 1) ? 200 : 100; k = (i & 1) ? 0 : (i < 8 ? 4 : 2); }
            uint64_t end = c->s.ticks + ep_profile_wall_ticks(ms * 1000ULL, c->osc3);
            ep_keys(c, k);
            unsigned cnt = 0;
            while (c->s.ticks < end && !c->s.illegal) {
                ep_step(c);
                if (!(++cnt & 0x3fff)) {
                    if (stop && *stop) ok = false;
#ifndef CLS_HOST
                    vTaskDelay(1);            /* (a background task: let the idle task run - task watchdog) */
#endif
                }
                if (!ok) break;
            }
            if (c->s.illegal) ok = false;
        }
    }
    ok = ok && c->s.ram[9] == 5 && c->s.ram[10] == 2;
    if (ok) *out = c->s;
    CLS_FREE(c);
    return ok;
}
void cls_dm_set(const uint8_t *const roms[4], const void *opp8)
{
    const ep_state *opp = opp8;
    if (!s_c || !s_ci || s_ci->kind != CLS_DIGI) return;
    if (!s_dm) { s_dm = CLS_ALLOC_FAST(sizeof *s_dm); if (!s_dm) s_dm = CLS_ALLOC_BIG(sizeof *s_dm); }
    if (!s_dm) return;
    memset(s_dm, 0, sizeof *s_dm);
    for (int i = 0; i < 4; i++) {
        s_dm->roms[i] = (uint8_t *)roms[i];
        if (roms[i]) { cl_dm_opponents[2 * i] = opp[2 * i]; cl_dm_opponents[2 * i + 1] = opp[2 * i + 1]; }
    }
}
int cls_dm_status(void)                   /* 0 no battle possible, 1 waiting for a connection, 2 battling */
{
    if (!s_dm || !s_c) return 0;
    return s_dm->active ? 2 : cl_dm_waiting(&s_c->s) ? 1 : 0;
}
void cls_dm_request(void) { s_dm_req = 1; }
bool cls_dm_test_child(void)              /* (developer test) the battle fixture's poke: a Child (species 3) with energy */
{
    if (!s_c) return false;
    s_c->s.ram[0xb] = 3; s_c->s.ram[0x8c] = 1;
    return true;
}
#ifdef CLS_HOST
void dmtest_poke(void) { cls_dm_test_child(); }   /* (Mac test only) */
#endif
int cls_dm_event(int *opp) { int e = s_dm_ev; s_dm_ev = 0; if (opp) *opp = s_dm_opp; return e; }
static void cls_rebase(void)
{
    if (s_dm && s_dm->active) cl_dm_end(s_dm, s_c, false);
    s_dm_req = 0;
    s_base = s_g || s_v3 || s_t7 ? 0 : s_c->s.ticks; s_us = 0; s_tcyc = 0;
    s_hz = s_t7 ? t7_snd_tone_hz(NULL) : s_v3 ? v3_tone_hz() : s_g ? mini_tone() : ep_hz(s_c);
    s_force = true; s_sh_left = 0; s_keys_prev = 0; s_ct_req = 0; s_ct_until = 0; s_gkeys = 0; cls_clock_follow_reset(); dt_reset_inputs();
}
void cls_reset(void)
{
    if (s_v3) { v3_reset(); cls_rebase(); return; }   /* (its EEPROM stays, like the real toy's) */
    if (s_t7) {                                       /* restart with the EEPROM kept, like the real toy's */
        static uint8_t ee[TN_T7_EE_BYTES];
        t7_eeprom_flush(); tn_t7_ee_export(ee);
        if (!t7_start(ee)) { s_t7 = false; return; }
        cls_rebase();
        return;
    }
    if (s_g) {
        s_g = s_ci->kind == CLS_DTECT ? dt_init(s_rom, s_ci->size) : mini_init(s_rom, s_ci->size);
        if (s_g) cls_rebase();
        return;
    }
    if (!s_c) return;
    ep_reset_profile(s_c, s_rom, s_ci->size, s_ci->osc3);
    cls_rebase();
}

/* ---- Motion: Tamaotch (2026-12-07, Mac tests tools/classic/shake.c). Its shake activity (menu item 4, mode
 * byte 0x120/0x121 = 0x0e) asks a few questions, then waits (state byte 0x1a0 = 8) for the toy to be shaken.
 * The toy has a vibration switch on K03; the game reads it in a sampling loop (ROM 0x8f7..0x8fd, X = 0xf40,
 * Y = 0x149) that counts a switch that closes and opens again within a few samples - a held K03 does nothing.
 * As Rurounik found, a pulse is delivered exactly there: K03 on at one visit of 0x8f8, off at the next. The
 * game needs 2-3 such pulses within ~0.15 s (a real switch rattles several times per shake), so one shake =
 * a burst of SHAKE_PULSES pulses SHAKE_GAP_MS apart. */
#define SHAKE_PULSES 3
#define SHAKE_GAP_MS 40
static bool otch_mode(const ep_state *s) { return (s->ram[0x120] | (s->ram[0x121] << 4)) == 0x0e; }
static bool otch_listen(const ep_state *s) { return otch_mode(s) && s->ram[0x1a0] == 8; }
bool cls_motion_wanted(void) { return s_c && s_ci && s_ci->motion == CLS_MOT_OTCH && otch_mode(&s_c->s); }
bool cls_motion_listening(void) { return s_c && s_ci && s_ci->motion == CLS_MOT_OTCH && otch_listen(&s_c->s); }
void cls_shake(void)
{
    if (!cls_motion_listening() || s_sh_left) return;
    s_sh_left = SHAKE_PULSES; s_sh_phase = 1;
    s_sh_next = s_c->s.ticks;
    s_sh_until = s_c->s.ticks + ep_profile_wall_ticks(180000, s_ci->osc3);
}
void cls_case_tap(void) { if (s_c && s_ci && s_ci->motion == CLS_MOT_CASE) s_ct_req = 1; }
/* ---- Yasashii's lamp buttons (2026-12-07). Inputs from BrickEmuPy's TamagotchiYasashii.brick (as Rurounik
 * mapped them): food K13, smile K12, heart K11, duck K10, bulb K03, scale K02, Select K01, Cancel K00. The six lamps
 * are the core's P0 P1 P2 R2 R1 R0 outputs, active low, in the same order as the buttons. TamaNest: the buttons are
 * tapped on the screen or picked with an A cursor (main.c); B = Select, C = Cancel. */
static const uint8_t PAD_K[6] = { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04 };
static volatile uint8_t s_pad; static volatile int s_cursor = -1;
int cls_pad_count(void) { return s_ci && s_ci->kind == CLS_YAS ? 6 : 0; }
static volatile uint8_t s_lamps;
void cls_set_pad(uint8_t down, int cursor) { s_pad = down; s_cursor = cursor; }
void cls_pad_state(uint8_t *lamps, uint8_t *held, int *cursor) { *lamps = s_lamps; *held = s_pad; *cursor = s_cursor; }
void cls_set_pad_art(const uint16_t *rgb, const uint8_t *alpha)
{
    CLS_FREE(s_pad_art); s_pad_art = NULL; CLS_FREE(s_pad_a); s_pad_a = NULL;
    if (rgb && alpha && (s_pad_art = CLS_ALLOC_BIG(12 * 64 * 64 * 2)) && (s_pad_a = CLS_ALLOC_BIG(12 * 64 * 64))) {
        memcpy(s_pad_art, rgb, 12 * 64 * 64 * 2); memcpy(s_pad_a, alpha, 12 * 64 * 64);
    } else { CLS_FREE(s_pad_art); s_pad_art = NULL; }
}
static unsigned map_keys(uint8_t k)
{
    if (s_ci->kind == CLS_YAS) {                  /* A is the cursor (main.c); B Select, C Cancel, plus the buttons */
        unsigned v = ((k & 2) ? 2u : 0u) | ((k & 4) ? 1u : 0u);
        const uint8_t pad = s_pad;
        for (int i = 0; i < 6; i++) if (pad & (1u << i)) v |= PAD_K[i];
        return v;
    }
    if (s_ci->motion == CLS_MOT_OTCH && (k & 5) == 5) return 0;   /* A and C together = a shake (cls_run_us) */
    /* A B C -> the toy's K02 K01 K00; a "tap" toy's 4th input (K03) is A and C together */
    if (s_ci->tap && (k & 5) == 5) return 8;
    return (unsigned)(((k & 1) << 2) | (k & 2) | ((k & 4) >> 2));
}
/* GPL191X: the core counts time in ticks of 1/1024 oscillator cycle. Run in pieces of GPL_PIECE_US so buzzer
 * changes get a time to within that. */
#define GPL_PIECE_US 125
static uint64_t gpl_ticks(uint64_t us)          /* game microseconds -> core ticks */
{
    const uint64_t per_s = (uint64_t)s_ci->osc3 * 1024u;
    return us / 1000000u * per_s + us % 1000000u * per_s / 1000000u;
}
static uint8_t s_gx;                             /* D-Tector: light sensor / trigger bits (cls_extra) */
void cls_extra(uint8_t bits) { s_gx = bits & 0x30; }
/* D-Tector inputs (2026-12-08, Rurounik's R3c/R3e, in game time):
 * - Steps: the toy's step input clocks a timer that counts every third rising edge, so one step is 3 pulses of
 *   12 ms high / 12 ms low, sent only while the toy has the input set up; steps wait in a queue (max 32).
 * - Wave (battle): the toy listens in three windows (state byte $E0 = 81 / 83 / 85). Its trigger is latched by a
 *   touch on the left half while Wave runs (C or the end of Wave lets it go); a new touch on the right half inside
 *   a window is one 16 ms flash on the light sensor. Outside Wave the touches go through as before (scanning).
 * - A red glow on the right of the picture while the toy listens (s_dt_glow). */
static uint8_t s_dt_pend, s_dt_ph, s_dt_wlast, s_dt_prevt;
static bool s_dt_hi, s_dt_hold, s_dt_glow;
static uint64_t s_dt_due, s_dt_wend;
void cls_dt_step(void) { if (s_dt_pend < 32) s_dt_pend++; }
static void dt_reset_inputs(void) { s_dt_pend = s_dt_ph = s_dt_wlast = s_dt_prevt = 0; s_dt_hi = s_dt_hold = s_dt_glow = false; s_dt_due = s_dt_wend = 0; }
static uint8_t dt_inputs(uint8_t k)
{
    const bool en = dt_step_input_ready();
    if (!en) { s_dt_ph = 0; s_dt_hi = false; }
    else if (!s_dt_ph && s_dt_pend) { s_dt_pend--; s_dt_ph = 6; s_dt_hi = true; s_dt_due = s_us + 12000; }
    else if (s_dt_ph && s_us >= s_dt_due) { s_dt_ph--; s_dt_hi = s_dt_ph && !s_dt_hi; s_dt_due = s_us + 12000; }
    if (s_dt_hi) k |= 8;
    const uint8_t st = dt_wave_state(), el = dt_wave_elapsed(), touch = k & 32;
    const bool gate = dt_wave_pin_enabled(), in_wave = gate && st >= 0x80 && st <= 0x85;
    if (!in_wave || (k & 4)) s_dt_hold = false; else if (k & 16) s_dt_hold = true;
    if (s_dt_hold) k |= 16;
    const bool listening = in_wave && (st == 0x81 || st == 0x83 || st == 0x85);
    if (touch && !s_dt_prevt && listening && el >= 10) { s_dt_wend = s_us + 16000; s_dt_wlast = st; }
    if (gate && st >= 0x80 && st <= 0x86) { k &= (uint8_t)~32u; if (listening && st == s_dt_wlast && s_us < s_dt_wend) k |= 32; }
    s_dt_prevt = touch;
    const bool glow = listening && el >= 10 && dt_lcd_on();
    if (glow != s_dt_glow) { s_dt_glow = glow; s_force = true; }
    return k;
}
static void gpl_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    /* A B C -> the toy's three keys (bits 0..2, as in Rurounik's adapter; Mini: B = select), D-Tector extras 3..5 */
    const bool dt = s_ci->kind == CLS_DTECT;
    while (us) {
        const uint8_t kk = dt ? dt_inputs((uint8_t)((keys & 7) | s_gx)) : (uint8_t)(keys & 7);
        if (kk != s_gkeys) { s_gkeys = kk; mini_keys(kk); }
        const uint32_t n = us > GPL_PIECE_US ? GPL_PIECE_US : us;
        const uint64_t a = gpl_ticks(s_us), b = gpl_ticks(s_us + n);
        s_us += n; us -= n;
        if (!mini_run((uint32_t)(b - a))) { s_g = false; return; }   /* (an opcode the core does not know: stop) */
        const unsigned hz = mini_tone();
        if (hz != s_hz) { s_hz = hz; if (tone) tone(s_us * 1000u, hz); }
    }
}
/* Connection v3: ticks of 1/128 cycle at 4 MHz = 512 per microsecond; same pieces as GPL191X for the buzzer */
static void v3_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    if ((keys & 7) != s_gkeys) { s_gkeys = keys & 7; v3_set_keys(s_gkeys); }   /* bit 0 left (A), 1 middle, 2 right */
    while (us) {
        const uint32_t n = us > GPL_PIECE_US ? GPL_PIECE_US : us;
        s_us += n; us -= n;
        (void)v3_run((uint64_t)n * (V3_CLOCK / 1000000u * V3_TICKS));   /* (the core carries its own overrun on) */
        const unsigned hz = v3_tone_hz();
        if (hz != s_hz) { s_hz = hz; if (tone) tone(s_us * 1000u, hz); }
    }
}
/* Tama-Go / Friends: cycles at osc3 (3.03 MHz), in the same pieces for the buzzer; t7_step_cycles may run a little
 * over, which is carried on (s_tcyc counts what really ran) */
static void t7_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    if ((keys & 7) != s_gkeys) { s_gkeys = keys & 7; t7_set_buttons(s_gkeys); }   /* bit 0 A, 1 B, 2 C */
    while (us) {
        const uint32_t n = us > GPL_PIECE_US ? GPL_PIECE_US : us;
        if (fl_on() && fl_cpu_service(s_us * 4u, t7_snap_now)) {
            /* (Friends link menu / save: the game is held still; its time is skipped, not caught up later) */
            s_us += n; us -= n;
            s_tcyc = s_us * s_ci->osc3 / 1000000u;
            if (s_hz) { s_hz = 0; if (tone) tone(s_us * 1000u, 0); }
            continue;
        }
        s_us += n; us -= n;
        const uint64_t want = s_us * s_ci->osc3 / 1000000u;
        if (want > s_tcyc) {
            const uint32_t did = t7_step_cycles((uint32_t)(want - s_tcyc));
            extern bool tn_friends_local_gate_pending(void);
            if (!did && fl_on() && tn_friends_local_gate_pending()) s_tcyc = want;   /* (stopped at the link gate) */
            else if (!did) { s_t7 = false; return; }
            else s_tcyc += did;
        }
        const unsigned hz = t7_snd_tone_hz(NULL);
        if (hz != s_hz) { s_hz = hz; if (tone) tone(s_us * 1000u, hz); }
        fig_tick();
        if (t7_is_friends()) fb_tick();
    }
}
void cls_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    if (s_t7) { t7_run_us(us, keys, tone); return; }
    if (s_v3) { v3_run_us(us, keys, tone); return; }
    if (s_g) { gpl_run_us(us, keys, tone); return; }
    if (!s_c) return;
    unsigned base = map_keys(keys);
    if (s_ci->motion == CLS_MOT_OTCH) {
        if ((keys & 5) == 5 && (s_keys_prev & 5) != 5) cls_shake();
        else if (base) s_sh_left = 0;                               /* a button press ends a shake */
    }
    if (s_ci->motion == CLS_MOT_CASE) {           /* (case tap: a contact on K03 for 80 ms of game time; any key ends it) */
        if (keys & 7) { s_ct_req = 0; s_ct_until = 0; }
        else if (s_ct_req) {
            s_ct_req = 0;
            if (s_ct_until <= s_c->s.ticks) s_ct_until = s_c->s.ticks + ep_profile_wall_ticks(80000, s_ci->osc3);
        }
    }
    s_keys_prev = keys;
    if (s_dm) {
        if (s_dm_req) {
            s_dm_req = 0;
            if (!keys) {
                ep_keys(s_c, 0);
                if (cl_dm_start(s_dm, s_c, (uint32_t)(s_c->s.ticks ^ (s_c->s.ticks >> 23)))) { s_dm_ev = 1; s_dm_opp = s_dm->choice; }
            }
        }
        if (s_dm->active) base &= 1u;          /* (during the battle only C reaches the game: its cancel) */
    }
    ep_keys(s_c, base | (s_sh_left && s_sh_phase == 2 ? 8 : 0) | (s_ct_until > s_c->s.ticks ? 8 : 0));
    s_us += us;
    const uint64_t target = s_base + ep_profile_wall_ticks(s_us, s_ci->osc3);
    while (s_c->s.ticks < target) {
        if (s_sh_left) {
            ep_state *st = &s_c->s;
            if (!otch_listen(st) || st->ticks >= s_sh_until) { s_sh_left = 0; ep_keys(s_c, base); }
            else if (st->ticks >= s_sh_next && st->pc == 0x08f8 && st->x == 0xf40 && st->y == 0x149) {
                if (s_sh_phase == 1) { ep_keys(s_c, base | 8); s_sh_phase = 2; }
                else {
                    ep_keys(s_c, base);
                    s_sh_phase = 1;
                    if (--s_sh_left) {
                        s_sh_next = st->ticks + ep_profile_wall_ticks(SHAKE_GAP_MS * 1000, s_ci->osc3);
                        s_sh_until = s_sh_next + ep_profile_wall_ticks(180000, s_ci->osc3);
                    }
                }
            }
        }
        if (s_ct_until && s_c->s.ticks >= s_ct_until) { s_ct_until = 0; ep_keys(s_c, base); }
        if (s_dm && s_dm->active) {
            cl_dm_step(s_dm, s_c);
            if (!s_dm->active) s_dm_ev = s_dm->success ? 2 : 3;
        } else ep_step(s_c);
        unsigned hz = ep_hz(s_c);
        if (hz != s_hz) { s_hz = hz; if (tone) tone(ep_profile_ns(s_c->s.ticks - s_base, s_ci->osc3), hz); }
        if (s_c->s.illegal) break;
    }
}
uint64_t cls_time_ns(void) { return s_g || s_v3 || s_t7 ? s_us * 1000u : s_c ? ep_profile_ns(s_c->s.ticks - s_base, s_ci->osc3) : 0; }
unsigned cls_tone_hz(void) { return s_hz; }

/* ---- The game's own clock (see CLS_CLK_* in classic_game.h) ---- */
/* GPL191X clocks: the core has no RAM access of its own, so read / change its saved state (RAM is the last
 * 0x340 bytes of it, guest addresses 0x40..0x37f) */
static uint8_t s_gst[1024];
#define GPL_RAM(a) s_gst[mini_state_size() - 0x340 + (a) - 0x40]
static bool gpl_clock_get(int *secs)
{
    if (mini_state_size() > sizeof s_gst) return false;
    mini_save(s_gst);
    const int hs = GPL_RAM(0x97), m = GPL_RAM(0x98), h = GPL_RAM(0x99);
    if (hs > 119 || m > 59 || h > 23) return false;
    *secs = h * 3600 + m * 60 + hs / 2;
    return true;
}
static void gpl_clock_set(int secs)
{
    if (mini_state_size() > sizeof s_gst) return;
    mini_save(s_gst);
    GPL_RAM(0x97) = (uint8_t)(secs % 60 * 2); GPL_RAM(0x98) = (uint8_t)(secs / 60 % 60); GPL_RAM(0x99) = (uint8_t)(secs / 3600);
    mini_load(s_gst, mini_state_size());
    s_force = true;
}
/* Connection V3 (found by mameise, Paramix V3Emu): seconds 0x81 (ones) 0x82 (tens), minutes 0x83 0x84, hour 0x85
 * (1..12, 0 = never set: the clock stands until it is set once in the game), 0x86 PM, day 0x13D (ones) 0x13E (tens),
 * month 0x13F (1..12) */
static int s_ck_mo, s_ck_day;
void cls_clock_date(int month, int day) { s_ck_mo = month; s_ck_day = day; }
#define V3R(a) v3_ram()[(a) - 0x40]
static bool v3_clock_get(int *secs)
{
    const int s1 = V3R(0x81), s10 = V3R(0x82), m1 = V3R(0x83), m10 = V3R(0x84), h12 = V3R(0x85), pm = V3R(0x86);
    if (s1 > 9 || s10 > 5 || m1 > 9 || m10 > 5 || h12 < 1 || h12 > 12 || pm > 1) return false;
    *secs = (h12 % 12 + 12 * pm) * 3600 + (m10 * 10 + m1) * 60 + s10 * 10 + s1;
    return true;
}
static void v3_clock_set(int secs)
{
    const int h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
    V3R(0x81) = (uint8_t)(sec % 10); V3R(0x82) = (uint8_t)(sec / 10); V3R(0x83) = (uint8_t)(m % 10); V3R(0x84) = (uint8_t)(m / 10);
    V3R(0x85) = (uint8_t)(h % 12 ? h % 12 : 12); V3R(0x86) = (uint8_t)(h >= 12);
    if (s_ck_mo >= 1 && s_ck_mo <= 12 && s_ck_day >= 1 && s_ck_day <= 31) {
        V3R(0x13D) = (uint8_t)(s_ck_day % 10); V3R(0x13E) = (uint8_t)(s_ck_day / 10); V3R(0x13F) = (uint8_t)s_ck_mo;
    }
    s_force = true;
}
#define T7_H 0x0306
#define T7_M 0x0307
#define T7_D 0x0305
#define T7_MO 0x0304
static bool t7_clock_get(int *secs)
{
    const int h = t7_ram_read(T7_H), m = t7_ram_read(T7_M), sec = t7_ram_read(t7_rtc_sec_addr());
    if (h > 23 || m > 59 || sec > 59) return false;   /* (hour 255: the game asks for the time) */
    *secs = h * 3600 + m * 60 + sec;
    return true;
}
static void t7_clock_set(int secs)
{
    t7_ram_write(T7_H, (uint8_t)(secs / 3600)); t7_ram_write(T7_M, (uint8_t)(secs / 60 % 60));
    t7_ram_write(t7_rtc_sec_addr(), (uint8_t)(secs % 60));
    if (s_ck_mo >= 1 && s_ck_mo <= 12 && s_ck_day >= 1 && s_ck_day <= 31) {
        t7_ram_write(T7_MO, (uint8_t)s_ck_mo); t7_ram_write(T7_D, (uint8_t)s_ck_day);
    }
    s_force = true;
}
bool cls_clock_get(int *secs)
{
    if (s_t7) return s_ci->clk == CLS_CLK_T7 && t7_clock_get(secs);
    if (s_v3) return s_ci->clk == CLS_CLK_V3 && v3_clock_get(secs);
    if (s_g) return s_ci->clk == CLS_CLK_MINI && gpl_clock_get(secs);
    if (!s_c || !s_ci || !s_ci->clk) return false;
    const uint8_t *r = s_c->s.ram;
    int h;
    const int o = s_ci->clk == CLS_CLK_OTCH ? 0x102 : s_ci->clk == CLS_CLK_UMI ? 0x011 : s_ci->clk == CLS_CLK_12 ? 0x01a : 0x010;
    const int s1 = r[o] & 15, s10 = r[o + 1] & 15, m1 = r[o + 2] & 15, m10 = r[o + 3] & 15;
    if (s1 > 9 || s10 > 5 || m1 > 9 || m10 > 5) return false;
    const int a = r[o + 4] & 15, b = r[o + 5] & 15;
    if (s_ci->clk == CLS_CLK_24) {
        if (b > 1) return false;                         /* (2 = not set yet) */
        h = a + 16 * b;
        if (h > 23) return false;
    } else if (s_ci->clk == CLS_CLK_12) {
        if (a < 1 || a > 12 || b > 1) return false;
        h = a % 12 + 12 * b;
    } else if (s_ci->clk == CLS_CLK_OTCH) {
        if (a > 9 || (b & 6) || a + 10 * (b & 1) > 11) return false;
        h = a + 10 * (b & 1) + ((b & 8) ? 12 : 0);
    } else {
        const int h12 = a + 10 * b, c = r[o + 6] & 15, d = r[o + 7] & 15, pm = r[0x010] & 15;
        if (a > 9 || b > 1 || c > 9 || d > 2 || pm > 1) return false;
        h = c + 10 * d;
        if (h > 23 || h12 < 1 || h12 > 12 || h12 % 12 != h % 12 || pm != (h >= 12)) return false;
    }
    *secs = h * 3600 + (m10 * 10 + m1) * 60 + s10 * 10 + s1;
    return true;
}
void cls_clock_set(int secs)
{
    secs %= 86400; if (secs < 0) secs += 86400;
    if (s_t7) { if (s_ci->clk == CLS_CLK_T7) t7_clock_set(secs); return; }
    if (s_v3) { if (s_ci->clk == CLS_CLK_V3) v3_clock_set(secs); return; }
    if (s_g) { if (s_ci->clk == CLS_CLK_MINI) gpl_clock_set(secs); return; }
    if (!s_c || !s_ci || !s_ci->clk) return;
    uint8_t *r = s_c->s.ram;
    const int h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
    const int o = s_ci->clk == CLS_CLK_OTCH ? 0x102 : s_ci->clk == CLS_CLK_UMI ? 0x011 : s_ci->clk == CLS_CLK_12 ? 0x01a : 0x010;
    r[o] = sec % 10; r[o + 1] = sec / 10; r[o + 2] = m % 10; r[o + 3] = m / 10;
    if (s_ci->clk == CLS_CLK_24) { r[o + 4] = h & 15; r[o + 5] = h >> 4; }
    else if (s_ci->clk == CLS_CLK_12) { const int h12 = h % 12 ? h % 12 : 12; r[o + 4] = h12; r[o + 5] = h >= 12; }
    else if (s_ci->clk == CLS_CLK_OTCH) { r[o + 4] = h % 12 % 10; r[o + 5] = (h % 12 >= 10) | (h >= 12 ? 8 : 0); }
    else {
        const int h12 = h % 12 ? h % 12 : 12;
        r[0x010] = h >= 12; r[o + 4] = h12 % 10; r[o + 5] = h12 / 10; r[o + 6] = h % 10; r[o + 7] = h / 10;
    }
}
static int s_ck_prev = -1, s_ck_run;
static uint64_t s_ck_t;
static bool s_ck_synced, s_ck_jumped;
void cls_clock_follow_reset(void) { s_ck_prev = -1; s_ck_run = 0; s_ck_synced = s_ck_jumped = false; }
static int day_diff(int a, int b) { int d = (a - b) % 86400; if (d > 43200) d -= 86400; if (d < -43200) d += 86400; return d; }
bool cls_clock_follow(int board, int *was)
{
    int g;
    const uint64_t t = cls_time_ns();
    if (s_t7 && s_ci->clk == CLS_CLK_T7) {
        /* Tama-Go / Friends ask for the time with hour 255 (setup after a fresh start); as Paramix's T7Emu, fill in
         * the board's date and time once it was seen twice, so the player only confirms it (the game takes the time
         * only once the hour changed, so midnight could not be entered otherwise) */
        static int asked;
        if (t7_ram_read(T7_H) == 255) {
            if (board >= 0 && ++asked == 2) { t7_clock_set(board); if (was) *was = 0; s_ck_prev = -1; s_ck_run = 0; return true; }
            return false;
        }
        asked = 0;
    }
    if (!cls_clock_get(&g)) { s_ck_prev = -1; s_ck_run = 0; return false; }
    if (s_ck_prev >= 0) {
        const int el = (int)((t - s_ck_t + 500000000ULL) / 1000000000ULL);   /* game seconds since the last look */
        const int d = day_diff(g, s_ck_prev + el);
        if (d > 2 || d < -2) s_ck_jumped = true;                             /* the game changed its own clock */
        s_ck_run = g != s_ck_prev ? s_ck_run + 1 : 0;                       /* standing still: being set */
    }
    s_ck_prev = g; s_ck_t = t;
    if ((s_ck_synced && !s_ck_jumped) || s_ck_run < 2 || board < 0) return false;
    s_ck_synced = true; s_ck_jumped = false;
    const int d = day_diff(board, g);
    if (d >= -1 && d <= 1) return false;
    cls_clock_set(board);
    if (was) *was = g;
    s_ck_prev = board % 86400;
    return true;
}
static bool v3_screen_on(void) { int m; v3_vram(&m); return m != 0; }
bool cls_screen_on(void) { return s_t7 ? true : s_v3 ? v3_screen_on() : s_g ? dt_lcd_on() : s_c && !(s_c->s.io[0x71] & 8); }

/* ---- The picture: the toy's LCD drawn on the 128x128 game screen. 32x16 dots at a 4 px pitch (3x3 dot,
 * 1 px gap) in the middle (y 32..95), four icons above and four below (16x16, our own art). Dots and icons
 * that are off show faintly, like an LCD. */
#define RGB565(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
/* PALETTE (2026-12-08, Rurounik's classic palettes): s_pal = paper, light, mid, dark (ink). The 1-bit toys use paper
 * and ink; Tama-Go / Friends also light and mid for their two grey shades. s_pal4: the light/mid tones come from the
 * palette (else mixed from ink and paper, as before). ORIGINAL = TamaNest's own LCD colours below. */
#define PAPER0 RGB565(196, 204, 182)
#define GHOST0 RGB565(188, 196, 174)
#define INK0   RGB565(34, 38, 40)
static uint16_t s_pal[4] = { PAPER0, 0, 0, INK0 }, s_ghost = GHOST0;
static bool s_pal4;
#define PAPER s_pal[0]
#define GHOST s_ghost
#define INK   s_pal[3]
static void fill(uint16_t *pic, int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) pic[j * 128 + i] = c;
}
void cls_force_picture(void) { s_force = true; }
static uint16_t mix565(uint16_t a, uint16_t b, int wa, int wt);
void cls_set_palette(const uint16_t *p4)
{
    if (!p4) { s_pal[0] = PAPER0; s_pal[3] = INK0; s_ghost = GHOST0; s_pal4 = false; }
    else {
        for (int i = 0; i < 4; i++) s_pal[i] = p4[i];
        if (s_pal[3] == CLS_KEY_BG || s_pal[3] == CLS_KEY_GH || s_pal[3] == CLS_KEY_ION || s_pal[3] == CLS_KEY_IOFF) s_pal[3] = 0;   /* (never a key) */
        if (s_pal[0] == s_pal[3]) s_pal[0] ^= 0x0841;                                           /* (ink must differ from paper) */
        s_ghost = mix565(s_pal[3], s_pal[0], 3, 64); s_pal4 = true;
    }
    s_force = true;
}
uint16_t cls_ink(void) { return INK; }
uint16_t cls_paper(void) { return PAPER; }
static inline uint16_t shade(int v, uint16_t under)   /* Tama-Go / Friends shades 1..2 (and lit 3) */
{
    if (v == 3) return INK;
    if (s_pal4 && !s_keyed && !s_sk_bg) return s_pal[v];
    return mix565(INK, s_keyed ? PAPER : under, v * 21, 64);
}
static uint16_t mix565(uint16_t a, uint16_t b, int wa, int wt)   /* (a * wa + b * (wt - wa)) / wt per channel */
{
    int r = ((a >> 11) * wa + (b >> 11) * (wt - wa)) / wt;
    int g = (((a >> 5) & 63) * wa + ((b >> 5) & 63) * (wt - wa)) / wt;
    int bl = ((a & 31) * wa + (b & 31) * (wt - wa)) / wt;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
void cls_set_keyed(bool on) { s_keyed = on; s_force = true; }
static bool s_sk_icons_off;                     /* (developer builds: show the built-in icons instead of the skin's) */
void cls_skin_icons_off(bool off) { s_sk_icons_off = off; s_force = true; }
bool cls_skin_icons_have(void) { return s_sk_has_icons; }
const uint16_t (*cls_icon_art(void))[16]
{
    if (s_sk_has_icons && !s_sk_icons_off) return (const uint16_t (*)[16])s_sk_icons;
    switch (s_ci ? s_ci->icons : CLS_ICO_TAMA) {   /* each toy lights its icons in its own order (bug report 2026-12-07: Umino) */
    case CLS_ICO_DIGI:   return CLS_ICONS_DIGI;
    case CLS_ICO_TAMA2:  return CLS_ICONS_TAMA2;
    case CLS_ICO_MORINO: return CLS_ICONS_MORINO; case CLS_ICO_OTCH: return CLS_ICONS_TAMAOTCH;
    default:             return CLS_ICONS_TAMA;
    }
}
void cls_set_skin(const uint16_t *bg, const uint8_t *alpha, const uint16_t (*icons)[16])
{
    CLS_FREE(s_sk_bg); s_sk_bg = NULL;
    if (bg && (s_sk_bg = CLS_ALLOC_BIG(128 * 128 * 2)))
        for (int i = 0; i < 128 * 128; i++) s_sk_bg[i] = alpha && alpha[i] < 255 ? mix565(bg[i], PAPER, alpha[i], 255) : bg[i];
    s_sk_has_icons = icons != NULL;
    if (icons) memcpy(s_sk_icons, icons, sizeof s_sk_icons);
    s_force = true;
}
/* Yasashii's buttons as 64x64 sprites for the panel's full resolution (owner 2026-12-07: smoother, and outside the
 * LCD picture - main.c draws them in the shell border). Built-in look: a round face (r 25.5) with a rim (to 28.5)
 * and our own picture, its 16x16 pixels enlarged 3x with Scale3x and softened at the edges; a lit lamp turns the
 * face red, a held button is a little darker, the A cursor is a dark ring (28.5..32). Or the player's buttons.png. */
static inline float clampf(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void icon36(const uint16_t ic[16], uint8_t out36[36 * 36])
{
    static uint8_t *big;                               /* (PSRAM, kept: 4.6 KB is too much for the display task's stack) */
    if (!big && !(big = CLS_ALLOC_BIG(48 * 48 * 2))) { memset(out36, 0, 36 * 36); return; }
    uint8_t *out = big + 48 * 48;
#define B(x, y) ((x) >= 0 && (x) < 16 && (y) >= 0 && (y) < 16 && (ic[(y)] & (0x8000 >> (x))) ? 1 : 0)
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const int A = B(x - 1, y - 1), Bb = B(x, y - 1), C = B(x + 1, y - 1), D = B(x - 1, y), E = B(x, y), F = B(x + 1, y);
            const int G = B(x - 1, y + 1), H = B(x, y + 1), I = B(x + 1, y + 1);
            int e[9];
            for (int k = 0; k < 9; k++) e[k] = E;
            if (Bb != H && D != F) {                   /* Scale3x */
                e[0] = D == Bb ? D : E;
                e[1] = (D == Bb && E != C) || (Bb == F && E != A) ? Bb : E;
                e[2] = Bb == F ? F : E;
                e[3] = (D == Bb && E != G) || (D == H && E != A) ? D : E;
                e[5] = (Bb == F && E != I) || (H == F && E != C) ? F : E;
                e[6] = D == H ? D : E;
                e[7] = (D == H && E != I) || (H == F && E != G) ? H : E;
                e[8] = H == F ? F : E;
            }
            for (int k = 0; k < 9; k++) big[(y * 3 + k / 3) * 48 + x * 3 + k % 3] = (uint8_t)e[k];
        }
#undef B
    for (int y = 0; y < 48; y++)                       /* soften: centre counts 4, neighbours 1 */
        for (int x = 0; x < 48; x++) {
            int sum = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) {
                    const int u = x + i, v = y + j;
                    if (u >= 0 && u < 48 && v >= 0 && v < 48) sum += big[v * 48 + u] * (i == 0 && j == 0 ? 4 : 1);
                }
            out[y * 48 + x] = (uint8_t)(sum * 255 / 12);
        }
    for (int y = 0; y < 36; y++)                       /* 48 -> 36 (bilinear) so it sits inside the face */
        for (int x = 0; x < 36; x++) {
            const float u = (x + 0.5f) * 48 / 36 - 0.5f, v = (y + 0.5f) * 48 / 36 - 0.5f;
            const int u0 = (int)u, v0 = (int)v, u1 = u0 < 47 ? u0 + 1 : 47, v1 = v0 < 47 ? v0 + 1 : 47;
            const float fu = u - u0, fv = v - v0;
            const float t = out[v0 * 48 + u0] * (1 - fu) * (1 - fv) + out[v0 * 48 + u1] * fu * (1 - fv)
                          + out[v1 * 48 + u0] * (1 - fu) * fv + out[v1 * 48 + u1] * fu * fv;
            out36[y * 36 + x] = (uint8_t)(t + 0.5f);
        }
}
static uint16_t mixf(uint16_t a, uint16_t b, float t)   /* t of a over b */
{
    const int w = (int)(t * 256 + 0.5f);
    return mix565(a, b, w, 256);
}
void cls_pad_sprite(int k, bool lit, bool held, bool cur, uint16_t *rgb, uint8_t *alpha)
{
    static uint8_t icon[36 * 36]; static int icon_k = -1, ox = 14, oy = 14;
    if (!s_pad_art && icon_k != k) {
        icon36(CLS_ICONS_YASASHII[k], icon); icon_k = k;
        int x0 = 16, x1 = -1, y0 = 16, y1 = -1;        /* centre the drawn part, not the 16x16 cell (owner 2026-12-07) */
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                if (CLS_ICONS_YASASHII[k][y] & (0x8000 >> x)) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        ox = x1 < 0 ? 14 : 14 + (int)lroundf((16 - (x0 + x1 + 1)) * 36.0f / 32.0f);
        oy = y1 < 0 ? 14 : 14 + (int)lroundf((16 - (y0 + y1 + 1)) * 36.0f / 32.0f);
    }
    const uint16_t RING = RGB565(40, 44, 52);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const float dx = x - 31.5f, dy = y - 31.5f, d = sqrtf(dx * dx + dy * dy);
            uint16_t c = RING; float a = 0;
            if (s_pad_art) {                           /* the player's picture: cells by row (unlit / lit), column */
                const int i = (((k / 3) * 2 + lit) * 64 + y) * 192 + (k % 3) * 64 + x;
                const float pa = s_pad_a[i] / 255.0f;
                if (pa > 0) { c = s_pad_art[i]; a = pa; }
            } else {
                const float rim = clampf(28.5f - d), face = clampf(25.5f - d);
                if (rim > 0) { c = RGB565(150, 124, 40); a = rim; }
                if (face > 0) {
                    const int t = y < 6 ? 0 : y > 57 ? 51 : y - 6;              /* 0..51 top to bottom */
                    uint16_t f = lit ? mix565(RGB565(255, 160, 150), RGB565(232, 72, 72), 51 - t, 51)
                                     : mix565(RGB565(214, 202, 172), RGB565(172, 160, 132), 51 - t, 51);
                    const int ix = x - ox, iy = y - oy;
                    if (ix >= 0 && ix < 36 && iy >= 0 && iy < 36 && icon[iy * 36 + ix])
                        f = mix565(lit ? RGB565(110, 30, 30) : RGB565(72, 64, 52), f, icon[iy * 36 + ix], 255);
                    c = mixf(f, c, face);
                }
            }
            if (held) c = mix565(RGB565(0, 0, 0), c, 1, 6);
            if (cur) {                                 /* the A cursor: a dark ring on top, 28.5..32 */
                const float rc = clampf(32.0f - d) * clampf(d - 27.5f);
                if (rc > 0) { c = a > 0 ? mixf(RING, c, rc) : RING; a = rc + a * (1 - rc); }
            }
            rgb[y * 64 + x] = c; alpha[y * 64 + x] = (uint8_t)(clampf(a) * 255 + 0.5f);
        }
}
/* GPL191X picture: a plain dot matrix, centred. Mini 2017 16x16 at a 7 px pitch (6x6 dots), D-Tector 30x32 at
 * 4 px (3x3), like the E0C6200 toys. Same three looks: keyed, the player's picture, plain. */
static uint8_t s_gpix[960];
static bool gpl_picture(uint16_t *pic)
{
    uint8_t px[960];
    const bool dt = s_ci->kind == CLS_DTECT;
    const int w = dt ? 30 : 16, h = dt ? 32 : 16, pitch = dt ? 4 : 7, dot = pitch - 1;
    const int ox = (128 - (w * pitch - 1)) / 2, oy = (128 - (h * pitch - 1)) / 2;
    if (dt) dt_display(px); else mini_display(px);
    if (!s_force && !memcmp(px, s_gpix, (size_t)(w * h))) return false;
    s_force = false; memcpy(s_gpix, px, (size_t)(w * h));
    if (s_keyed) for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
    else if (s_sk_bg) memcpy(pic, s_sk_bg, 128 * 128 * 2);
    else for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const bool on = px[y * w + x] != 0;
            for (int j = 0; j < dot; j++)
                for (int i = 0; i < dot; i++) {
                    uint16_t *q = &pic[(oy + y * pitch + j) * 128 + ox + x * pitch + i];
                    *q = on ? INK : s_keyed ? CLS_KEY_GH : s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
                }
        }
    if (dt && s_dt_glow)                         /* Wave: a soft red glow at the right edge (half an ellipse) */
        for (int y = 36; y < 92; y++)
            for (int x = 96; x < 128; x++) {
                const int dx = 127 - x, dy = y - 63;
                const int d = dx * dx * 784 / (32 * 32) + dy * dy * 784 / (28 * 28);   /* 0 at the edge .. 784 rim */
                if (d >= 784) continue;
                const int a = 30 - d * 30 / 784;
                uint16_t *q = &pic[y * 128 + x];
                const uint16_t under = *q == CLS_KEY_BG || *q == CLS_KEY_GH ? PAPER : *q;
                *q = mix565(0xF964u, under, a, 64);
            }
    return true;
}
/* mameise's 20x20 icons (Paramix Studio, GPL-3.0; classic/paramix_icons.h), five above and five below the picture,
 * spread over the 128 px like Paramix's icon_x(). Level v: 3 = full ink, 1..2 = lighter shades, 0 = off (faint). */
#define PX_IX(k) (((k) % 5) * 128 / 5 + 2)
static void px_icon(uint16_t *pic, const uint32_t *art, int ox, int oy, int v)
{
    for (int y = 0; y < 20; y++) {
        if (oy + y < 0 || oy + y > 127 || !art[y]) continue;
        for (int x = 0; x < 20; x++)
            if (art[y] & (0x80000u >> x)) {
                uint16_t *q = &pic[(oy + y) * 128 + ox + x];
                *q = v ? shade(v, *q) : s_keyed ? CLS_KEY_GH : s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
            }
    }
}
/* Connection v3 picture: 32x30 dots at a 3 px pitch (2x2 dots) in the middle (x 16..110, y 19..107), five icons
 * above and five below (mameise's 20x20 icons, CLS_PX_V3), lit by the LCD segments the face of BrickEmuPy names
 * (byte, bit; as Paramix Studio's V3Emu). With a screen picture (keyed) the icons are drawn as ink / off-segment keys. */
static const uint8_t V3_SEG[10][2] = { { 0, 7 }, { 1, 0 }, { 1, 1 }, { 1, 2 }, { 1, 3 }, { 6, 3 }, { 6, 2 }, { 6, 1 }, { 6, 0 }, { 5, 7 } };
static uint8_t s_vpix[30 * 32 / 8 + 2]; static int s_vmode = -1;
static bool v3_picture(uint16_t *pic)
{
    int mode; const uint8_t *v = v3_vram(&mode);
    uint8_t bits[sizeof s_vpix];
    memset(bits, 0, sizeof bits);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 32; x++) {
            const int k = V3_LCD[y][x];
            if (mode == 2 || (mode == 1 && ((v[k >> 3] >> (k & 7)) & 1))) bits[(y * 32 + x) >> 3] |= (uint8_t)(1u << (x & 7));
        }
    uint16_t ic = 0;
    for (int i = 0; i < 10; i++) if (mode == 2 || (mode == 1 && ((v[V3_SEG[i][0]] >> V3_SEG[i][1]) & 1))) ic |= (uint16_t)(1u << i);
    bits[sizeof bits - 2] = (uint8_t)ic; bits[sizeof bits - 1] = (uint8_t)(ic >> 8);
    if (!s_force && mode == s_vmode && !memcmp(bits, s_vpix, sizeof bits)) return false;
    s_force = false; s_vmode = mode; memcpy(s_vpix, bits, sizeof bits);
    if (s_keyed) for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
    else if (s_sk_bg) memcpy(pic, s_sk_bg, 128 * 128 * 2);
    else for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 32; x++) {
            const bool on = (bits[(y * 32 + x) >> 3] >> (x & 7)) & 1;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    uint16_t *q = &pic[(19 + y * 3 + j) * 128 + 16 + x * 3 + i];
                    *q = on ? INK : s_keyed ? CLS_KEY_GH : s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
                }
        }
    for (int k = 0; k < 10; k++) px_icon(pic, CLS_PX_V3[k], PX_IX(k), k < 5 ? -2 : 109, (ic >> k) & 1 ? 3 : 0);
    return true;
}
/* Tama-Go / Friends picture: 48x31 dots in four shades as 2x2 game pixels (96x62) in the middle (x 16..111,
 * y 33..94), five icons above and five below like the v3 (mameise's icons: CLS_PX_TAMAGO / _FRIENDS, in the T7
 * core's icon order). Shade 0 = off (faint), 1..3 = light grey .. full ink. */
static uint8_t s_tpix[48 * 31 + 10];
static bool t7_picture(uint16_t *pic)
{
    uint8_t cur[sizeof s_tpix];
    t7_get_display(cur); t7_get_icons(cur + 48 * 31);
    for (unsigned i = 0; i < sizeof cur; i++) cur[i] &= 3;
    if (!s_force && !memcmp(cur, s_tpix, sizeof cur)) return false;
    s_force = false; memcpy(s_tpix, cur, sizeof cur);
    if (s_keyed) for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
    else if (s_sk_bg) memcpy(pic, s_sk_bg, 128 * 128 * 2);
    else for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    for (int y = 0; y < 31; y++)
        for (int x = 0; x < 48; x++) {
            const int v = cur[y * 48 + x];
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    uint16_t *q = &pic[(33 + y * 2 + j) * 128 + 16 + x * 2 + i];
                    *q = v ? shade(v, *q) : s_keyed ? CLS_KEY_GH : s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
                }
        }
    const uint32_t (*art)[20] = s_ci->size == 786432 ? CLS_PX_FRIENDS : CLS_PX_TAMAGO;
    for (int k = 0; k < 10; k++) px_icon(pic, art[k], PX_IX(k), k < 5 ? 6 : 101, cur[48 * 31 + k]);
    return true;
}
bool cls_picture(uint16_t *pic)
{
    if (s_t7) return t7_picture(pic);
    if (s_v3) return v3_picture(pic);
    if (s_g) return gpl_picture(pic);
    if (!s_c) return false;
    uint32_t rows[16]; uint8_t icons;
    if (s_ci->kind == CLS_YAS) { uint8_t l; ep_frame_yas(s_c, rows, &l); icons = (uint8_t)((l ^ 0x3f) & 0x3f); }   /* lamps */
    else if (s_ci->kind == CLS_DIGI) ep_frame_digimon(s_c, rows, &icons);
    else ep_frame(s_c, s_ci->kind == CLS_TAMA_ALT, rows, &icons);
    if (!s_force && icons == s_icons && !memcmp(rows, s_rows, sizeof rows)) return false;
    s_force = false; memcpy(s_rows, rows, sizeof rows); s_icons = icons;
    if (s_keyed) {                              /* the caller fills in its full-resolution picture */
        for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 32; x++)
                fill(pic, x * 4, 32 + y * 4, 3, 3, (rows[y] >> x) & 1 ? INK : CLS_KEY_GH);
    } else if (s_sk_bg) {                       /* the player's picture: dots that are off darken it a little */
        memcpy(pic, s_sk_bg, 128 * 128 * 2);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 32; x++)
                for (int j = 0; j < 3; j++)
                    for (int i = 0; i < 3; i++) {
                        uint16_t *q = &pic[(32 + y * 4 + j) * 128 + x * 4 + i];
                        *q = (rows[y] >> x) & 1 ? INK : mix565(INK, *q, 3, 64);
                    }
    } else {
        for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 32; x++)
                fill(pic, x * 4, 32 + y * 4, 3, 3, (rows[y] >> x) & 1 ? INK : GHOST);
    }
    if (s_ci->kind == CLS_YAS) { s_lamps = icons; return true; }   /* (no LCD icons; the buttons are drawn by main.c) */
    const uint16_t (*art)[16] = cls_icon_art();
    for (int k = 0; k < 8; k++) {
        int ox = (k & 3) * 32 + 8, oy = k < 4 ? 8 : 104;
        const bool on = (icons >> k) & 1;
        if (s_keyed) { fill(pic, ox, oy, 16, 16, on ? CLS_KEY_ION : CLS_KEY_IOFF); continue; }   /* the caller draws the icon */
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                if (art[k][y] & (0x8000 >> x)) {
                    uint16_t *q = &pic[(oy + y) * 128 + ox + x];
                    *q = on ? INK : s_keyed ? CLS_KEY_GH : s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
                }
    }
    return true;
}

/* ---- Saves: "TNC1", version, ROM CRC-32, state size, the core's state, CRC-32 of the state. Written to a .tmp
 * file first, then renamed, so a power cut never leaves half a save. */
typedef struct { uint32_t magic, version, rom_crc, size; } ClsHdr;
#define CLS_MAGIC 0x31434E54u   /* "TNC1" */
bool cls_snapshot(void)
{
    if (s_g) { if (!s_gsnap) return false; mini_save(s_gsnap); return true; }
    if (s_v3) { if (!s_vsnap) return false; v3_state_save(s_vsnap); return true; }
    if (s_t7) {
        if (fl_busy()) return false;               /* (Friends: not in the middle of a link; it saves itself after) */
        return t7_snap_now();
    }
    if (!s_c || !s_snap || s_c->s.illegal) return false;
    *s_snap = s_c->s;
    return true;
}
static bool t7_snap_now(void)
{
    if (!s_tsnap) return false;
    t7_eeprom_flush();
    if (t7_serialize_state(s_tsnap, s_tcore) != s_tcore) return false;
    tn_t7_ee_export(s_tsnap + s_tcore);
    return true;
}
uint32_t cls_snapshot_crc(void) { return s_t7 && s_tsnap ? cls_crc32(s_tsnap, T7_SAVE_SIZE) : 0; }
bool cls_friends_link(void) { return s_t7 && fl_on(); }
void cls_friends_unlimited(bool on) { s_fl_unlimited = on; if (s_t7) fl_set_unlimited(on); }   /* (emulator task) */
bool cls_write_snapshot(const char *path)
{
    if (!s_ci) return false;
    const bool g = gpl(s_ci), v = s_ci->kind == CLS_V3, t = s_ci->kind == CLS_T7;
    const void *data = t ? (const void *)s_tsnap : v ? (const void *)s_vsnap : g ? (const void *)s_gsnap : (const void *)s_snap;
    const uint32_t size = t ? T7_SAVE_SIZE : v ? v3_state_size() : g ? mini_state_size() : (uint32_t)sizeof(ep_state);
    if (!data) return false;
    char tmp[200];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    ClsHdr h = { CLS_MAGIC, 1, s_ci->crc, size };
    uint32_t crc = cls_crc32(data, size);
    bool ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(data, size, 1, f) == 1 && fwrite(&crc, 4, 1, f) == 1;
    if (fclose(f) != 0) ok = false;
    if (!ok) { remove(tmp); return false; }
    remove(path);
    return rename(tmp, path) == 0;
}
static bool gpl_load(const char *path)
{
    if (!s_gsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    const uint32_t size = mini_state_size();
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == size && fread(s_gsnap, size, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_gsnap, size);
    fclose(f);
    if (!ok || !mini_load(s_gsnap, size)) return false;   /* (mini_load checks the state itself too) */
    mini_keys(0);
    cls_rebase();
    return true;
}
static bool v3_load(const char *path)
{
    if (!s_vsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    const uint32_t size = v3_state_size();
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == size && fread(s_vsnap, size, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_vsnap, size);
    fclose(f);
    if (!ok || !v3_state_load(s_vsnap, size)) return false;
    s_gkeys = 0; v3_set_keys(0);
    cls_rebase();
    return true;
}
static bool t7_load(const char *path)
{
    if (!s_tsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    const uint32_t size = T7_SAVE_SIZE;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == size && fread(s_tsnap, size, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_tsnap, size);
    fclose(f);
    if (!ok) return false;
    /* the EEPROM goes in before the core starts (it reads it at start), then the state */
    if (!t7_start(s_tsnap + s_tcore) || !t7_deserialize_state(s_tsnap, s_tcore)) {
        t7_start(NULL);                                   /* (back to a fresh toy rather than a half-loaded one) */
        cls_rebase();
        return false;
    }
    s_gkeys = 0; t7_set_buttons(0);
    cls_rebase();
    return true;
}
bool cls_load(const char *path)
{
    if (s_t7) return t7_load(path);
    if (s_v3) return v3_load(path);
    if (s_g) return gpl_load(path);
    if (!s_c || !s_snap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == sizeof(ep_state) && fread(s_snap, sizeof *s_snap, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_snap, sizeof *s_snap) && s_snap->pc < 0x2000 && !s_snap->illegal;
    fclose(f);
    if (!ok) return false;
    s_c->s = *s_snap;
    ep_keys(s_c, 0);
    cls_rebase();
    return true;
}
