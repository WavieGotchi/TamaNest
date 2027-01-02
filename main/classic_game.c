/* TamaNest classic devices: glue for the E0C6200 core (see classic_game.h).
 * The core (classic/epson6200.h) is Rurounik's native C E0C6200, written after azya52's BrickEmuPy hardware
 * model (CC0); TamaNest only drives it: time, buttons, buzzer, the LCD picture and saves. */
#include "classic_game.h"
#include "classic/epson6200.h"
#include "classic/classic_dm_link.h"   /* (Digimon battles: a second copy of the core, Rurounik) */
#include "classic/classic_eztools.h"   /* (classic EZTOOLS: Rurounik R45, exact dumps only) */
#include "classic/classic_ez_splb.h"
static void ez_forget(void);
#include "classic/mini191x.h"
#include "classic/v3/v3cpu.h"
#include "classic/v3/v3lcd.inc"
#include "classic/ura/uracpu.h"
#include "classic/ura/uralcd.inc"
#include "classic/devil/devil_bridge.h"
#include "classic/t7/tn_6502_api.h"
#include "classic/t7/tn_t7_port.h"
#include "classic/friends_link.h"   /* (Friends: the local link, after Rurounik's Friends V8) */
#include "classic/dpower/dpower_port.h"   /* (D-Power: Rurounik's core, C++) */
#include "classic/pikachu_m37520.h"       /* (Pocket Pikachu: Rurounik's M37520 core) */
#include "classic/dpower/dpower_input.h"
#include "classic/pokemini/pmmini_core.h"   /* (Pokemon mini: PokeMini by JustBurn through Rurounik's wrapper) */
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
/* age (2026-12-15): the pet's age as two decimal RAM nibbles, found on the Mac with tools/classic/gpl/agesrch.c (each
 * nibble changed in turn, then the toy's age screen opened). Angel: only the ones digit was found. */
static const ClsInfo KNOWN[] = {
    { "P1",             "1997", 0x5c864cb1u, 12288, 1600000, CLS_TAMA_ALT, false, 168, 200, 232, CLS_CLK_24, CLS_ICO_TAMA, 0 , CLS_AGE(0x054, 0x055) },
    { "P1 JAPAN",       "1996", 0x15647a14u, 12288, 1600000, CLS_TAMA_ALT, false, 236, 184, 204, CLS_CLK_24, CLS_ICO_TAMA, 0 , CLS_AGE(0x054, 0x055) },
    { "P2",             "1997", 0x9f97539eu, 12288, 1600000, CLS_TAMA_ALT, false, 176, 220, 188, CLS_CLK_24, CLS_ICO_TAMA, 0 , CLS_AGE(0x054, 0x055) },
    { "ANGEL",          "1997", 0x87bcb59fu, 16384, 1060000, CLS_TAMA_ALT, true,  214, 200, 236, CLS_CLK_24, CLS_ICO_TAMA2, CLS_MOT_CASE , CLS_AGE(0x05c, CLS_AGE_NOTENS) },
    { "MORINO",         "1998", 0x647ea772u, 16384, 1060000, CLS_TAMA_ALT, true,  190, 214, 160, CLS_CLK_24, CLS_ICO_MORINO, CLS_MOT_CASE, 0 },
    { "UMINO",          "1998", 0xbaae4199u, 16384, 1060000, CLS_TAMA,     true,  160, 206, 220, CLS_CLK_UMI, CLS_ICO_TAMA2, CLS_MOT_CASE , CLS_AGE(0x079, 0x07a) },
    { "GENJINTCHI",     "1997", 0xbbf6b4feu, 16384, 1060000, CLS_TAMA,     true,  222, 196, 160, CLS_CLK_12, CLS_ICO_TAMA2, 0 , CLS_AGE(0x05e, 0x05f) },
    { "MOTHRA",         "1997", 0x85e4bee9u, 16384, 1060000, CLS_TAMA,     false, 232, 210, 150, CLS_CLK_12, CLS_ICO_TAMA2, 0 , CLS_AGE(0x05e, 0x05f) },
    { "DIGIMON V1",     "1997", 0xbd56e590u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 , CLS_AGE(0x05e, 0x05f) },
    { "DIGIMON V1 JP",  "1997", 0x08ffac1bu, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 , CLS_AGE(0x05e, 0x05f) },
    { "DIGIMON V2",     "1997", 0x19a9e54eu, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 , CLS_AGE(0x05e, 0x05f) },
    { "DIGIMON V3",     "1998", 0x3000cf30u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 , CLS_AGE(0x05e, 0x05f) },
    { "DIGIMON V4",     "1998", 0x27df4fd6u, 16384, 1060000, CLS_DIGI,     false, 186, 190, 196, CLS_CLK_12, CLS_ICO_DIGI, 0 , CLS_AGE(0x05e, 0x05f) },
    /* Tamaotch (1998, themed on actress Tamao Nakamura): its 4th menu item is a shake activity, read from a
     * vibration switch on K03 (CLS_MOT_OTCH) */
    { "TAMAOTCH",       "1998", 0xa491fb55u, 16384, 1060000, CLS_TAMA,     false, 240, 196, 178, CLS_CLK_OTCH, CLS_ICO_OTCH, CLS_MOT_OTCH, 0 },
    /* Yasashii (1998, "kind" Tamagotchi): six buttons with lamps that light when the pet wants something, plus
     * Select / Cancel; no LCD icons (CLS_YAS) */
    { "YASASHII",       "1998", 0x0549477au, 16384, 1060000, CLS_YAS,      false, 236, 206, 110, CLS_CLK_12, CLS_ICO_TAMA, 0, 0 },
    /* (2026-12-07) GPL191X toys: Rurounik's mini191x.c core (after BrickEmuPy's GPL191X model, CC0); osc3 = the
     * oscillator. No icons, clocks not mapped yet. */
    { "MINI 2017",      "2017", 0x00200c10u, 262144, 1500000, CLS_MINI,     false, 240, 190, 210, CLS_CLK_MINI, CLS_ICO_TAMA, 0, 0 },
    { "D-TECTOR",       "2002", 0x09ff669fu, 262144, 2400000, CLS_DTECT,    false, 150, 170, 200, CLS_CLK_NONE, CLS_ICO_TAMA, CLS_MOT_DTECT, 0 },
    /* Connection v3 (US/EU dump): Paramix Studio's V3 core */
    { "CONNECTION V3",  "2005", 0x301f0e87u, 524288, 4000000, CLS_V3,       false, 120, 200, 230, CLS_CLK_V3,   CLS_ICO_TAMA, 0, 0 },
    /* Santaclautchi R53 (2026-12-15, Rurounik's 128 KB program for the P1-type chip, his TNX128 bank extension in
     * epson6200.h); P1-style LCD (alt); icon order not checked yet */
    { "SANTACLAUTCHI",  "1998", 0xa51f576au, 131072, 1060000, CLS_TAMA_ALT, false, 214, 92, 92, CLS_CLK_SANTA, CLS_ICO_SANTA, 0, 0 },
    /* Devilgotchi R55 (2026-12-15): Rurounik's TNX9 program (Devilgotchi.tnx) for his own small 4-bit runtime */
    { "DEVILGOTCHI",    "1998",   0x5668e974u, 1050272, 1048576, CLS_DEVIL,    false, 236, 186, 196, CLS_CLK_DEVIL, CLS_ICO_TAMA2, 0, 0 },
    /* Uratama (Ura Jinsei Enjoi! Tamagotchi Plus, 2006) v16.0 (2026-12-15, Rurounik's R19/R20): V3-type hardware with a 2 KB EEPROM */
    { "URATAMA",        "2006", 0xce2dbaf4u, 524288, 4000000, CLS_URA,      false, 150, 196, 226, CLS_CLK_URA,  CLS_ICO_TAMA, 0, 0 },
    /* Tamagotchi Friends (768 KB) and Tama-Go (640 KB): Paramix Studio's T7 core */
    { "FRIENDS",        "2014", 0xe9b7ab38u, 786432, 3030300, CLS_T7,       false, 246, 186, 210, CLS_CLK_T7,   CLS_ICO_TAMA, 0, 0 },
    { "TAMA-GO",        "2016", 0x57401bedu, 655360, 3030300, CLS_T7,       false, 150, 214, 236, CLS_CLK_T7,   CLS_ICO_TAMA, 0, 0 },
    /* (2026-12-13) Digimon D-Power EU 1.01: Rurounik's D-Power core; steps, a touch button and card slashes */
    { "D-POWER",        "2002", 0x44ac8f7cu, 98304,  2200000, CLS_DPOW,     false, 236, 170, 120, CLS_CLK_NONE, CLS_ICO_TAMA, CLS_MOT_DPOW, 0 },
    /* (2026-12-13) Pokemon Breeder mini (2001), the English translation Rurounik's port was made for: PokeMini */
    { "POKEMON BREEDER", "2001", 0xc0460385u, 524288, 4000000, CLS_PMINI,   false, 150, 190, 230, CLS_CLK_NONE, CLS_ICO_TAMA, 0, 0 },
    /* (2026-12-22) Pocket Pikachu (1998, beta): Rurounik's M37520 core; a pedometer (steps from the motion sensor) */
    { "POCKET PIKACHU", "1998", PP_ROM_CRC, PP_ROM_SIZE, PP_HZ, CLS_PIKA, false, 246, 214, 96, CLS_CLK_NONE, CLS_ICO_TAMA, CLS_MOT_STEP, 0 },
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
    return size == 32768;                         /* (32 KB Digimon MODs, cls_identify_mod) */
}
/* MODs (2026-12-13, Rurounik's R04): patched ROMs, e.g. the English Tamagotchi patches (same size and even the same
 * CRC-32 as the original dump, only text/pictures changed) and Digimon English patches (16 KB, or 32 KB using his
 * bank extension in epson6200.h). A copy of the original's table entry with this file's CRC and " MOD" in the name.
 * Exact dumps are told from patched copies by a second fingerprint (FNV-1a) of each original. */
static const struct { uint32_t crc, fnv; } STOCK[] = {
    { 0x5c864cb1u, 0xef932fa1u }, { 0x15647a14u, 0x1a03e02au }, { 0x9f97539eu, 0xf0a58e57u },   /* P1, P1 Japan, P2 */
    { 0x87bcb59fu, 0xd1bf093bu }, { 0x647ea772u, 0x4e0b9922u }, { 0xbaae4199u, 0x0809b7fau },   /* Angel, Morino, Umino */
    { 0xbbf6b4feu, 0x02e0c792u }, { 0x85e4bee9u, 0x9ebaaaf8u },                                 /* Genjintchi, Mothra */
    { 0xbd56e590u, 0x45f56100u }, { 0x08ffac1bu, 0x58200e73u }, { 0x19a9e54eu, 0x55df2a89u },   /* Digimon V1, V1 JP, V2 */
    { 0x3000cf30u, 0xd32d442cu }, { 0x27df4fd6u, 0xbcd50a10u },                                 /* Digimon V3, V4 */
    { 0xa491fb55u, 0x5e1091e3u }, { 0x0549477au, 0xdfea1952u },                                 /* Tamaotch, Yasashii */
    { 0x00200c10u, 0x718f8e43u }, { 0x09ff669fu, 0xe62f0b58u }, { 0x301f0e87u, 0x01e1cfb3u },   /* Mini 2017, D-Tector, V3 */
    { 0xe9b7ab38u, 0x09a215b9u }, { 0x57401bedu, 0x76c1f15bu },                                 /* Friends, Tama-Go */
    { 0x44ac8f7cu, 0xe1caaba3u },                                                               /* D-Power EU 1.01 */
    { 0xce2dbaf4u, 0xa48aa6ceu },   /* Uratama (Japanese dump; the English patch keeps the same CRC-32) - 2026-12-22 */
};
#define NMOD 32
static ClsInfo s_mod[NMOD]; static char s_mod_name[NMOD][20]; static int s_nmod;
void cls_mod_reset(void) { s_nmod = 0; }
uint32_t cls_fnv_add(uint32_t h, const void *p, uint32_t n)   /* (start with 0x811c9dc5) */
{
    const uint8_t *b = p;
    while (n--) { h ^= *b++; h *= 0x01000193u; }
    return h;
}
static const ClsInfo *mod_copy(const ClsInfo *b, uint32_t crc, uint32_t size, const char *name)
{
    if (s_nmod >= NMOD) return NULL;
    ClsInfo *m = &s_mod[s_nmod];
    *m = *b; m->crc = crc; m->size = size;
    snprintf(s_mod_name[s_nmod], sizeof s_mod_name[0], "%s", name);
    m->name = s_mod_name[s_nmod++];
    return m;
}
static const char *mod_tag(const char *file)   /* "EN" for an English patch named so (..._EN.bin, ...english...) */
{
    char low[96]; size_t n = 0;
    for (; file[n] && n < sizeof low - 1; n++) low[n] = (char)((file[n] >= 'A' && file[n] <= 'Z') ? file[n] + 32 : file[n]);
    low[n] = 0;
    char *dot = strrchr(low, '.'); if (dot) *dot = 0;
    n = strlen(low);
    if (strstr(low, "english") || (n >= 3 && (low[n - 3] == '_' || low[n - 3] == '-' || low[n - 3] == ' ') && low[n - 2] == 'e' && low[n - 1] == 'n'))
        return "EN";
    for (size_t i = 0; i + 2 <= n; i++)            /* (2026-12-31: "..._JP_to_EN_Slots") an "en" word anywhere */
        if (low[i] == 'e' && low[i + 1] == 'n' && (!i || strchr("_- .", low[i - 1])) && (!low[i + 2] || strchr("_- .", low[i + 2])))
            return "EN";
    return "MOD";
}
#include "classic/cls_blocks.h"
/* (2026-12-22) Which original a patched 12/16 KB copy comes from, by content: translations made for TamaNest earlier kept
 * the original's CRC-32, newer ones do not. A copy keeps 67-95% of the original's 256-byte blocks, another toy shares
 * at most ~3% (P1 / P1 Japan ~66%: same hardware). Needs 25% and a clear lead over the next best. */
int cls_like_known(const uint8_t *rom, uint32_t size)
{
    if (size != 12288 && size != 16384) return -1;
    const unsigned n = size / 256;
    uint32_t h[64];
    for (unsigned i = 0; i < n; i++) h[i] = cls_fnv_add(0x811c9dc5u, rom + i * 256, 256);
    /* (2026-12-31, Gunther's P1 patcher: "JP to EN Slots" kept 62% of the P1 and 52% of the P1 Japan - no 15-point lead)
     * P1 and P1 Japan are one game on the same hardware: the lead only has to be over another toy */
    #define CLS_TWIN(c) ((c) == 0x5c864cb1u || (c) == 0x15647a14u)
    int sc[sizeof CLS_BLOCKS / sizeof CLS_BLOCKS[0]];
    int best = -1, bs = 0, next = 0;
    for (size_t k = 0; k < sizeof CLS_BLOCKS / sizeof CLS_BLOCKS[0]; k++) {
        sc[k] = -1;
        if (CLS_BLOCKS[k].n != n) continue;
        int m = 0;
        for (unsigned i = 0; i < n; i++) m += CLS_BLOCKS[k].h[i] == h[i];
        sc[k] = m * 100 / (int)n;
        if (sc[k] > bs) { bs = sc[k]; best = (int)k; }
    }
    for (size_t k = 0; best >= 0 && k < sizeof CLS_BLOCKS / sizeof CLS_BLOCKS[0]; k++)
        if ((int)k != best && sc[k] > next && !(CLS_TWIN(CLS_BLOCKS[k].crc) && CLS_TWIN(CLS_BLOCKS[best].crc))) next = sc[k];
    if (best < 0 || bs < 25 || bs - next < 15) return -1;
    for (int i = 0; i < NKNOWN; i++) if (KNOWN[i].crc == CLS_BLOCKS[best].crc && KNOWN[i].size == size) return i;
    return -1;
}
const ClsInfo *cls_identify_file(const char *file, uint32_t crc, uint32_t fnv, uint32_t size, int like)
{
    const ClsInfo *ci = cls_identify(crc, size);
    if (ci) {
        for (size_t i = 0; i < sizeof STOCK / sizeof STOCK[0]; i++)
            if (STOCK[i].crc == crc && STOCK[i].fnv != fnv) {
                char nm[24]; snprintf(nm, sizeof nm, "%s %s", ci->name, mod_tag(file));
                return mod_copy(ci, crc, size, nm);
            }
        return ci;
    }
    if (like >= 0 && like < NKNOWN && KNOWN[like].size == size) {   /* a patched copy with its own CRC */
        char nm[24]; snprintf(nm, sizeof nm, "%s %s", KNOWN[like].name, mod_tag(file));
        return mod_copy(&KNOWN[like], crc, size, nm);
    }
    /* Homebrew (2026-12-13, a player's request): any other 12 KB file = an E0C6S46 program for the P1 / P2 hardware
     * (Santaclautchi etc.). It runs with the P1's settings; its name comes from the file name. No clock following
     * (its RAM layout is its own: CLS_CLK_NONE) and no year (listed last). */
    if (size == 12288) {
        const char *base = strrchr(file, '/'); base = base ? base + 1 : file;
        char nm[20]; size_t k = 0;
        for (size_t i = 0; base[i] && base[i] != '.' && k < sizeof nm - 1; i++) {
            char c = base[i];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            else if (c == '_' || c == '-') c = ' ';
            else if ((unsigned char)c < 32 || (unsigned char)c > 126) c = '?';
            nm[k++] = c;
        }
        nm[k] = 0;
        if (!k) snprintf(nm, sizeof nm, "HOMEBREW");
        const ClsInfo *m = mod_copy(&KNOWN[0], crc, size, nm);
        if (m) { ClsInfo *w = (ClsInfo *)m; w->year = ""; w->clk = CLS_CLK_NONE; w->r = 200; w->g = 214; w->b = 236; }
        return m;
    }
    /* a Digimon patch with another CRC: by file name ("digimon" ... "v1".."v4") */
    if (size != 16384 && size != 32768) return NULL;
    char low[96]; size_t n = 0;
    for (; file[n] && n < sizeof low - 1; n++) low[n] = (char)((file[n] >= 'A' && file[n] <= 'Z') ? file[n] + 32 : file[n]);
    low[n] = 0;
    const char *d = strstr(low, "digimon");
    if (!d) return NULL;
    int ver = -1;
    for (const char *q = d + 7; *q && q[1]; q++) if (*q == 'v' && q[1] >= '1' && q[1] <= '4') { ver = q[1] - '1'; break; }
    if (ver < 0) return NULL;
    static const uint32_t base_crc[4] = { 0xbd56e590u, 0x19a9e54eu, 0x3000cf30u, 0x27df4fd6u };
    const ClsInfo *b = NULL;
    for (int i = 0; i < NKNOWN; i++) if (KNOWN[i].crc == base_crc[ver]) b = &KNOWN[i];
    if (!b) return NULL;
    char nm[24]; snprintf(nm, sizeof nm, "DIGIMON V%d %s", ver + 1, mod_tag(file));
    return mod_copy(b, crc, size, nm);
}
bool cls_is_mod(const ClsInfo *ci) { return ci >= s_mod && ci < s_mod + NMOD; }
static bool cls_is_homebrew(const ClsInfo *ci) { return cls_is_mod(ci) && ci->size == 12288 && !ci->year[0]; }
int cls_dm_version(const ClsInfo *ci)          /* Digimon V1..V4 -> 0..3, else -1 */
{
    if (!ci || ci->kind != CLS_DIGI || strncmp(ci->name, "DIGIMON V", 9) || ci->name[9] < '1' || ci->name[9] > '4') return -1;
    return ci->name[9] - '1';
}
const ClsInfo *cls_identify(uint32_t crc, uint32_t size)
{
    for (int i = 0; i < NKNOWN; i++) if (KNOWN[i].crc == crc && KNOWN[i].size == size) return &KNOWN[i];
    return NULL;
}

static ep_cpu *s_c;                 /* internal RAM: touched by every instruction */
/* (2027-01-02, player report "Umino polar bear never attacks") The core reads every K0 input active-low (pressed = 0). Umino's
 * tap sensor is the other way round: its code (ROM 0x0AB4: LD X,0x40; LD A,MX; AND A,8; JP Z; ... ADD MX,1) counts a tap while
 * K03 reads 1, so at rest it saw a tap all the time and the bear always left. For a ROM with that code TamaNest flips K03 on its
 * way in (found by content: English patches too). Angel and Morino read K03 like a button. */
static bool s_k03_hi;
static bool k03_active_high(const uint8_t *rom, uint32_t size)
{
    for (uint32_t i = 0; i + 8 <= size && i + 8 <= 0x4000u * 2u; i += 2) {
        unsigned w0 = ((rom[i] << 8) | rom[i + 1]) & 0xfff, w1 = ((rom[i + 2] << 8) | rom[i + 3]) & 0xfff;
        unsigned w2 = ((rom[i + 4] << 8) | rom[i + 5]) & 0xfff, w3 = ((rom[i + 6] << 8) | rom[i + 7]) & 0xfff;
        if (w0 == 0xb40 && (w1 & 0xff0) == 0xec0 && w2 == 0xc88 && (w3 & 0xf00) == 0x600) return true;
    }
    return false;
}
static inline void ep_keys_tn(ep_cpu *c, unsigned down) { ep_keys(c, s_k03_hi && c == s_c ? (down ^ 8u) : down); }
static cl_dm_link *s_dm;            /* Digimon battles (see cls_dm_make): internal RAM if it fits */
static ep_state *s_snap;            /* PSRAM: copy for saving while the game runs */
static const ClsInfo *s_ci;
static const uint8_t *s_rom;
static uint64_t s_base, s_us;       /* ticks at the start, game microseconds run since */
static unsigned s_hz;
static uint32_t s_rows[16]; static uint8_t s_icons; static bool s_force = true;
static uint16_t *s_sk_bg;                       /* PSRAM: the player's screen picture (NULL = plain) */
static uint16_t s_sk_icons[8][16]; static bool s_sk_has_icons, s_keyed;
static uint32_t s_sk_icons20[10][20]; static bool s_sk_has_icons20;   /* (2026-12-15) V3/Uratama skin icons, 20x20 (bit 0x80000 = left) */
/* Devilgotchi (CLS_DEVIL): Rurounik's session keeps its state; s_dvsnap = its checkpoint for saving */
static devil_session *s_dv;
static uint8_t *s_dvsnap;
static uint64_t s_dvbase;                       /* devil cycles at the last rebase */
static bool s_dvexit;
static const uint8_t DEVIL_SHA[32] = DEVIL_SHA_INIT;   /* (the file was matched by size + CRC-32; the runtime checks it again) */
/* D-Power (CLS_DPOW): the core keeps its state itself (dpower_port.cpp); s_dp = open, s_dsnap = its save copy */
static bool s_dp;
static uint8_t *s_dsnap;
/* Pocket Pikachu (CLS_PIKA): s_pk = the core (state inside), s_pksnap = its save copy */
static pp_core *s_pk;
static pp_state *s_pksnap;
static uint8_t s_pkpix[36 * 30], s_pkdig[8]; static uint16_t s_pk_keys;   /* (keys | step << 8) */
static uint64_t s_pk_step_end, s_pk_step_next;    /* (master cycles x 512, like the core's clock) */
static uint8_t s_dpix[512];
static void dp_reset_inputs(void);
/* Pokemon mini (CLS_PMINI): PokeMini keeps its state itself; s_pm = open, s_pm_bad = it stopped (bad timing / opcode),
 * s_pmsnap = its save copy, s_pmfr = the last frame shown (darkness 0..255 per pixel), s_pmwk = the frame being made */
static bool s_pm, s_pm_bad, s_pm_new;
static uint8_t *s_pmsnap, *s_pmfr, *s_pmwk;
static const uint8_t *s_pm_bios;
static uint64_t s_pm_frames;
static uint8_t s_pm_touch, s_pm_keys;
static uint8_t s_pk_user, s_pk_lat; static uint32_t s_pk_lat_r[8];   /* (Pocket Pikachu: presses held until read) */
static int s_pm_n = 96;
/* GPL191X toys (CLS_MINI, CLS_DTECT): the core keeps its state itself (mini191x.c, ~1 KB); s_g = one is open */
static bool s_g;
static uint8_t *s_gsnap;                        /* PSRAM: copy for saving */
static uint8_t s_gkeys;
static bool gpl(const ClsInfo *ci) { return ci && (ci->kind == CLS_MINI || ci->kind == CLS_DTECT); }
/* Connection v3 (CLS_V3): the core keeps its state itself (v3cpu.c, ~3 KB incl. its 1 KB EEPROM) */
static bool s_v3;
static uint8_t *s_vsnap;                        /* PSRAM: copy for saving */
/* (2026-12-15) the same paths run Uratama (CLS_URA) through Rurounik's Uratama core: one table of the core's calls */
typedef struct {
    void (*init)(const uint8_t *, uint32_t); void (*reset)(void); uint64_t (*run)(uint64_t); void (*set_keys)(uint32_t);
    const uint8_t *(*vram)(int *); uint32_t (*tone_hz)(void); uint32_t (*state_size)(void);
    void (*state_save)(uint8_t *); int (*state_load)(const uint8_t *, uint32_t); uint8_t *(*ram)(void);
} V3Core;
static const V3Core V3C = { v3_init, v3_reset, v3_run, v3_set_keys, v3_vram, v3_tone_hz, v3_state_size, v3_state_save, v3_state_load, v3_ram };
static const V3Core URAC = { vintage_ura_init, vintage_ura_reset, vintage_ura_run, vintage_ura_set_keys, vintage_ura_present_vram,
                             vintage_ura_tone_hz, vintage_ura_state_size, vintage_ura_state_save, vintage_ura_state_load, vintage_ura_ram };
static const V3Core *s_vc = &V3C;
static bool v3kind(const ClsInfo *ci) { return ci && (ci->kind == CLS_V3 || ci->kind == CLS_URA); }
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
    if (v3kind(ci)) {
        s_vc = ci->kind == CLS_URA ? &URAC : &V3C;
        s_vsnap = CLS_ALLOC_BIG(s_vc->state_size());
        if (!s_vsnap) return false;
        s_ci = ci; s_rom = rom; s_v3 = true;
        s_vc->init(rom, ci->size);                 /* (a fresh EEPROM; a save brings its own) */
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
    if (ci->kind == CLS_PMINI) {
        s_pmsnap = CLS_ALLOC_BIG(PMM_STATE_SIZE); s_pmfr = CLS_ALLOC_BIG(PMM_PIXELS); s_pmwk = CLS_ALLOC_BIG(PMM_PIXELS);
        if (!s_pmsnap || !s_pmfr || !s_pmwk) { cls_close(); return false; }
        s_ci = ci; s_rom = rom;
        if (!pmm_core_start((uint8_t *)rom, s_pm_bios)) { cls_close(); return false; }   /* (it uses the ROM in place) */
        { void pm_wake_reset(void); pm_wake_reset(); }
        s_pm = true; s_pm_bad = false;
        pmm_audio_enable(true);
        cls_rebase();
        return true;
    }
    if (ci->kind == CLS_DEVIL) {
        s_dvsnap = CLS_ALLOC_BIG(DEVIL_SAVE_BYTES);
        if (!s_dvsnap) return false;
        s_ci = ci; s_rom = rom;
        s_dv = devil_open(rom, ci->size, DEVIL_SHA);
        if (!s_dv) { cls_close(); return false; }
        devil_set_speed(s_dv, false);            /* (Rurounik's default for a new life: the physical toy's 500 ms cadence) */
        s_dvexit = false;
        cls_rebase();
        return true;
    }
    if (ci->kind == CLS_PIKA) {
        s_pk = CLS_ALLOC_FAST(sizeof *s_pk);
        s_pksnap = CLS_ALLOC_BIG(sizeof *s_pksnap);
        if (!s_pk || !s_pksnap) { cls_close(); return false; }
        s_ci = ci; s_rom = rom;
        cls_reset();
        return true;
    }
    if (ci->kind == CLS_DPOW) {
        s_dsnap = CLS_ALLOC_BIG(dp_state_size());
        if (!s_dsnap) return false;
        s_ci = ci; s_rom = rom;
        if (!dp_init(rom, ci->size)) { cls_close(); return false; }
        s_dp = true;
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
    s_k03_hi = k03_active_high(rom, ci->size);
    cls_reset();
    return true;
}
static uint16_t *s_pad_art; static uint8_t *s_pad_a;   /* PSRAM: the player's buttons.png (12 cells of 64x64) */
void cls_close(void)
{
    ez_forget();
    CLS_FREE(s_sk_bg); s_sk_bg = NULL; s_sk_has_icons = false; s_sk_has_icons20 = false; s_keyed = false;
    CLS_FREE(s_pad_art); s_pad_art = NULL; CLS_FREE(s_pad_a); s_pad_a = NULL;
    CLS_FREE(s_dm); s_dm = NULL;
    CLS_FREE(s_c); s_c = NULL; s_k03_hi = false;
    CLS_FREE(s_snap); s_snap = NULL;
    CLS_FREE(s_gsnap); s_gsnap = NULL; s_g = false;
    if (s_dp) dp_release();
    CLS_FREE(s_dsnap); s_dsnap = NULL; s_dp = false;
    CLS_FREE(s_pk); s_pk = NULL; CLS_FREE(s_pksnap); s_pksnap = NULL;
    if (s_dv) devil_close(s_dv);
    s_dv = NULL; CLS_FREE(s_dvsnap); s_dvsnap = NULL;
    if (s_pm) pmm_core_stop();
    CLS_FREE(s_pmsnap); CLS_FREE(s_pmfr); CLS_FREE(s_pmwk); s_pmsnap = s_pmfr = s_pmwk = NULL; s_pm = false;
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
#ifdef CLS_HOST
static uint32_t cls_rng(void) { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
#else
#include "esp_random.h"
static uint32_t cls_rng(void) { return esp_random(); }
#endif
static volatile int s_dm_ev, s_dm_opp;     /* last event for main.c's log: 1 started, 2 finished, 3 stopped */
unsigned cls_dm_state_size(void) { return sizeof(ep_state); }
bool cls_dm_make(const uint8_t *rom, uint32_t size, unsigned species, void *out_state, volatile bool *stop)
{
    ep_state *out = out_state;
    /* Rurounik's dm_matrix.c fixture: power on, set the clock (B, A+C, A, B, C), let the egg hatch and grow (420 s),
     * make it a Child of the given species with energy, then battle menu > connect (A x4, B) */
    ep_cpu *c = CLS_ALLOC_BIG(sizeof *c);
    if (!c) return false;
    ep_reset_profile(c, rom, size, EP_OSC3);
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
void cls_dm_set(const uint8_t *const roms[4], const uint32_t sizes[4], const void *opp8)
{
    const ep_state *opp = opp8;
    if (!s_c || !s_ci || s_ci->kind != CLS_DIGI) return;
    if (!s_dm) { s_dm = CLS_ALLOC_FAST(sizeof *s_dm); if (!s_dm) s_dm = CLS_ALLOC_BIG(sizeof *s_dm); }
    if (!s_dm) return;
    memset(s_dm, 0, sizeof *s_dm);
    for (int i = 0; i < 4; i++) {
        s_dm->roms[i] = (uint8_t *)roms[i]; s_dm->rom_sizes[i] = roms[i] ? sizes[i] : 0;
        if (roms[i]) { cl_dm_opponents[2 * i] = opp[2 * i]; cl_dm_opponents[2 * i + 1] = opp[2 * i + 1]; }
    }
    /* (R04) the player's version; MODs with the role-swap routine draw an opponent of another version with that
     * version's own sprite (dm_cross_sprite.h) */
    int v = cls_dm_version(s_ci);
    s_dm->player_version = (uint8_t)(v < 0 ? 0 : v);
    dm_sprite_configure(&s_dm->sprite, s_c, s_dm->player_version);
}
int cls_dm_status(void)                   /* 0 no battle possible, 1 waiting for a connection, 2 battling */
{
    if (!s_dm || !s_c) return 0;
    return s_dm->active || cl_dm_battling(&s_c->s) ? 2 : cl_dm_waiting(&s_c->s) ? 1 : 0;   /* (R04: the battle
                                                    * animation goes on after the link ends: keep the screen on) */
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
void dmtest_info(void) { if (s_dm) printf("  player V%u, sprite configured %d engaged %d draws %u failures %u, pc %04x ram4 %u ram11 %u\n", s_dm->player_version + 1, s_dm->sprite.configured, s_dm->sprite.engaged, (unsigned)s_dm->sprite.draws, (unsigned)s_dm->sprite.failures, s_c->s.pc, s_c->s.ram[4] & 15, s_c->s.ram[11] & 15); }
#endif
int cls_dm_event(int *opp) { int e = s_dm_ev; s_dm_ev = 0; if (opp) *opp = s_dm_opp; return e; }
static unsigned dv_hz(uint8_t midi) { return midi ? (unsigned)(440.0 * pow(2.0, ((double)midi - 69.0) / 12.0) + 0.5) : 0; }
static void cls_rebase(void)
{
    if (s_dv) s_dvbase = devil_cycles(s_dv);
    if (s_dm && s_dm->active) cl_dm_end(s_dm, s_c, false);
    s_dm_req = 0;
    s_base = s_g || s_v3 || s_t7 || s_dp || s_pm || s_dv || s_pk ? 0 : s_c->s.ticks; s_us = 0; s_tcyc = 0;
    s_pk_step_end = s_pk_step_next = 0; s_pk_keys = 0xFFFF; s_pm_touch = 0; s_pk_user = s_pk_lat = 0;
    s_hz = s_pk ? pp_tone(s_pk) : s_dv ? dv_hz(devil_pitch(s_dv)) : s_pm ? 0 : s_t7 ? t7_snd_tone_hz(NULL) : s_v3 ? s_vc->tone_hz() : s_g ? mini_tone() : s_dp ? dp_tone() : ep_hz(s_c);
    s_pm_frames = 0; s_pm_keys = 0xff;
    dp_reset_inputs();
    s_force = true; s_sh_left = 0; s_keys_prev = 0; s_ct_req = 0; s_ct_until = 0; s_gkeys = 0; cls_clock_follow_reset(); dt_reset_inputs();
}
/* Homebrew (2026-12-13): the chip starts with "all LCD dots off" (0xF71 bit 3) set; Bandai's programs clear it, but
 * homebrew made on TamaLIB-based emulators (which ignore it) may never do so (Santaclautchi: it draws, the screen stays
 * blank). So for homebrew the LCD starts on; a program that switches it off later is still obeyed. */
static void hb_lcd_on(void) { if (s_c && cls_is_homebrew(s_ci)) s_c->s.io[0x71] &= (uint8_t)~8; }
void cls_reset(void)
{
    ez_forget();
    if (s_pk) { pp_init(s_pk, s_rom); pp_input(s_pk, 0, false); cls_rebase(); return; }
    if (s_v3) { s_vc->reset(); cls_rebase(); return; }   /* (its EEPROM stays, like the real toy's) */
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
    if (s_dp) {
        s_dp = dp_init(s_rom, s_ci->size);
        if (s_dp) cls_rebase();
        return;
    }
    if (s_dv) {                                       /* a new game; the game's own settings (speed etc.) are kept */
        if (!devil_reset_game(&s_dv, s_rom, s_ci->size, DEVIL_SHA, "/sdcard/.no_devil_save")) return;
        s_dvexit = false;
        cls_rebase();
        return;
    }
    if (s_pm) {                                       /* the BIOS's soft reset: its clock, RAM and EEPROM stay */
        if (pmm_core_restart()) { s_pm_bad = false; pmm_audio_enable(true); }
        cls_rebase();
        return;
    }
    if (!s_c) return;
    ep_reset_profile(s_c, s_rom, s_ci->size, s_ci->osc3);
    hb_lcd_on();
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
    /* (2026-12-13, Rurounik's R04 "native chords") A+C and A+B reach the toy as real two-button presses (the games use
     * them, e.g. A+C for the sound); all three together are the 4th input instead: Tamaotch's shake (cls_run_us),
     * the "tap" toys' K03 */
    if (s_ci->motion == CLS_MOT_OTCH && k == 7) return 0;
    if (s_ci->tap && k == 7) return 8;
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
    if ((keys & 7) != s_gkeys) { s_gkeys = keys & 7; s_vc->set_keys(s_gkeys); }   /* bit 0 left (A), 1 middle, 2 right */
    while (us) {
        const uint32_t n = us > GPL_PIECE_US ? GPL_PIECE_US : us;
        s_us += n; us -= n;
        (void)s_vc->run((uint64_t)n * (V3_CLOCK / 1000000u * V3_TICKS));   /* (the core carries its own overrun on) */
        const unsigned hz = s_vc->tone_hz();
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
/* D-Power (2026-12-13, after Rurounik's Vintage Classics adapter): A B C = its left / down / right buttons, a touch on
 * the top of the screen = up (cls_dp_touch); steps (cls_dt_step) are a 50 ms pulse on its step input when the game
 * has the input set up; a card slash (cls_dp_card) is replayed with the swipe's own duration while the game reads
 * cards. Run in pieces of DP_PIECE_US for the buzzer; the input helpers count in quarter microseconds. */
#define DP_PIECE_US 500
static dp_input_state s_dpin;
static uint8_t s_dp_touch, s_dp_keys;
static volatile uint32_t s_dp_card, s_dp_card_ep;   /* a slash waiting (us) for card window s_dp_card_ep */
static volatile uint32_t s_dp_window, s_dp_serial;  /* the card window open now (0 = none); a number per window */
static volatile bool s_dp_reader;                    /* the game is in a card routine (no touch buttons then) */
static void dp_reset_inputs(void) { memset(&s_dpin, 0, sizeof s_dpin); s_dp_touch = 0; s_dp_keys = 0; s_dp_card = 0; s_dp_window = 0; s_dp_reader = false; }
void cls_dp_touch(uint8_t bits) { s_dp_touch = bits & (DP_LEFT | DP_DOWN | DP_RIGHT | DP_UP); }
void cls_dp_card(uint32_t us, uint32_t window) { s_dp_card_ep = window; s_dp_card = us; }
/* Devilgotchi: 1048576 cycles a second; its buzzer is given as a MIDI note at an exact cycle */
static void (*s_dvtone)(uint64_t ns, unsigned hz);
static void dv_tone_cb(uint64_t cycles, uint8_t midi, void *arg)
{
    (void)arg;
    const unsigned hz = dv_hz(midi);
    s_hz = hz;
    if (s_dvtone) s_dvtone((cycles - s_dvbase) * 1000000000ULL / 1048576u, hz);
}
static void dv_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    devil_buttons(s_dv, (uint8_t)(((keys & 1) << 2) | (keys & 2) | ((keys >> 2) & 1)));   /* (his A=4 B=2 C=1) */
    s_us += us;
    const uint64_t target = s_dvbase + s_us * 1048576ULL / 1000000ULL;
    s_dvtone = tone;
    while (devil_cycles(s_dv) < target && !devil_fault(s_dv)) {
        const uint64_t old = devil_cycles(s_dv);
        devil_run(s_dv, target, dv_tone_cb, NULL);
        if (devil_cycles(s_dv) == old) break;
    }
    s_dvtone = NULL;
    if (devil_take_exit(s_dv)) s_dvexit = true;
}
void cls_devil_menu(void) { if (s_dv) devil_menu_key(s_dv); }
bool cls_take_exit(void) { const bool e = s_dvexit; s_dvexit = false; return e; }
/* Devilgotchi EZTOOLS (Rurounik's devil_eztools.h): 1 = EZCARE, 2 = EZGROW (the next native evolution minute);
 * false when the game is not quietly in its room. Emulator task only. */
/* ---- classic EZTOOLS (2026-12-19): Rurounik's R45 profiles (classic_eztools.h: E0C6200 toys, classic_ez_splb.h:
 * Connection V3, Uratama, Tama-Go, Friends), exact dumps only (CRC + size), only from native safe states (home, no
 * menu, not asleep/sick). Called in the emulator task between steps. */
static const cl_ez_profile *s_ez_e;
static const cx_ez_profile *s_ez_x, *s_ez_t;
static uint8_t s_ez_morino; static uint64_t s_ez_morino_end;
extern uint8_t g_wram[0x600];                     /* (the T7 core's work RAM, t7_internal.h) */
static uint8_t ez_t7_rd(uint16_t a) { return a < 0x600 ? g_wram[a] : 0; }
static void ez_t7_wr(uint16_t a, uint8_t v) { if (a < 0x600) g_wram[a] = v; }
static const ClsInfo *s_ez_ci;
static void ez_forget(void) { s_ez_ci = NULL; s_ez_morino = 0; }
static void ez_bind(void)
{
    s_ez_e = NULL; s_ez_x = s_ez_t = NULL; s_ez_morino = 0;
    if (!s_ci || cls_is_homebrew(s_ci)) return;
    if (s_c && !s_dv) s_ez_e = cl_ez_find(s_ci->crc, s_ci->size);
    else if (s_v3) s_ez_x = cx_ez_find(s_ci->crc, s_ci->size);
    else if (s_t7) s_ez_t = cx_ez_t7_find(s_ci->crc, s_ci->size);
}
int cls_ez_tools(void)
{
    if (s_ez_ci != s_ci) { ez_bind(); s_ez_ci = s_ci; }
    if (s_ez_e) return s_ez_e->family == CL_EZ_SANTA ? CLS_EZ_CARE : s_ez_e->family == CL_EZ_TAMAOTCH ? CLS_EZ_CARE | CLS_EZ_GROW | CLS_EZ_HOURLY : CLS_EZ_CARE | CLS_EZ_GROW;
    if (s_ez_x || s_ez_t) return CLS_EZ_CARE | CLS_EZ_GROW | CLS_EZ_POINTS;
    return 0;
}
uint32_t cls_ez_points_max(void) { return s_ez_x ? s_ez_x->max_points : s_ez_t ? 99999u : 0; }
int cls_ez(unsigned cmd, uint32_t *value)
{
    uint32_t dummy = 0; if (!value) value = &dummy;
    if (s_ez_ci != s_ci) { ez_bind(); s_ez_ci = s_ci; }
    if (s_ez_e && s_c) {
        if (cmd != CLS_EZC_CARE && cmd != CLS_EZC_GROW) return 0;
        ep_keys_tn(s_c, 0);
        bool ok = cl_ez_apply(&s_c->s, s_ez_e, cmd == CLS_EZC_CARE ? CL_EZ_CARE : CL_EZ_GROW);
        if (ok && cmd == CLS_EZC_GROW && s_ez_e->family == CL_EZ_MORINO) {
            unsigned iv = s_c->s.ram[0x50];
            s_ez_morino = (s_c->s.ram[0x5d] == 2 && iv >= 1 && iv <= 4) ? (uint8_t)iv : 0;
            s_ez_morino_end = s_c->s.ticks + ep_profile_wall_ticks(600000000u, s_ci->osc3);
        }
        return ok;
    }
    unsigned c = cmd == CLS_EZC_CARE ? CX_EZ_CARE : cmd == CLS_EZC_GROW ? CX_EZ_GROW : cmd == CLS_EZC_READ ? CX_EZ_READ_POINTS : CX_EZ_WRITE_POINTS;
    if (s_ez_x && s_v3) {
        uint8_t *ram = s_ci->kind == CLS_URA ? vintage_ura_ram() : v3_ram();
        if (cx_ez_ura_wait(ram, s_ez_x)) return -1;          /* (Uratama: wait out its C-hold room animation) */
        return cx_ez_apply(ram, s_ez_x, c, value);
    }
    if (s_ez_t && s_t7) {
        if (fl_busy() || s_fig_next || s_fb_state) return 0;  /* (no tools during a Friends link, bump or figure change) */
        return cx_ez_t7_apply(ez_t7_rd, ez_t7_wr, s_ez_t, c, value);
    }
    return 0;
}
bool cls_devil_ez(unsigned cmd)
{
    if (!s_dv) return false;
    if (cmd != 3) return devil_eztools(s_dv, cmd);
    /* 3 = HALF CARE (developer builds, 2026-12-27: to see the half hearts): with the same checks as EZCARE (it runs
     * EZCARE first), hunger halves and the second meter drops 3 half hearts - from full: 2 hearts and 2.5 hearts */
    uint8_t *r = devil_ram(s_dv);
    if (!r) return false;
    const unsigned h = r[3] & 15, m = r[2] & 15;
    if (!devil_eztools(s_dv, 1)) return false;
    r[3] = (uint8_t)(h > 4 ? 2 : h / 2); r[2] = (uint8_t)(m > 8 ? 5 : m > 3 ? m - 3 : 0);
    return true;
}
bool cls_is_devil(void) { return s_dv != NULL; }
const uint8_t *cls_devil_ram(void) { return s_dv ? devil_ram(s_dv) : NULL; }
uint32_t cls_dp_card_window(void) { return s_dp ? s_dp_window : 0; }
bool cls_dp_reader(void) { return s_dp && s_dp_reader; }
static void dp_run_us_keys(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    while (us) {
        const uint64_t cyc = s_us * 4u;
        const bool start = s_dt_pend && dp_step_idle(&s_dpin) && dp_step_ready();
        if (start) s_dt_pend--;
        const unsigned phase = dp_card_phase();   /* (Rurounik: one numbered window per card wait; a slash counts only
                                                    * in the window it was made for) */
        if (phase != DP_CARD_WAIT) s_dp_window = 0;
        else if (!s_dp_window) { if (!++s_dp_serial) ++s_dp_serial; s_dp_window = s_dp_serial; }
        s_dp_reader = phase != DP_CARD_IDLE;
        uint32_t card = 0;
        if (s_dp_card) { if (s_dp_window && s_dp_card_ep == s_dp_window) card = s_dp_card; s_dp_card = 0; }
        uint8_t k = (uint8_t)((keys & 7) | (s_dp_reader ? 0 : s_dp_touch));   /* (no touch buttons in the reader) */
        k = (uint8_t)((k & 15u) | dp_card_tick(&s_dpin, cyc, phase, card, false));
        k = dp_input_tick(&s_dpin, cyc, k, false, start);
        if (k != s_dp_keys) { s_dp_keys = k; dp_keys(k); }
        const uint32_t n = us > DP_PIECE_US ? DP_PIECE_US : us;
        s_us += n; us -= n;
        if (!dp_run_us(n)) { s_dp = false; return; }   /* (an opcode the core does not know: stop) */
        const unsigned hz = dp_tone();
        if (hz != s_hz) { s_hz = hz; if (tone) tone(s_us * 1000u, hz); }
    }
}
/* Pokemon mini: whole 72 Hz frames as the game time passes; its sound goes to pmmini_core's sample ring (main.c's
 * audio task reads it), not through tone(). Keys: our A (left) = its A, our B (middle) = its B, C = C; the D-pad comes
 * from the touch screen. (2026-12-13: was A/B crossed; Breeder needs A held to carry the egg, and on the 2.16 holding
 * the middle key powers the board off in the power chip, so A must not be the middle key.) */
void cls_pm_bios(const uint8_t *bios) { s_pm_bios = bios; }
void cls_pm_touch(uint8_t bits) { s_pm_touch = bits & (CLS_PM_UP | CLS_PM_DOWN | CLS_PM_LEFT | CLS_PM_RIGHT | CLS_PM_SELECT); }
void cls_pm_layout(int n) { if (n >= 96 && n <= 128 && n != s_pm_n) { s_pm_n = n; s_force = true; } }
bool cls_is_pmini(void) { return s_pm; }
/* (2026-12-31, a player: "times out to a blank screen and will not work again unless RESTART ROM") the game switches its
 * LCD off in its own sleep and only wakes from the console's POWER button pressed twice (classic/pm_wake.h, found on
 * the Mac). Once the game's screen has been off for 2 s of game time, a fresh press of any key starts that sequence;
 * the player's keys reach the game again once released. */
#include "classic/pm_wake.h"
static uint64_t s_pm_off_us; static PmWake s_pmw; static uint8_t s_pm_user; static bool s_pm_hold;
void pm_wake_reset(void) { s_pm_off_us = 0; s_pmw.st = 0; s_pm_user = 0; s_pm_hold = false; }
long cls_pm_clock_forward(long now) { return s_pm ? pmm_core_clock_forward(now) : -1; }
bool cls_pm_clock_partly(void) { return s_pm && pmm_core_clock_partly(); }
static void pm_run_us(uint32_t us, uint8_t keys)
{
    uint8_t k = (uint8_t)((keys & 7) | (s_pm_touch & ~CLS_PM_SELECT));
    const bool on = pmm_core_display_on();
    if (on) s_pm_off_us = 0; else if (s_pm_off_us < 4000000u) s_pm_off_us += us;
    const bool fresh = k && !s_pm_user;
    s_pm_user = k;
    if (!pmw_busy(&s_pmw) && fresh && !on && s_pm_off_us >= 2000000u) { pmw_start(&s_pmw); s_pm_hold = true; }
    if (pmw_busy(&s_pmw)) k = pmw_step(&s_pmw, us, on);   /* (POWER: bit 7 = MINX_KEY_POWER in pmm_core_keys) */
    else if (s_pm_hold) { if (k) k = 0; else s_pm_hold = false; }   /* (the press that woke it is not a game press) */
    if (k != s_pm_keys) { s_pm_keys = k; pmm_core_keys(k); }
    s_us += us;
    const uint64_t due = s_us * 72u / 1000000u;
    while (!s_pm_bad && s_pm_frames < due) {
        if (pmm_core_frame(s_pmwk) < 0) { s_pm_bad = true; break; }
        s_pm_frames++;
        if (memcmp(s_pmwk, s_pmfr, PMM_PIXELS)) { memcpy(s_pmfr, s_pmwk, PMM_PIXELS); s_pm_new = true; }
    }
}
/* Pocket Pikachu: our A = its A, B = B, C = its START; the touch screen's edges = its D-pad, the middle = SELECT
 * (cls_pm_touch). Its key port P2 (found on the Mac, 2026-12-22): bit 0 A, 1 B, 2 START, 3 SELECT, 4 down, 5 right,
 * 6 up, 7 left. A step (cls_dt_step) holds the pedometer switch ("reflect")
 * for 20 ms of game time, at most one every 60 ms (Rurounik's timing). Run in 500 us pieces for the buzzer. */
#define PK_PIECE_US 500
static void pk_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    while (us && s_pk) {
        const uint64_t clk = s_pk->s.clock;
        if (s_dt_pend && clk >= s_pk_step_next) { s_dt_pend--; s_pk_step_end = clk + 80000ull * 512; s_pk_step_next = clk + 240000ull * 512; }
        const uint8_t t = s_pm_touch;
        const uint8_t u = (uint8_t)((keys & 7) | (t & CLS_PM_SELECT ? 8 : 0) | (t & CLS_PM_DOWN ? 16 : 0) | (t & CLS_PM_RIGHT ? 32 : 0)
                                    | (t & CLS_PM_UP ? 64 : 0) | (t & CLS_PM_LEFT ? 128 : 0)), step = clk < s_pk_step_end;
        /* (2026-12-22, owner: taps on the D-pad often did nothing) the toy reads its buttons only about twice a second
         * (found on the Mac), so a quick tap between two reads never reached it. Each press now stays down for the
         * game until it has read the buttons once while it was down; after that the key follows the player's finger.
         * (On the Mac 20 ms of release between two such presses was enough for the game to count both.) */
        const uint8_t nw = u & ~s_pk_user; s_pk_user = u;
        for (int b = 0; b < 8; b++) {
            const uint8_t m = (uint8_t)(1u << b);
            if (nw & m) { s_pk_lat |= m; s_pk_lat_r[b] = s_pk->key_reads; }
            else if ((s_pk_lat & m) && !(u & m) && s_pk->key_reads != s_pk_lat_r[b]) s_pk_lat &= (uint8_t)~m;
        }
        const uint8_t k = u | s_pk_lat;
        if ((uint16_t)(k | step << 8) != s_pk_keys) {
            s_pk_keys = (uint16_t)(k | step << 8); pp_input(s_pk, k, step);
        }
        const uint32_t n = us > PK_PIECE_US ? PK_PIECE_US : us;
        s_us += n; us -= n;
        if (!pp_run(s_pk, n * (PP_HZ / 1000000u))) return;   /* (an opcode the core does not know: it stops) */
        const unsigned hz = pp_tone(s_pk);   /* (measured from the buzzer pin's edges: wobbles by a few % - only real changes) */
        const unsigned dlt = hz > s_hz ? hz - s_hz : s_hz - hz;
        if (!hz != !s_hz || dlt * 100u > s_hz * 4u) { s_hz = hz; if (tone) tone(s_us * 1000u, hz); }
    }
}
void cls_run_us(uint32_t us, uint8_t keys, void (*tone)(uint64_t ns, unsigned hz))
{
    if (s_pk) { if (!s_pk->s.illegal) pk_run_us(us, keys, tone); return; }
    if (s_pm) { pm_run_us(us, keys); return; }
    if (s_dp) { dp_run_us_keys(us, keys, tone); return; }
    if (s_dv) { if (!devil_fault(s_dv)) dv_run_us(us, keys, tone); return; }
    if (s_t7) { t7_run_us(us, keys, tone); return; }
    if (s_v3) { v3_run_us(us, keys, tone); return; }
    if (s_g) { gpl_run_us(us, keys, tone); return; }
    if (!s_c) return;
    unsigned base = map_keys(keys);
    if (s_ci->motion == CLS_MOT_OTCH) {
        if (keys == 7 && s_keys_prev != 7) cls_shake();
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
                ep_keys_tn(s_c, 0);
                if (cl_dm_start(s_dm, s_c, cls_rng)) { s_dm_ev = 1; s_dm_opp = s_dm->peer_version * 16 + s_dm->peer_species; }
            }
        }
        if (s_dm->active) base &= 1u;          /* (during the battle only C reaches the game: its cancel) */
    }
    if (s_ez_morino) {                          /* (EZGROW on Morino: follow the larva's next timer intervals, Rurounik R33) */
        if (keys || s_c->s.ticks >= s_ez_morino_end) s_ez_morino = 0;
        else cl_ez_morino_follow(&s_c->s, s_ez_e, &s_ez_morino);
    }
    ep_keys_tn(s_c, base | (s_sh_left && s_sh_phase == 2 ? 8 : 0) | (s_ct_until > s_c->s.ticks ? 8 : 0));
    s_us += us;
    const uint64_t target = s_base + ep_profile_wall_ticks(s_us, s_ci->osc3);
    while (s_c->s.ticks < target) {
        if (s_sh_left) {
            ep_state *st = &s_c->s;
            if (!otch_listen(st) || st->ticks >= s_sh_until) { s_sh_left = 0; ep_keys_tn(s_c, base); }
            else if (st->ticks >= s_sh_next && st->pc == 0x08f8 && st->x == 0xf40 && st->y == 0x149) {
                if (s_sh_phase == 1) { ep_keys_tn(s_c, base | 8); s_sh_phase = 2; }
                else {
                    ep_keys_tn(s_c, base);
                    s_sh_phase = 1;
                    if (--s_sh_left) {
                        s_sh_next = st->ticks + ep_profile_wall_ticks(SHAKE_GAP_MS * 1000, s_ci->osc3);
                        s_sh_until = s_sh_next + ep_profile_wall_ticks(180000, s_ci->osc3);
                    }
                }
            }
        }
        if (s_ct_until && s_c->s.ticks >= s_ct_until) { s_ct_until = 0; ep_keys_tn(s_c, base); }
        if (s_dm) {                               /* (not linked: the cross-version sprite helper, else a plain step) */
            const bool was = s_dm->active;
            cl_dm_step(s_dm, s_c);
            if (was && !s_dm->active) s_dm_ev = s_dm->success ? 2 : 3;
        } else ep_step(s_c);
        unsigned hz = ep_hz(s_c);
        if (hz != s_hz) { s_hz = hz; if (tone) tone(ep_profile_ns(s_c->s.ticks - s_base, s_ci->osc3), hz); }
        if (s_c->s.illegal) break;
    }
}
uint64_t cls_time_ns(void) { return s_g || s_v3 || s_t7 || s_dp || s_pm || s_dv || s_pk ? s_us * 1000u : s_c ? ep_profile_ns(s_c->s.ticks - s_base, s_ci->osc3) : 0; }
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
static int s_ck_mo, s_ck_day, s_ck_yr;
void cls_clock_date(int month, int day, int year) { s_ck_mo = month; s_ck_day = day; s_ck_yr = year; }
/* (2026-12-15) Uratama (CLS_CLK_URA, found on the Mac): the same clock one byte lower (0x80..0x85) and the date three
 * bytes higher (0x140 day ones, 0x141 tens, 0x142 month) */
#define V3R(a) s_vc->ram()[(a) - 0x40]
#define V3C(a) V3R((a) - (s_ci->clk == CLS_CLK_URA ? 1 : 0))
#define V3D(a) V3R((a) + (s_ci->clk == CLS_CLK_URA ? 3 : 0))
static bool v3_clock_get(int *secs)
{
    const int s1 = V3C(0x81), s10 = V3C(0x82), m1 = V3C(0x83), m10 = V3C(0x84), h12 = V3C(0x85), pm = V3C(0x86);
    if (s1 > 9 || s10 > 5 || m1 > 9 || m10 > 5 || h12 < 1 || h12 > 12 || pm > 1) return false;
    *secs = (h12 % 12 + 12 * pm) * 3600 + (m10 * 10 + m1) * 60 + s10 * 10 + s1;
    return true;
}
static void v3_clock_set(int secs)
{
    const int h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
    V3C(0x81) = (uint8_t)(sec % 10); V3C(0x82) = (uint8_t)(sec / 10); V3C(0x83) = (uint8_t)(m % 10); V3C(0x84) = (uint8_t)(m / 10);
    V3C(0x85) = (uint8_t)(h % 12 ? h % 12 : 12); V3C(0x86) = (uint8_t)(h >= 12);
    if (s_ck_mo >= 1 && s_ck_mo <= 12 && s_ck_day >= 1 && s_ck_day <= 31) {
        V3D(0x13D) = (uint8_t)(s_ck_day % 10); V3D(0x13E) = (uint8_t)(s_ck_day / 10); V3D(0x13F) = (uint8_t)s_ck_mo;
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
    if (s_dv) {
        if (s_ci->clk != CLS_CLK_DEVIL) return false;
        const uint8_t *r = devil_ram(s_dv);
        const int ht = r[0x80] & 15, ho = r[0x81] & 15, mt = r[0x39] & 15, mo = r[0x37] & 15, st = r[0x38] & 15, so = r[0x35] & 15;
        if (ht > 2 || ho > 9 || ht * 10 + ho > 23 || mt > 5 || mo > 9 || st > 5 || so > 9) return false;
        *secs = (ht * 10 + ho) * 3600 + (mt * 10 + mo) * 60 + st * 10 + so;
        return true;
    }
    if (s_t7) return s_ci->clk == CLS_CLK_T7 && t7_clock_get(secs);
    if (s_v3) return (s_ci->clk == CLS_CLK_V3 || s_ci->clk == CLS_CLK_URA) && v3_clock_get(secs);
    if (s_g) return s_ci->clk == CLS_CLK_MINI && gpl_clock_get(secs);
    if (!s_c || !s_ci || !s_ci->clk) return false;
    const uint8_t *r = s_c->s.ram;
    int h;
    if (s_ci->clk == CLS_CLK_SANTA) {            /* (layout from Rurounik's santa_policy.h save checks) */
        const int ht = r[12] & 15, ho = r[13] & 15, mt = r[14] & 15, mo = r[15] & 15, st = r[16] & 15, so = r[17] & 15;
        if (ht > 2 || ho > 9 || ht * 10 + ho > 23 || mt > 5 || mo > 9 || st > 5 || so > 9) return false;
        *secs = (ht * 10 + ho) * 3600 + (mt * 10 + mo) * 60 + st * 10 + so;
        return true;
    }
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
    if (s_v3) { if (s_ci->clk == CLS_CLK_V3 || s_ci->clk == CLS_CLK_URA) v3_clock_set(secs); return; }
    if (s_g) { if (s_ci->clk == CLS_CLK_MINI) gpl_clock_set(secs); return; }
    if (s_dv) {
        if (s_ci->clk != CLS_CLK_DEVIL) return;
        uint8_t *r = devil_ram(s_dv);
        const int h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
        r[0x80] = (uint8_t)(h / 10); r[0x81] = (uint8_t)(h % 10); r[0x39] = (uint8_t)(m / 10); r[0x37] = (uint8_t)(m % 10);
        r[0x38] = (uint8_t)(sec / 10); r[0x35] = (uint8_t)(sec % 10);
        return;
    }
    if (!s_c || !s_ci || !s_ci->clk) return;
    uint8_t *r = s_c->s.ram;
    const int h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
    if (s_ci->clk == CLS_CLK_SANTA) {
        r[12] = (uint8_t)(h / 10); r[13] = (uint8_t)(h % 10); r[14] = (uint8_t)(m / 10); r[15] = (uint8_t)(m % 10);
        r[16] = (uint8_t)(sec / 10); r[17] = (uint8_t)(sec % 10);
        if (s_ck_mo >= 1 && s_ck_mo <= 12 && s_ck_day >= 1 && s_ck_day <= 31 && s_ck_yr >= 2000 && s_ck_yr <= 2099) {
            const int y = s_ck_yr % 100;
            r[0xc0] = (uint8_t)(s_ck_mo / 10); r[0xc1] = (uint8_t)(s_ck_mo % 10); r[0xc2] = (uint8_t)(s_ck_day / 10);
            r[0xc3] = (uint8_t)(s_ck_day % 10); r[0xc4] = (uint8_t)(y / 10); r[0xc5] = (uint8_t)(y % 10);
        }
        return;
    }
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
static bool v3_screen_on(void) { int m; s_vc->vram(&m); return m != 0; }
bool cls_screen_on(void) { return s_pk ? (s_pk->s.io[0x39] & 8) != 0 : s_dv ? true : s_pm ? pmm_core_display_on() : s_dp ? dp_lcd_on() : s_t7 ? true : s_v3 ? v3_screen_on() : s_g ? dt_lcd_on() : s_c && !(s_c->s.io[0x71] & 8); }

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
        for (int i = 0; i < 4; i++) if (s_pal[i] >= CLS_KEY_BG && s_pal[i] <= CLS_KEY_GHOST0 + 7) s_pal[i] = 0;   /* (never a key) */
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
/* LCD GAPS / GHOSTING (2026-12-31, Discord: "a pixel grid and ghosting like the real LCDs"). GAPS: each dot fills its
 * whole cell and main.c draws a 1-panel-pixel line between the cells (cls_dot_grid). GHOSTING: a dot that goes off
 * fades out over ~0.2 s of game time (a real LCD's slow liquid crystal), up to 36% ink, half gone every ~50 ms. Both
 * apply to the dot matrix only (not the icons). */
static bool s_gaps, s_ghosting;
static struct { int16_t x0, y0, pitch, w, h; uint8_t gapa; } s_grid;
static uint8_t s_gh[48 * 32], s_ghon[48 * 32];          /* ghost level per dot, lit now */
static uint64_t s_gh_ns, s_gh_drawn; static bool s_gh_any, s_gh_only;
void cls_set_lcd(bool gaps, bool ghost)
{
    if (gaps == s_gaps && ghost == s_ghosting) return;
    s_gaps = gaps; s_ghosting = ghost;
    memset(s_gh, 0, sizeof s_gh); s_gh_any = false; s_force = true;
}
bool cls_ghost_only(void) { return s_gh_only; }
bool cls_dot_grid(int *x0, int *y0, int *pitch, int *w, int *h, int *gapa)
{
    if (!s_gaps || !s_grid.pitch) return false;
    *x0 = s_grid.x0; *y0 = s_grid.y0; *pitch = s_grid.pitch; *w = s_grid.w; *h = s_grid.h; *gapa = s_grid.gapa;
    return true;
}
static void grid_set(int x0, int y0, int pitch, int w, int h, int gapa)
{
    s_grid.x0 = (int16_t)x0; s_grid.y0 = (int16_t)y0; s_grid.pitch = (int16_t)pitch; s_grid.w = (int16_t)w; s_grid.h = (int16_t)h; s_grid.gapa = (uint8_t)gapa;
}
static inline int dot_size(int dot, int pitch) { return s_gaps ? pitch : dot; }
static void dot_cell(uint16_t *pic, int x, int y, int sz, int v, int idx, bool shades)   /* one dot: v 0 off, 1..3 lit */
{
    int g = 0;
    if (v) { s_gh[idx] = shades ? (uint8_t)(v * 85) : 255; s_ghon[idx] = 1; }
    else { s_ghon[idx] = 0; if (s_ghosting && s_gh[idx] >= 8) { g = s_gh[idx]; s_gh_any = true; } }
    for (int j = 0; j < sz; j++)
        for (int i = 0; i < sz; i++) {
            uint16_t *q = &pic[(y + j) * 128 + x + i];
            if (v) { *q = shades ? shade(v, *q) : INK; continue; }
            if (s_keyed) { *q = g ? (uint16_t)(CLS_KEY_GHOST0 + 1 + (g * 7 >> 8)) : CLS_KEY_GH; continue; }
            const uint16_t base = s_sk_bg ? mix565(INK, *q, 3, 64) : GHOST;
            *q = g ? mix565(INK, base, g * 23 / 255, 64) : base;
        }
}
static void ghost_tick(void)                           /* the off dots fade with game time (10 ms steps, x 7/8) */
{
    const uint64_t now = cls_time_ns();
    if (now < s_gh_ns || now - s_gh_ns > 2000000000ULL) s_gh_ns = now;
    uint32_t steps = (uint32_t)((now - s_gh_ns) / 10000000ULL);
    if (!steps) return;
    s_gh_ns += (uint64_t)steps * 10000000ULL;
    if (!s_gh_any) return;
    bool any = false;
    for (int i = 0; i < (int)sizeof s_gh; i++) {
        if (s_ghon[i] || !s_gh[i]) continue;
        uint32_t g = s_gh[i];
        for (uint32_t k = 0; k < steps && g >= 8; k++) g = g * 7 / 8;
        s_gh[i] = g < 8 ? 0 : (uint8_t)g;
        any |= g >= 8;
    }
    s_gh_any = any;
}
void cls_set_keyed(bool on) { s_keyed = on; s_force = true; }
static bool s_sk_icons_off;                     /* (developer builds: show the built-in icons instead of the skin's) */
void cls_skin_icons_off(bool off) { s_sk_icons_off = off; s_force = true; }
bool cls_skin_icons_have(void) { return s_sk_has_icons || s_sk_has_icons20; }
const uint16_t (*cls_icon_art(void))[16]
{
    if (s_sk_has_icons && !s_sk_icons_off) return (const uint16_t (*)[16])s_sk_icons;
    switch (s_ci ? s_ci->icons : CLS_ICO_TAMA) {   /* each toy lights its icons in its own order (bug report 2026-12-07: Umino) */
    case CLS_ICO_DIGI:   return CLS_ICONS_DIGI;
    case CLS_ICO_TAMA2:  return CLS_ICONS_TAMA2;
    case CLS_ICO_MORINO: return CLS_ICONS_MORINO; case CLS_ICO_OTCH: return CLS_ICONS_TAMAOTCH;
    case CLS_ICO_SANTA: return CLS_ICONS_SANTA;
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
void cls_set_skin_icons20(const uint32_t (*icons)[20])
{
    s_sk_has_icons20 = icons != NULL;
    if (icons) memcpy(s_sk_icons20, icons, sizeof s_sk_icons20);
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
    grid_set(ox, oy, pitch, w, h, 64);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            dot_cell(pic, ox + x * pitch, oy + y * pitch, dot_size(dot, pitch), px[y * w + x] ? 3 : 0, y * w + x, false);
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
#define T7B_Y CLS_T7B_Y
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
    int mode; const uint8_t *v = s_vc->vram(&mode);
    const bool ura = s_vc == &URAC;
    uint8_t bits[sizeof s_vpix];
    memset(bits, 0, sizeof bits);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 32; x++) {
            const int k = ura ? URA_LCD[y][x] : V3_LCD[y][x];
            if (mode == 2 || (mode == 1 && ((v[k >> 3] >> (k & 7)) & 1))) bits[(y * 32 + x) >> 3] |= (uint8_t)(1u << (x & 7));
        }
    uint16_t ic = 0;
    for (int i = 0; i < 10; i++) {
        const int k = ura ? URA_ICONS[i] : V3_SEG[i][0] * 8 + V3_SEG[i][1];
        if (mode == 2 || (mode == 1 && ((v[k >> 3] >> (k & 7)) & 1))) ic |= (uint16_t)(1u << i);
    }
    bits[sizeof bits - 2] = (uint8_t)ic; bits[sizeof bits - 1] = (uint8_t)(ic >> 8);
    if (!s_force && mode == s_vmode && !memcmp(bits, s_vpix, sizeof bits)) return false;
    s_force = false; s_vmode = mode; memcpy(s_vpix, bits, sizeof bits);
    if (s_keyed) for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
    else if (s_sk_bg) memcpy(pic, s_sk_bg, 128 * 128 * 2);
    else for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    grid_set(16, 19, 3, 32, 30, 64);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 32; x++)
            dot_cell(pic, 16 + x * 3, 19 + y * 3, dot_size(2, 3), (bits[(y * 32 + x) >> 3] >> (x & 7)) & 1 ? 3 : 0, y * 32 + x, false);
    /* Uratama: mameise's V3 icons, except slots 5 and 7, which are its own (a bag, a treasure chest): our redrawings of
     * them in the same outline style (2026-12-15) */
    static const uint32_t URA_BAG[20] = { 0x00000,0x00000,0x00f00,0x01080,0x01080,0x1fff8,0x20004,0x20004,0x3fffc,0x20604,
                                          0x20904,0x20604,0x20004,0x10008,0x08010,0x06060,0x01980,0x00600,0x00000,0x00000 };
    static const uint32_t URA_CHEST[20] = { 0x00000,0x00000,0x00000,0x00000,0x0fff0,0x14028,0x24024,0x24f24,0x3e97c,0x24b24,
                                            0x24f24,0x24024,0x24024,0x24024,0x24024,0x24024,0x3fffc,0x00000,0x00000,0x00000 };
    const bool skin = s_sk_has_icons20 && !s_sk_icons_off;   /* (2026-12-15) the player's icons.png */
    for (int k = 0; k < 10; k++) {
        const int ox = PX_IX(k), oy = k < 5 ? -2 : 109;
        if (skin && s_keyed) {                   /* the caller draws the icon at the panel's resolution */
            for (int y = oy < 0 ? 0 : oy; y < oy + 20 && y < 128; y++)
                for (int x = ox; x < ox + 20 && x < 128; x++) pic[y * 128 + x] = (ic >> k) & 1 ? CLS_KEY_ION : CLS_KEY_IOFF;
            continue;
        }
        px_icon(pic, skin ? s_sk_icons20[k] : ura && k == 5 ? URA_BAG : ura && k == 7 ? URA_CHEST : CLS_PX_V3[k], ox, oy, (ic >> k) & 1 ? 3 : 0);
    }
    return true;
}
/* Tama-Go / Friends picture: 48x31 dots in four shades as 2x2 game pixels (96x62) in the middle (x 16..111,
 * y 33..94), five icons above and five below like the v3 (mameise's icons: CLS_PX_TAMAGO / _FRIENDS, in the T7
 * core's icon order). Shade 0 = off (faint), 1..3 = light grey .. full ink. */
static uint8_t s_tpix[48 * 31 + 10];
/* (2027-01-02, Discord: Rheatheylia) BIG SCREEN: the 48x31 dots fill the width at a whole number of panel pixels each
 * (8 at PERFECT, 10 at FULL) and the icon rows move to the top and bottom edges. The dots are drawn one game pixel each
 * in a band of the picture (rows T7B_Y .. +30, x 1..48; 0 and 49 are the margins) that main.c scales on its own (size_tables); the icons sit in
 * rows 0..19 and 108..127, which keep the normal scale. Screenshots and GIFs rearrange it into the normal layout (main.c). */
static bool s_t7_big;
void cls_set_t7_big(bool on) { if (on != s_t7_big) { s_t7_big = on; s_force = true; } }
bool cls_t7_big(void) { return s_t7 && s_t7_big; }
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
    const bool big = s_t7_big;
    if (big) {
        grid_set(1, T7B_Y, 1, 48, 31, 35);
        for (int y = 0; y < 31; y++)
            for (int x = 0; x < 48; x++) dot_cell(pic, 1 + x, T7B_Y + y, 1, cur[y * 48 + x], y * 48 + x, true);
    } else {
    grid_set(16, 33, 2, 48, 31, 35);               /* (the cells touch: the line shows 55% of the background) */
    for (int y = 0; y < 31; y++)
        for (int x = 0; x < 48; x++) dot_cell(pic, 16 + x * 2, 33 + y * 2, 2, cur[y * 48 + x], y * 48 + x, true);
    }
    const uint32_t (*art)[20] = s_ci->size == 786432 ? CLS_PX_FRIENDS : CLS_PX_TAMAGO;
    const bool skin = s_sk_has_icons20 && !s_sk_icons_off;   /* (2027-01-02, Discord) the player's icons.png, as the V3 */
    for (int k = 0; k < 10; k++) {
        const int ox = PX_IX(k), oy = k < 5 ? (big ? 0 : 6) : (big ? 108 : 101);
        if (skin && s_keyed) {                   /* the caller draws the icon at the panel's resolution */
            for (int y = oy; y < oy + 20 && y < 128; y++)
                for (int x = ox; x < ox + 20 && x < 128; x++) pic[y * 128 + x] = cur[48 * 31 + k] ? CLS_KEY_ION : CLS_KEY_IOFF;
            continue;
        }
        px_icon(pic, skin ? s_sk_icons20[k] : art[k], ox, oy, cur[48 * 31 + k]);
    }
    return true;
}
/* Pokemon mini: the 96x64 screen in shades, placed so main.c's size tables scale it by a whole number (see
 * cls_pm_layout); shades run paper -> ink (or through the PALETTE's four tones) */
static bool pm_picture(uint16_t *pic)
{
    static uint16_t lut[256];
    if (!s_force && !s_pm_new) return false;
    if (s_force) {
        for (int v = 0; v < 256; v++) {
            if (s_pal4) { const int t = v * 3, seg = t / 255 < 3 ? t / 255 : 2; lut[v] = mix565(s_pal[seg + 1], s_pal[seg], t - seg * 255, 255); }
            else lut[v] = mix565(INK, PAPER, v, 255);
        }
        for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    }
    s_force = false; s_pm_new = false; s_grid.pitch = 0;
    const int cx = (s_pm_n - 96) / 2, cy = (s_pm_n - 64) / 2;
    for (int y = 0; y < 64; y++) {
        uint16_t *q = &pic[(cy + y) * 128 + cx];
        const uint8_t *f = &s_pmfr[y * 96];
        for (int x = 0; x < 96; x++) q[x] = lut[f[x]];
    }
    return true;
}
bool cls_has_pet(void)                                /* the menus show a pet picture for this toy */
{
    /* Pokemon mini: a picture; D-Power, Yasashii: no walking pet; Pocket Pikachu (2026-12-22, owner): its speech
     * letters ("PIKA") were taken for the pet - off for now */
    return s_ci && !s_pm && !s_dp && !s_pk && s_ci->kind != CLS_YAS;
}
int cls_dots(uint8_t *out, int max, int *w, int *h)
{
    if (!cls_has_pet()) return 0;
    if (s_pk) {                                       /* Pocket Pikachu: its 36x30 dots */
        if (max < 36 * 30) return 0;
        *w = 36; *h = 30;
        for (int i = 0; i < 36 * 30; i++) out[i] = s_pkpix[i] ? 3 : 0;
        return 1;
    }
    if (s_t7) {
        if (max < 48 * 31) return 0;
        *w = 48; *h = 31; memcpy(out, s_tpix, 48 * 31); return 1;
    }
    if (s_v3) {
        if (max < 32 * 30) return 0;
        *w = 32; *h = 30;
        for (int i = 0; i < 32 * 30; i++) out[i] = (s_vpix[i >> 3] >> (i & 7)) & 1 ? 3 : 0;
        return 1;
    }
    if (s_g) {
        const bool dt = s_ci->kind == CLS_DTECT;
        *w = dt ? 30 : 16; *h = dt ? 32 : 16;
        if (max < *w * *h) return 0;
        for (int i = 0; i < *w * *h; i++) out[i] = s_gpix[i] ? 3 : 0;
        return 1;
    }
    if (!s_c && !s_dv) return 0;
    if (max < 32 * 16) return 0;
    *w = 32; *h = 16;
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) out[y * 32 + x] = (s_rows[y] >> x) & 1 ? 3 : 0;
    return 1;
}
uint16_t cls_dot_colour(int v) { return v >= 3 ? INK : shade(v, PAPER); }
int cls_icon_cells(int16_t (*cell)[4])
{
    if (s_v3) {                                  /* V3 / Uratama: 2 rows of 5, 20x20, rows partly above / below the picture */
        for (int k = 0; k < 10; k++) { cell[k][0] = (int16_t)PX_IX(k); cell[k][1] = (int16_t)(k < 5 ? -2 : 109); cell[k][2] = cell[k][3] = 20; }
        return 10;
    }
    if (s_t7) {                                  /* Tama-Go / Friends (2027-01-02): 2 rows of 5, 20x20, above and below the dots */
        for (int k = 0; k < 10; k++) { cell[k][0] = (int16_t)PX_IX(k); cell[k][1] = (int16_t)(k < 5 ? (s_t7_big ? 0 : 6) : (s_t7_big ? 108 : 101)); cell[k][2] = cell[k][3] = 20; }
        return 10;
    }
    if ((s_c && s_ci && s_ci->kind != CLS_YAS) || s_dv) {   /* E0C6200 toys, Devilgotchi: 2 rows of 4, 16x16 */
        for (int k = 0; k < 8; k++) { cell[k][0] = (int16_t)((k & 3) * 32 + 8); cell[k][1] = (int16_t)(k < 4 ? 8 : 104); cell[k][2] = cell[k][3] = 16; }
        return 8;
    }
    return 0;
}
bool cls_icon_px(int k, int x, int y)
{
    if (s_v3 || s_t7) {
        if (k < 0 || k >= 10 || x < 0 || x >= 20 || y < 0 || y >= 20) return false;
        const uint32_t (*art)[20] = s_v3 ? CLS_PX_V3 : s_ci->size == 786432 ? CLS_PX_FRIENDS : CLS_PX_TAMAGO;
        return s_sk_has_icons20 && !s_sk_icons_off ? (s_sk_icons20[k][y] & (0x80000u >> x)) != 0 : (art[k][y] & (0x80000u >> x)) != 0;
    }
    if (k < 0 || k >= 8 || x < 0 || x >= 16 || y < 0 || y >= 16) return false;
    return (cls_icon_art()[k][y] & (0x8000 >> x)) != 0;
}
/* Pocket Pikachu's picture: the 36x30 dots at a 3-pixel pitch (2x2 dots) under a header with its five digits (step
 * counter / clock) and three indicators, drawn as plain seven-segment digits and simple marks (our own drawing) */
static void pk_digit(uint16_t *pic, int x0, int y0, uint8_t d)
{
    static const int8_t SEG[7][4] = { { 2, 0, 6, 2 }, { 8, 2, 2, 7 }, { 8, 11, 2, 7 }, { 2, 18, 6, 2 }, { 0, 11, 2, 7 }, { 0, 2, 2, 7 }, { 2, 9, 6, 2 } };
    for (int k = 0; k < 7; k++) fill(pic, x0 + SEG[k][0], y0 + SEG[k][1], SEG[k][2], SEG[k][3], (d >> k) & 1 ? INK : (s_keyed ? CLS_KEY_GH : GHOST));
}
/* Its three printed LCD icons (our own 12x12 drawings after the toy's: clock, gift, coins), left to right = LCD
 * segments 174, 171, 168 = digits 6, 7, 5 of pp_frame. Unlit ones show faintly like the real LCD's. */
static const uint16_t PK_ICON[3][12] = {
    { 0x0f0, 0x30c, 0x422, 0x422, 0x821, 0x821, 0x83d, 0x801, 0x402, 0x402, 0x30c, 0x0f0 },
    { 0x606, 0x909, 0x891, 0x462, 0xfff, 0x861, 0xfff, 0x462, 0x462, 0x462, 0x462, 0x7fe },
    { 0x000, 0x0f0, 0x108, 0x168, 0x108, 0x0f0, 0x79e, 0x861, 0xb6d, 0x861, 0x79e, 0x000 },
};
static void pk_icon(uint16_t *pic, int x0, int y0, int k, bool on)
{
    const uint16_t off = s_keyed ? CLS_KEY_GH : GHOST;
    for (int y = 0; y < 12; y++)
        for (int x = 0; x < 12; x++)
            if (PK_ICON[k][y] & (0x800 >> x)) fill(pic, x0 + x, y0 + y, 1, 1, on ? INK : off);
}
static bool pk_picture(uint16_t *pic)
{
    uint8_t px[36 * 30], dg[8];
    pp_frame(s_pk, px, dg);
    if (!s_force && !memcmp(px, s_pkpix, sizeof px) && !memcmp(dg, s_pkdig, sizeof dg)) return false;
    s_force = false; memcpy(s_pkpix, px, sizeof px); memcpy(s_pkdig, dg, sizeof dg);
    for (int i = 0; i < 128 * 128; i++) pic[i] = s_keyed ? CLS_KEY_BG : s_sk_bg ? s_sk_bg[i] : PAPER;
    grid_set(10, 34, 3, 36, 30, 64);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 36; x++) dot_cell(pic, 10 + x * 3, 34 + y * 3, dot_size(2, 3), px[y * 36 + x] ? 3 : 0, y * 36 + x, false);
    for (int i = 0; i < 5; i++) pk_digit(pic, 60 + i * 13, 8, dg[i]);
    pk_icon(pic, 9, 12, 0, dg[6]);                     /* (clock, gift, coins) */
    pk_icon(pic, 24, 12, 1, dg[7]);
    pk_icon(pic, 39, 12, 2, dg[5]);
    return true;
}
static bool picture_now(uint16_t *pic);
bool cls_picture(uint16_t *pic)
{
    s_gh_only = false;
    if (!s_ghosting) return picture_now(pic);
    ghost_tick();
    bool ch = picture_now(pic);
    const uint64_t now = cls_time_ns();
    if (!ch && s_gh_any && now - s_gh_drawn >= 25000000ULL) { s_force = true; ch = picture_now(pic); s_gh_only = ch; }   /* (fading: drawn again) */
    if (ch) s_gh_drawn = now;
    return ch;
}
static bool picture_now(uint16_t *pic)
{
    if (s_pk) return pk_picture(pic);
    if (s_pm) return pm_picture(pic);
    if (s_t7) return t7_picture(pic);
    if (s_v3) return v3_picture(pic);
    if (s_g) return gpl_picture(pic);
    if (!s_c && !s_dp && !s_dv) return false;
    uint32_t rows[16]; uint8_t icons = 0;
    if (s_dv) {                                  /* Devilgotchi: frame and icons latched together at its HALT */
        if (!devil_visual_ready(s_dv)) return false;
        memcpy(rows, devil_rows(s_dv), sizeof rows); icons = devil_icons(s_dv);
    } else if (s_dp) {                                  /* D-Power: 32x16 dots like the Digimon, no icons */
        dp_display(s_dpix);
        for (int y = 0; y < 16; y++) { uint32_t b = 0; for (int x = 0; x < 32; x++) if (s_dpix[y * 32 + x]) b |= 1u << x; rows[y] = b; }
    } else if (s_ci->kind == CLS_YAS) { uint8_t l; ep_frame_yas(s_c, rows, &l); icons = (uint8_t)((l ^ 0x3f) & 0x3f); }   /* lamps */
    else if (s_ci->kind == CLS_DIGI) ep_frame_digimon(s_c, rows, &icons);
    else ep_frame(s_c, s_ci->kind == CLS_TAMA_ALT, rows, &icons);
    if (!s_force && icons == s_icons && !memcmp(rows, s_rows, sizeof rows)) return false;
    s_force = false; memcpy(s_rows, rows, sizeof rows); s_icons = icons;
    /* keyed: the caller fills in its full-resolution picture; the player's picture: dots that are off darken it a little */
    if (s_keyed) for (int i = 0; i < 128 * 128; i++) pic[i] = CLS_KEY_BG;
    else if (s_sk_bg) memcpy(pic, s_sk_bg, 128 * 128 * 2);
    else for (int i = 0; i < 128 * 128; i++) pic[i] = PAPER;
    grid_set(0, 32, 4, 32, 16, 64);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 32; x++) dot_cell(pic, x * 4, 32 + y * 4, dot_size(3, 4), (rows[y] >> x) & 1 ? 3 : 0, y * 32 + x, false);
    if (s_ci->kind == CLS_YAS) { s_lamps = icons; return true; }   /* (no LCD icons; the buttons are drawn by main.c) */
    if (s_dp) return true;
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
    if (s_pk) { if (!s_pksnap || s_pk->s.illegal) return false; *s_pksnap = s_pk->s; return true; }
    if (s_g) { if (!s_gsnap) return false; mini_save(s_gsnap); return true; }
    if (s_dp) { if (!s_dsnap) return false; dp_save(s_dsnap); return true; }
    if (s_dv) return s_dvsnap && devil_snapshot(s_dv, s_dvsnap);
    if (s_pm) return s_pmsnap && !s_pm_bad && pmm_core_save(s_pmsnap);
    if (s_v3) { if (!s_vsnap) return false; s_vc->state_save(s_vsnap); return true; }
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
    const bool g = gpl(s_ci), v = v3kind(s_ci), t = s_ci->kind == CLS_T7, d = s_ci->kind == CLS_DPOW, m = s_ci->kind == CLS_PMINI,
               dv = s_ci->kind == CLS_DEVIL;
    const void *data = s_pk ? (const void *)s_pksnap : dv ? (const void *)s_dvsnap : m ? (const void *)s_pmsnap : d ? (const void *)s_dsnap : t ? (const void *)s_tsnap : v ? (const void *)s_vsnap : g ? (const void *)s_gsnap : (const void *)s_snap;
    const uint32_t size = s_pk ? (uint32_t)sizeof(pp_state) : dv ? DEVIL_SAVE_BYTES : m ? PMM_STATE_SIZE : d ? dp_state_size() : t ? T7_SAVE_SIZE : v ? s_vc->state_size() : g ? mini_state_size() : (uint32_t)sizeof(ep_state);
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
static bool pk_load_file(const char *path)
{
    if (!s_pk || !s_pksnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == sizeof(pp_state) && fread(s_pksnap, sizeof *s_pksnap, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_pksnap, sizeof *s_pksnap);
    fclose(f);
    if (!ok || !pp_state_valid(s_pksnap)) return false;
    s_pk->s = *s_pksnap;
    pp_input(s_pk, 0, false);
    cls_rebase();
    return true;
}
static bool dv_load_file(const char *path)
{
    if (!s_dvsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == DEVIL_SAVE_BYTES && fread(s_dvsnap, DEVIL_SAVE_BYTES, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_dvsnap, DEVIL_SAVE_BYTES);
    fclose(f);
    if (!ok || !devil_restore_bytes(s_dv, s_dvsnap)) return false;   /* (his checkpoint checks itself too) */
    s_dvexit = false;
    cls_rebase();
    return true;
}
static bool dp_load_file(const char *path)
{
    if (!s_dsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    const uint32_t size = dp_state_size();
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && (h.rom_crc == s_ci->crc || cls_is_mod(s_ci))
              && h.size == size && fread(s_dsnap, size, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_dsnap, size);
    fclose(f);
    if (!ok || !dp_load(s_dsnap, size)) return false;   /* (dp_load checks the state itself too) */
    cls_rebase();
    return true;
}
static bool pm_load_file(const char *path)
{
    if (!s_pmsnap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && (h.rom_crc == s_ci->crc || cls_is_mod(s_ci))
              && h.size == PMM_STATE_SIZE && fread(s_pmsnap, PMM_STATE_SIZE, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_pmsnap, PMM_STATE_SIZE);
    fclose(f);
    if (!ok || !pmm_core_load(s_pmsnap)) return false;   /* (pmm_core_load checks the state itself too; its clock and
                                                          * EEPROM come from the save) */
    pmm_core_keys(0);
    s_pm_bad = false;
    cls_rebase();
    return true;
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
    const uint32_t size = s_vc->state_size();
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && h.rom_crc == s_ci->crc
              && h.size == size && fread(s_vsnap, size, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_vsnap, size);
    fclose(f);
    if (!ok || !s_vc->state_load(s_vsnap, size)) return false;
    s_gkeys = 0; s_vc->set_keys(0);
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
/* the program counter's range: 12/16 KB 0x2000, 32 KB Digimon MODs 0x4000, Rurounik's TNX64 / TNX128 programs */
static uint32_t ep_pc_end(uint32_t size) { return size == 131072 ? 0x10000 : size == 65536 ? 0x8000 : size == 32768 ? 0x4000 : 0x2000; }
bool cls_load(const char *path)
{
    if (s_t7) return t7_load(path);
    if (s_v3) return v3_load(path);
    if (s_g) return gpl_load(path);
    if (s_dp) return dp_load_file(path);
    if (s_pk) return pk_load_file(path);
    if (s_dv) return dv_load_file(path);
    if (s_pm) return pm_load_file(path);
    if (!s_c || !s_snap) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    ClsHdr h; uint32_t crc = 0;
    /* (a MOD keeps its pet when the patch file is replaced by a newer one: no ROM CRC check for those) */
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == CLS_MAGIC && h.version == 1 && (h.rom_crc == s_ci->crc || cls_is_mod(s_ci))
              && h.size == sizeof(ep_state) && fread(s_snap, sizeof *s_snap, 1, f) == 1 && fread(&crc, 4, 1, f) == 1
              && crc == cls_crc32(s_snap, sizeof *s_snap);
    if (!ok) {
        /* (2026-12-13) saves from Rurounik's Vintage Classics engine: Digimon = the bare state (filename-based), others
         * "TCS1" (magic, version, ROM CRC, sequence, size, CRC) + the state */
        struct { uint32_t magic, version, rom_crc, sequence, size, crc; } t;
        long len = (fseek(f, 0, SEEK_END) == 0) ? ftell(f) : -1;
        if (len == (long)sizeof(ep_state))
            ok = fseek(f, 0, SEEK_SET) == 0 && fread(s_snap, sizeof *s_snap, 1, f) == 1;
        else if (len == (long)(sizeof t + sizeof(ep_state)))
            ok = fseek(f, 0, SEEK_SET) == 0 && fread(&t, sizeof t, 1, f) == 1 && t.magic == 0x31534354u && t.version == 1
                 && t.size == sizeof(ep_state) && (t.rom_crc == s_ci->crc || cls_is_mod(s_ci))
                 && fread(s_snap, sizeof *s_snap, 1, f) == 1 && t.crc == cls_crc32(s_snap, sizeof *s_snap);
        if (ok) {
            const ep_state *q = s_snap;
            ok = q->npc < ep_pc_end(s_ci->size) && q->a < 16 && q->b < 16 && q->f < 16 && q->halt < 2;
        }
    }
    fclose(f);
    ok = ok && s_snap->pc < ep_pc_end(s_ci->size) && !s_snap->illegal;
    if (!ok) return false;
    s_c->s = *s_snap;
    ep_keys_tn(s_c, 0);
    hb_lcd_on();
    cls_rebase();
    return true;
}

/* Status bars for the classics (2026-12-27): hunger and happy as 0..4 hearts, care mistakes (-1 = not known), live.
 * Where each toy keeps them (English patches of the same toy share the layout; homebrew has none):
 *  - P1 / P1 Japan / P2, Angel, Morino: RAM 0x040 hunger, 0x041 happy (Angel: EFFORT) in quarters, hearts = (n + 1) / 4;
 *    0x042 care mistakes (P1 family: SuperCodingBear's TamaKit notes, github.com/SuperCodingBear/tamakit; Angel: checked
 *    on the Mac, starved 0 -> 2, fed stays 0). Morino's mistakes not checked.
 *  - Genjintchi, Mothra, Digimon V1-V4: 0x03E hunger (0x03F above it), 0x03D happy (Digimon: STRENGTH), hearts as is.
 *  - Umino: 0x07E hunger, 0x07F happy. Yasashii: 0x031 / 0x032. Tamaotch: 0x1E0 / 0x1E1. Santaclautchi: 0x008 / 0x009.
 *  - Connection V3: 0xA2 hunger, 0xA1 happy; Uratama 0xA1 / 0xA0 (counts up to 6, the toy shows 4).
 *  - Tama-Go / Friends: 0x327 hunger (up to 6), 0x326 happy (up to 7); their meters have FIVE hearts, the value is the
 *    number of full hearts (owner 2026-12-27: all five full at 6 / 5 - higher values are extra, not shown).
 *  - Devilgotchi: RAM 3 hunger (0..4), RAM 2 the second meter (0..8, half hearts).
 * Values come out in HALF hearts (0 .. 2 x hearts; only Devilgotchi's second meter uses the odd ones), *nh = hearts.
 * Each page checked on the Mac (tools/classic/gpl/hsrch.c: the toy's own meter screens, values set one by one); the
 * Yasashii, Tamaotch, Santa, V3, Uratama and T7 places come from Rurounik's classic EZTOOLS (classic_eztools.h,
 * classic_ez_splb.h), which write exactly these to fill the hearts. */
static int care_q(int v) { return ((v & 15) + 1) / 4; }
static int care_4(int v) { return v < 0 ? 0 : v > 4 ? 4 : v; }
static bool care_hearts(int *hun, int *hap, int *cm);
bool cls_care(int *hun, int *hap, int *cm, int *nh)
{
    *nh = 4;
    if (s_ci && !cls_is_homebrew(s_ci) && s_dv) {   /* Devilgotchi: its second meter counts half hearts */
        const uint8_t *r = devil_ram(s_dv);
        if (!r) return false;
        *cm = -1; *hun = 2 * care_4(r[3] & 15); *hap = (r[2] & 15) > 8 ? 8 : (r[2] & 15);
        return true;
    }
    if (s_ci && !cls_is_homebrew(s_ci) && s_t7) {   /* Tama-Go / Friends: five hearts */
        const int h = g_wram[0x327], p = g_wram[0x326];
        *cm = -1; *nh = 5; *hun = 2 * (h > 5 ? 5 : h); *hap = 2 * (p > 5 ? 5 : p);
        return true;
    }
    if (!care_hearts(hun, hap, cm)) return false;
    *hun *= 2; *hap *= 2;
    return true;
}
static bool care_hearts(int *hun, int *hap, int *cm)
{
    if (!s_ci || cls_is_homebrew(s_ci) || s_dv || s_t7) return false;
    *cm = -1;
    if (s_v3) {
        const uint8_t *r = s_ci->kind == CLS_URA ? vintage_ura_ram() : v3_ram();   /* (from guest address 0x40) */
        if (!r) return false;
        const int h = s_ci->kind == CLS_URA ? 0xA1 : 0xA2, p = h - 1;
        *hun = care_4(r[h - 0x40]); *hap = care_4(r[p - 0x40]);
        return true;
    }
    if (!s_c) return false;
    const uint8_t *r = s_c->s.ram;
    if (s_ci->age == CLS_AGE(0x054, 0x055) ||                                   /* P1 / P1 Japan / P2 */
        (s_ci->icons == CLS_ICO_TAMA2 && s_ci->clk == CLS_CLK_24) ||            /* Angel */
        s_ci->icons == CLS_ICO_MORINO) {                                         /* Morino */
        *hun = care_q(r[0x040]); *hap = care_q(r[0x041]);
        if (s_ci->icons != CLS_ICO_MORINO) *cm = r[0x042] & 15;
        return true;
    }
    if ((s_ci->icons == CLS_ICO_TAMA2 && s_ci->clk == CLS_CLK_12) || s_ci->kind == CLS_DIGI) {   /* Genjintchi, Mothra, Digimon */
        *hun = (r[0x03F] & 15) ? 4 : care_4(r[0x03E] & 15); *hap = care_4(r[0x03D] & 15);
        return true;
    }
    if (s_ci->clk == CLS_CLK_UMI) { *hun = care_4(r[0x07E] & 15); *hap = care_4(r[0x07F] & 15); return true; }
    if (s_ci->kind == CLS_YAS) { *hun = care_4(r[0x031] & 15); *hap = care_4(r[0x032] & 15); return true; }
    if (s_ci->icons == CLS_ICO_OTCH) { *hun = care_4(r[0x1E0] & 15); *hap = care_4(r[0x1E1] & 15); return true; }
    if (s_ci->clk == CLS_CLK_SANTA) { *hun = care_4(r[0x008] & 15); *hap = care_4(r[0x009] & 15); return true; }
    return false;
}

/* the pet's age for the game list (2026-12-15): from the copy the last save made, -1 = not known */
int cls_pet_age(void)
{
    if (!s_c || !s_snap || !s_ci || !(s_ci->age >> 31) || cls_is_homebrew(s_ci)) return -1;
    const unsigned o = s_ci->age & 0xFFF, t = (s_ci->age >> 12) & 0xFFF;
    const int a = s_snap->ram[o] & 15, b = t == CLS_AGE_NOTENS ? 0 : s_snap->ram[t] & 15;
    return a > 9 || b > 9 ? -1 : b * 10 + a;
}
