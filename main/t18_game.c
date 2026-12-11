/* Tamagotchi Meets / On (TG18) games in TamaNest (2026-11-26). See t18_game.h.
 *
 * Flash: the ROM is read straight from the ROM store (t18_fblk = the 64 KB blocks). When the game writes its flash
 * (its own save, photos, diary, items), the block is copied into PSRAM first and the copy is used from then on.
 * Saves (SD:/saves/<rom>.sav): the core's state, the 128 KB guest RAM and every 4 KB flash sector that differs from
 * the ROM. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "t18soc.h"
#include "t18_game.h"
#include "t18cpu.h"

static const char *TAG = "TamaNest";

#define SAV_MAGIC 0x53383154u        /* "T18S" */
#define SAV_VER 1u
#define SEC 0x1000u

static tg18_t *T;
static bool s_state_own;              /* T was allocated here (not the caller's memory) */
static const uint8_t *s_orig[128];    /* the ROM's blocks as given (NULL = erased) */
static uint8_t *s_cow[128];           /* written blocks (PSRAM copies) */
static uint16_t *s_pic;               /* last finished picture */
static volatile bool s_pic_new;
static volatile bool s_clock_set;
static bool s_written;
static uint32_t s_rom_fp;             /* fingerprint of the ROM's first block (saves belong to one ROM) */
static uint8_t *s_snap; static uint32_t s_snap_len;
static uint64_t s_hle_look;           /* next look for the native picture fill (master ticks) */

/* ---- the guest's flash ---- */
static uint8_t *cow(uint32_t b)
{
    if (s_cow[b]) return s_cow[b];
    uint8_t *p = heap_caps_malloc(0x10000, MALLOC_CAP_SPIRAM);
    if (!p) { ESP_LOGE(TAG, "T18: no PSRAM for a flash block the game writes"); return NULL; }
    if (s_orig[b]) memcpy(p, s_orig[b], 0x10000); else memset(p, 0xFF, 0x10000);
    s_cow[b] = p; t18_fblk[b] = p;
    return p;
}
uint8_t t18_flash_rd(uint32_t a) { a &= 0x7FFFFF; const uint8_t *b = t18_fblk[a >> 16]; return b ? b[a & 0xFFFF] : 0xFF; }
void t18_flash_prog(uint32_t a, uint8_t v) { a &= 0x7FFFFF; uint8_t *p = cow(a >> 16); if (p) p[a & 0xFFFF] &= v; s_written = true; }
void t18_flash_erase(uint32_t a, uint32_t size)
{
    a &= 0x7FFFFF;
    for (uint32_t o = 0; o < size; o += 0x10000) {
        uint32_t x = a + o, n = size - o < 0x10000 ? size - o : 0x10000;
        uint8_t *p = cow(x >> 16); if (p) memset(p + (x & 0xFFFF), 0xFF, n);
    }
    s_written = true;
}

void t18g_ram_copy(uint8_t *dst) { memcpy(dst, t18_sram, T18_SRAM_SIZE); }
/* Away from home (2026-12-06, the owner's On Magic snapshots): the game's icon menu calls the outing (store, park, ...)
 * from icon 5 and the Tama Hotel from icon 6; while one runs, its return address sits in the dispatcher's frame on
 * the stack. The dispatcher is found in the ROM by its code (literal loads / calls / branches masked), so On Magic,
 * Fairy and Wondergarden all work. Return addresses = start + 0x23 (outing) / + 0x59 (hotel), Thumb (+1 included). */
static const uint16_t AWAY_V[] = {0x4b00, 0x701c, 0x4b00, 0x701c, 0x2352, 0x4a00, 0x5cd3, 0x2b01, 0xd000, 0x4b00, 0x0000, 0x0000, 0x2800, 0xd100, 0x4b00, 0x0000, 0x0000, 0x0023, 0x2800, 0xd100, 0x4b00, 0x781b, 0x4a00, 0x7013, 0xe000, 0x4b00, 0x701c, 0x4b00, 0x701c, 0x2352, 0x4a00, 0x5cd3, 0x2b01, 0xd100, 0xe000, 0x4b00, 0x0000, 0x0000, 0x2800, 0xd000, 0xe000, 0x4b00, 0x0000, 0x0000, 0x2800, 0xd000, 0x4b00, 0x701c, 0x4b00, 0x701c, 0x4b00, 0x0000, 0x0000};
static const uint16_t AWAY_M[] = {0xff00, 0xffff, 0xff00, 0xffff, 0xffff, 0xff00, 0xffff, 0xffff, 0xff00, 0xff00, 0x0000, 0x0000, 0xffff, 0xff00, 0xff00, 0x0000, 0x0000, 0xffff, 0xffff, 0xff00, 0xff00, 0xffff, 0xff00, 0xffff, 0xf800, 0xff00, 0xffff, 0xff00, 0xffff, 0xffff, 0xff00, 0xffff, 0xffff, 0xff00, 0xf800, 0xff00, 0x0000, 0x0000, 0xffff, 0xff00, 0xf800, 0xff00, 0x0000, 0x0000, 0xffff, 0xff00, 0xff00, 0xffff, 0xff00, 0xffff, 0xff00, 0x0000, 0x0000};
static uint32_t s_away_ret[3];
static uint32_t s_home_byte;                     /* RAM byte that is 1 while the home room is on screen, 0 = not found */
static uint16_t fhw(const uint8_t *const blk[128], uint32_t a)
{
    const uint8_t *b = blk[a >> 16];
    return b ? (uint16_t)(b[a & 0xFFFF] | b[(a & 0xFFFF) + 1] << 8) : 0xFFFF;
}
static void find_away(const uint8_t *const blk[128])
{
    s_away_ret[0] = s_away_ret[1] = s_away_ret[2] = 0; s_home_byte = 0;
    const int n = (int)(sizeof AWAY_V / sizeof AWAY_V[0]);
    for (uint32_t a = 0x100000; a < 0x200000; a += 2) {
        if ((fhw(blk, a) & AWAY_M[0]) != AWAY_V[0]) continue;
        int k = 1;
        while (k < n && (fhw(blk, a + 2u * (uint32_t)k) & AWAY_M[k]) == AWAY_V[k]) k++;
        if (k < n) continue;
        s_away_ret[0] = 0x20000000u + a + 0x23; s_away_ret[1] = 0x20000000u + a + 0x59;
        /* CONNECTION (4th icon, the game's case 3; the owner's snapshots in its menu, "TAMAGOTCHI DOWNLOAD APP" and
         * "PLEASE PLACE YOUR DEVICES..." all sit in the call at case-5 start - 0x32): "ldr r3; bl; movs r3,r4;
         * cmp r0,#0; bne; ldr r3; ldrb r3,[r3]" - its return is 0x2d before the outing case (all three On ROMs) */
        uint32_t c = a - 0x34;
        if ((fhw(blk, c) & 0xff00) == 0x4b00 && (fhw(blk, c + 2) & 0xf800) == 0xf000 && fhw(blk, c + 6) == 0x0023
            && fhw(blk, c + 8) == 0x2800 && fhw(blk, c + 10) == 0xd101 && fhw(blk, c + 14) == 0x781b)
            s_away_ret[2] = 0x20000000u + a - 0x2d;
        /* The home-room byte (2026-12-06): the outing case starts by loading its address ("ldr r3, [pc, #n]" 4 bytes
         * in). On D75F (all three), Meets Magic D7C6, Fantasy / Pastel / Sweets D74B, Sanrio D7C7, Some D833 -
         * checked against the literal pools of all nine ROMs on the Mac. */
        uint16_t ld = fhw(blk, a + 4);
        if ((ld & 0xF800) == 0x4800) {
            uint32_t lit = ((a + 8) & ~3u) + (ld & 0xFFu) * 4u;
            uint32_t w = (uint32_t)fhw(blk, lit) | (uint32_t)fhw(blk, lit + 2) << 16;
            if (w >= 0xF8000000u && w < 0xF8000000u + T18_SRAM_SIZE) s_home_byte = w;
        }
        ESP_LOGI(TAG, "Meets/On: outing calls at %08lx / %08lx, connection %08lx, home-room byte %08lx", (unsigned long)s_away_ret[0],
                 (unsigned long)s_away_ret[1], (unsigned long)s_away_ret[2], (unsigned long)s_home_byte);
        return;
    }
    ESP_LOGI(TAG, "Meets/On: outing menu not found (no away detection)");
}
uint32_t t18g_home_byte(void) { return s_home_byte; }
int t18g_away(void)
{
    if (!s_away_ret[0] || !t18_sram) return -1;
    for (uint32_t o = 0x17800; o < 0x17A00; o += 4) {     /* the main loop's frames (the stack's top part) */
        uint32_t w; memcpy(&w, t18_sram + o, 4);
        if (w == s_away_ret[0] || w == s_away_ret[1] || (s_away_ret[2] && w == s_away_ret[2])) return 1;
    }
    return 0;
}

int t18g_ram_rd(uint32_t a) { a -= 0xF8000000u; return t18_sram && a < T18_SRAM_SIZE ? t18_sram[a] : -1; }

/* DLC (dlc.c): bytes put straight into the flash (not flash programming: the slot was filled with 0xFF first). The
 * native-code translator and the polling memo are told, like after the game's own writes. */
extern uint32_t t18_flash_gen, t18_flash_wm[4], t18_flash_wn;
static void flash_told(uint32_t a, uint32_t n)
{
    for (uint32_t b = a >> 16; b <= ((a + n - 1u) >> 16) && b < 128u; b++) t18_flash_wm[b >> 5] |= 1u << (b & 31);
    t18_flash_wn++; t18_flash_gen++; s_written = true;
}
void t18g_flash_put(uint32_t a, const uint8_t *d, uint32_t n)
{
    a &= 0x7FFFFF;
    if (!n) return;
    for (uint32_t i = 0; i < n; i++) { uint8_t *p = cow((a + i) >> 16); if (p) p[(a + i) & 0xFFFF] = d[i]; }
    flash_told(a, n);
}
void t18g_flash_fill(uint32_t a, uint8_t v, uint32_t n)
{
    a &= 0x7FFFFF;
    if (!n) return;
    for (uint32_t i = 0; i < n; i++) { uint8_t *p = cow((a + i) >> 16); if (p) p[(a + i) & 0xFFFF] = v; }
    flash_told(a, n);
}

static uint32_t fnv(const uint8_t *p, uint32_t n, uint32_t h) { while (n--) { h ^= *p++; h *= 16777619u; } return h; }

bool t18g_is_rom(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size != 0x800000) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char m[4] = { 0 };
    size_t n = fread(m, 1, 4, f);
    fclose(f);
    return n == 4 && !memcmp(m, "SPII", 4);
}

/* Label colour numbers (Paramix T18_RAW_LABEL): a label routine writes colour table numbers into the picture first
 * (a dark blue box behind a name / after key presses) and the real colours later. Those pixels keep what was shown
 * until the label routine has been quiet for ~5 s. Its store is found in the firmware's RAM code: a call (bl), then
 * "strh r0,[r5]; adds r6,#1". */
extern uint32_t t18_raw_pc;
extern volatile uint32_t t18_raw_n, t18_raw_lo, t18_raw_hi;
extern uint16_t t18_raw_v[4];
static uint32_t s_raw_seen; static uint64_t s_raw_t, s_raw_look;
static void raw_find(void)
{
    for (uint32_t o = 4; o + 4 <= T18_SRAM_SIZE; o += 2) {
        const uint16_t *p = (const uint16_t *)(t18_sram + o);
        if (p[0] == 0x8028u && p[1] == 0x3601u && (p[-2] & 0xF800u) == 0xF000u && (p[-1] & 0xF800u) == 0xF800u) {
            t18_raw_pc = 0xF8000000u + o;
            ESP_LOGI(TAG, "T18: label routine at 0x%08lx", (unsigned long)t18_raw_pc);
            return;
        }
    }
}
static int s_draw_mode = 2;
static uint32_t s_fill_seen;                       /* t18_hle_done at the last picture taken */
static uint64_t s_pic_cyc;                         /* when the last picture was taken (master ticks) */
static uint16_t *s_probe;
static uint32_t s_probe_src, s_probe_len;
static uint64_t s_probe_due;
static bool s_probe_valid;
static unsigned s_native_rate = 40;
static void frame_probe_reset(void) { s_probe_valid = false; s_probe_due = 0; }
void t18g_set_native_rate(unsigned hz)
{
    if (hz != 40 && hz != 50 && hz != 60) hz = 40;
    if (s_native_rate != hz) { s_native_rate = hz; frame_probe_reset(); }
}
void t18g_set_draw_mode(int mode) { extern uint32_t t18_pres_hz; if (s_draw_mode != mode) frame_probe_reset(); s_draw_mode = mode; t18_pres_hz = mode == 0 || (mode == 2 && s_probe) ? 60u : 30u; }
static uint32_t s_lcd_src, s_lcd_len;               /* the LCD controller's picture (latest refresh) */
static void capture(uint32_t src, uint32_t len);
static void present(void *u, uint32_t src, uint32_t len)
{
    (void)u;
    if (!s_pic) return;
    /* With T18_PRES_PARA this runs on every refresh of the game's LCD controller (max 30/s). AUTHENTIC: every refresh.
     * BALANCED: not while the native fill is in the middle of a full-screen redraw (t18_hle_busy). SMOOTH (2026-12-02):
     * taken in t18g_run_us when the game waits for its next frame (all drawing done: no half-drawn sprites or label
     * boxes); here only when the game has not waited for 120 ms (a scene that never waits), with the BALANCED rule. */
    int t18_hle_busy(void);
    if (s_lcd_src != src || s_lcd_len != len) frame_probe_reset();
    s_lcd_src = src; s_lcd_len = len;
    if (s_probe && s_draw_mode >= 2) return;
    /* (2026-12-03, owner: the real On never shows half-drawn pictures) no picture in the middle of a full-screen redraw in
     * any mode; AUTHENTIC = every refresh otherwise, up to 60 a second like the real panel */
    if (t18_hle_busy()) return;                              /* mid-redraw */
    if (s_draw_mode >= 2 && tg18_cycles(T) - s_pic_cyc < (uint64_t)T18G_HZ * 12 / 100) return;
    capture(src, len);
}
static void capture(uint32_t src, uint32_t len)
{
    s_pic_cyc = tg18_cycles(T);
    uint32_t o = src - 0xF8000000u;
    if (len > T18G_W * T18G_H * 2) len = T18G_W * T18G_H * 2;
    if (o >= T18_SRAM_SIZE || T18_SRAM_SIZE - o < len) return;
    const uint16_t *g = (const uint16_t *)(t18_sram + o);
    uint32_t n = len / 2, r0 = 1, r1 = 0;           /* pixel range that may hold label numbers */
    if (t18_raw_n) {
        uint64_t now = tg18_cycles(T);
        if (t18_raw_n != s_raw_seen) { s_raw_seen = t18_raw_n; s_raw_t = now; }
        if (now - s_raw_t > (uint64_t)T18G_HZ * 5) { t18_raw_n = 0; s_raw_seen = 0; memset(t18_raw_v, 0, sizeof t18_raw_v); }
        else if (t18_raw_lo >= src && t18_raw_lo < src + len) { r0 = (t18_raw_lo - src) / 2 & ~127u; r1 = ((t18_raw_hi - src) / 2 | 127u) + 1; if (r1 > n) r1 = n; }
    }
    if (r0 >= r1) memcpy(s_pic, g, len);
    else {
        memcpy(s_pic, g, r0 * 2);
        for (uint32_t i = r0; i < r1; i++) {
            uint16_t v = g[i];
            if (v && (v == t18_raw_v[0] || v == t18_raw_v[1] || v == t18_raw_v[2] || v == t18_raw_v[3])) continue;   /* keep the old pixel */
            s_pic[i] = v;
        }
        memcpy(s_pic + r1, g + r1, (n - r1) * 2);
    }
    s_pic_new = true;
}
/* (2026-12-03, menus scrolled with visible delays: redraws back to back, every refresh fell in the middle of one and was
 * skipped) a full redraw just finished: AUTHENTIC / BALANCED take it now (at most 60 / 30 a second) */
/* Frame14 + NativeTiming24-26: compare a candidate after 6 ms of guest
 * stability. The settling interval overlaps, not adds to, the selected ceiling.
 * No publication during an unfinished native fill. */
static void frame_probe(void)
{
    int t18_hle_busy(void);
    if (!T || !s_probe || !s_pic || !s_lcd_src || s_draw_mode < 2) return;
    if (t18_hle_busy()) { frame_probe_reset(); return; }
    const uint64_t now = tg18_cycles(T);
    const uint64_t period = (uint64_t)T18G_HZ / s_native_rate;
    const uint64_t settle = (uint64_t)T18G_HZ * 6u / 1000u;
    const uint64_t age = now - s_pic_cyc;
    if (age < period - settle || now < s_probe_due) return;
    const uint32_t off = s_lcd_src - 0xF8000000u;
    const uint32_t max = T18G_W * T18G_H * 2u;
    const uint32_t len = s_lcd_len < max ? s_lcd_len : max;
    if (!len || (len & 1u) || off >= T18_SRAM_SIZE || len > T18_SRAM_SIZE - off) {
        frame_probe_reset(); return;
    }
    const uint8_t *g = t18_sram + off;
    if (!s_probe_valid && !t18_raw_n && len == max && memcmp(s_pic, g, len) == 0) {
        if (age < period) { s_probe_due = s_pic_cyc + period; return; }
        s_pic_cyc = now; s_pic_new = true; return; /* retains wake counter */
    }
    if (s_probe_valid && s_probe_src == s_lcd_src && s_probe_len == len && memcmp(s_probe, g, len) == 0) {
        if (age < period) { s_probe_due = s_pic_cyc + period; return; }
        /* Room17 ownership swap: safe only for full raw-label-free images. */
        if (!t18_raw_n && len == max) {
            uint16_t *p = s_pic; s_pic = s_probe; s_probe = p;
            s_pic_cyc = now; s_pic_new = true;
        } else capture(s_lcd_src, s_lcd_len);
        frame_probe_reset(); return;
    }
    memcpy(s_probe, g, len);
    s_probe_src = s_lcd_src; s_probe_len = len; s_probe_valid = true;
    s_probe_due = now + settle;
}
static void fill_done_cb(void)
{
    if (!T || !s_pic || !s_lcd_src || s_draw_mode >= 2) return;
    if (tg18_cycles(T) - s_pic_cyc < (uint64_t)T18G_HZ / (s_draw_mode == 0 ? 60u : 30u)) return;
    capture(s_lcd_src, s_lcd_len);
}
static void rtc_set_cb(void *t) { (void)t; s_clock_set = true; }

uint32_t t18g_state_bytes(void) { return tg18_struct_size(); }

/* The game's Param block (the pet's data) in the guest SRAM, found like Paramix Studio does it (emu.js t18Param,
 * GPL-3.0): the literal pool of DispYobidashiIconInit holds the block's address right before the address of its debug
 * text. All three On ROMs: 0xF800D864. 0 = not found. */
static uint32_t s_param;
static uint32_t find_param(const uint8_t *const blk[128])
{
    static const char PAT[] = "DispYobidashiIconInit() pYobi";
    const size_t PL = sizeof PAT - 1;
    uint32_t s = 0;
    for (int b = 0; b < 64 && !s; b++) {                  /* first 4 MB (the text sits near 1.7 MB) */
        if (!blk[b]) continue;
        const uint8_t *m = memmem(blk[b], 0x10000, PAT, PL);
        if (m) s = (uint32_t)b << 16 | (uint32_t)(m - blk[b]);
    }
    if (!s) return 0;
    while (s > 0 && t18_flash_rd(s - 1) != 0) s--;        /* the start of the text */
    const uint32_t want = 0x20000000u + s;
    for (int b = 0; b < 64; b++) {
        if (!blk[b]) continue;
        const uint32_t *w = (const uint32_t *)blk[b];
        for (int i = 0; i < 0x4000; i++) if (w[i] == want) {
            uint32_t at = (uint32_t)b << 16 | (uint32_t)i * 4;
            if (at < 4) continue;
            uint32_t v = t18_flash_rd(at - 4) | t18_flash_rd(at - 3) << 8 | t18_flash_rd(at - 2) << 16 | (uint32_t)t18_flash_rd(at - 1) << 24;
            return v >= 0xF800C000u && v <= 0xF800F000u ? v : 0;
        }
    }
    return 0;
}
uint32_t t18g_param_addr(void) { return s_param; }
int t18g_param_rd(uint32_t off, int n)
{
    if (!s_param || !t18_sram) return -1;
    uint32_t v = 0, a = s_param - 0xF8000000u + off;
    for (int i = 0; i < n; i++) v |= t18_sram_rd(a + (uint32_t)i, 1) << (8 * i);
    return (int)v;
}
void t18g_param_wr(uint32_t off, uint32_t v, int n)
{
    if (!s_param || !t18_sram) return;
    uint32_t a = s_param - 0xF8000000u + off;
    for (int i = 0; i < n; i++) t18_sram_wr(a + (uint32_t)i, (v >> (8 * i)) & 0xFFu, 1);
}

bool t18g_open(const uint8_t *const blk[128], void *state_mem)
{
    { void t18_idle_reset(void), t18_memo_reset(void); t18_idle_reset(); t18_memo_reset(); }
    t18g_close();
    for (int b = 0; b < 128; b++) { s_orig[b] = blk[b]; s_cow[b] = NULL; t18_fblk[b] = blk[b]; }
    s_rom_fp = blk[0] ? fnv(blk[0], 0x10000, 2166136261u) : 0;
    t18_sram = heap_caps_calloc(1, T18_SRAM_SIZE, MALLOC_CAP_SPIRAM);
    s_pic = heap_caps_calloc(T18G_W * T18G_H, 2, MALLOC_CAP_SPIRAM);
    s_state_own = state_mem == NULL;
    T = state_mem ? state_mem : heap_caps_calloc(1, tg18_struct_size(), MALLOC_CAP_SPIRAM);
    if (!t18_sram || !s_pic || !T) { ESP_LOGE(TAG, "T18: out of memory"); t18g_close(); return false; }
    s_probe = heap_caps_malloc(T18G_W * T18G_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    frame_probe_reset();
    ESP_LOGI(TAG, "[R02] Frame14 stable probe %s", s_probe ? "ON" : "fallback (PSRAM)");
    tg18_init(T, blk[0] ? blk[0] : (const uint8_t *)"", 0x800000);   /* its address searches read through t18_fblk */
    s_param = find_param(blk);
    find_away(blk);
    tg18_set_param_addr(T, s_param);
    ESP_LOGI(TAG, "Meets/On: pet data at %08lx", (unsigned long)s_param);
    tg18_set_present(T, present, NULL);
    { extern void (*t18_hle_done_fn)(void); t18_hle_done_fn = fill_done_cb; }
    tg18_set_rtc_cb(T, rtc_set_cb);
    extern uint32_t t18_hle_pc;
    t18_hle_pc = 1u;                                  /* look for the picture fill again (another ROM) */
    t18_raw_pc = 1u; t18_raw_n = 0; memset(t18_raw_v, 0, sizeof t18_raw_v); s_raw_seen = 0; s_raw_look = 0; s_lcd_src = 0; s_pic_cyc = 0;
    tg18_set_cpu_k(T, 4);
    s_hle_look = 0; s_pic_new = false; s_clock_set = false; s_written = false;
    return true;
}

void t18g_close(void)
{
    { extern void (*t18_hle_done_fn)(void); t18_hle_done_fn = NULL; }
    if (T && s_state_own) free(T);
    T = NULL;
    for (int b = 0; b < 128; b++) { free(s_cow[b]); s_cow[b] = NULL; s_orig[b] = NULL; t18_fblk[b] = NULL; }
    free(t18_sram); t18_sram = NULL;
    free(s_pic); s_pic = NULL;
    free(s_probe); s_probe = NULL; frame_probe_reset();
    free(s_snap); s_snap = NULL; s_snap_len = 0;
}

void t18g_reset(void) { if (T) { frame_probe_reset(); s_lcd_src = 0; s_pic_cyc = 0; s_pic_new = false; tg18_reset(T); extern uint32_t t18_hle_pc; t18_hle_pc = 1u; s_hle_look = 0; t18_raw_pc = 1u; t18_raw_n = 0; s_raw_look = 0; } }

void t18g_run_us(uint32_t us, int mask)
{
    if (!T) return;
    extern uint32_t t18_hle_pc;
    int t18_hle_find(void);
    /* the firmware's picture fill runs natively once found (it copies it into its RAM after start-up) */
    if (t18_hle_pc == 1u && tg18_cycles(T) >= s_hle_look) { s_hle_look = tg18_cycles(T) + T18G_HZ / 2; if (t18_hle_find()) ESP_LOGI(TAG, "T18: native picture fill at 0x%08lx", (unsigned long)t18_hle_pc); }
    if (t18_raw_pc == 1u && tg18_cycles(T) >= s_raw_look) { s_raw_look = tg18_cycles(T) + T18G_HZ; raw_find(); }
    tg18_set_buttons(T, mask);
    uint64_t i0 = s_draw_mode >= 2 && !s_probe ? tg18_cpu(T)->idle_cycles : 0;
    tg18_run_us(T, us);
    /* SMOOTH: the picture when the game waits (>= 25% of this step idle), at most ~30 per second */
    if (s_probe && s_draw_mode >= 2) frame_probe();
    else if (s_draw_mode >= 2 && s_lcd_src && s_pic && (tg18_cpu(T)->idle_cycles - i0) * 4 > (uint64_t)us * (T18G_HZ / 1000000u)
        && tg18_cycles(T) - s_pic_cyc >= (uint64_t)T18G_HZ / 31) capture(s_lcd_src, s_lcd_len);
}
/* the toy's Bluetooth (t18_ble.c): the core's radio module side (T18_LINK in components/t18_core) */
void tg18_ble_connect(tg18_t *t, int on);
int tg18_ble_from_phone(tg18_t *t, const uint8_t *d, int n);
int tg18_ble_discoverable(tg18_t *t);
void t18g_ble_connect(int on) { if (T) tg18_ble_connect(T, on); }
int t18g_ble_from_phone(const uint8_t *d, int n) { return T ? tg18_ble_from_phone(T, d, n) : 1; }
int t18g_ble_discoverable(void) { return T ? tg18_ble_discoverable(T) : 0; }
uint64_t t18g_cycles(void) { return T ? tg18_cycles(T) : 0; }
uint64_t t18g_idle_ticks(void) { return T ? tg18_cpu(T)->idle_cycles : 0; }
uint32_t t18g_tone_hz(void) { return T ? tg18_tone_hz(T) : 0; }
bool t18g_screen_on(void) { return T && tg18_power(T) && tg18_backlight(T) > 0; }
bool t18g_take_picture(uint16_t *dst)
{
    if (!s_pic_new || !s_pic) return false;
    s_pic_new = false;
    memcpy(dst, s_pic, T18G_W * T18G_H * 2);
    return true;
}
void t18g_set_cpu_k(int k) { if (T) tg18_set_cpu_k(T, k); }
void t18g_set_time(int y, int mo, int d, int h, int mi, int s) { if (T) tg18_set_time(T, y, mo, d, h, mi, s); }
bool t18g_clock_was_set(void) { bool r = s_clock_set; s_clock_set = false; return r; }
bool t18g_flash_written(void) { bool r = s_written; s_written = false; return r; }
uint32_t t18g_flash_blocks(void) { uint32_t n = 0; for (int b = 0; b < 128; b++) n += s_cow[b] != NULL; return n; }

/* ---- saves ---- */
typedef struct { uint32_t magic, ver, rom_fp, state_len, sram_len, nsec; } SavHdr;

static bool sec_changed(uint32_t b, uint32_t s)
{
    const uint8_t *now = s_cow[b] + s * SEC, *orig = s_orig[b] ? s_orig[b] + s * SEC : NULL;
    if (orig) return memcmp(now, orig, SEC) != 0;
    for (uint32_t i = 0; i < SEC; i += 4) if (*(const uint32_t *)(now + i) != 0xFFFFFFFFu) return true;
    return false;
}

bool t18g_snapshot(void)
{
    if (!T) return false;
    uint32_t nsec = 0;
    for (uint32_t b = 0; b < 128; b++) if (s_cow[b]) for (uint32_t s = 0; s < 16; s++) nsec += sec_changed(b, s);
    uint32_t st = tg18_state_size(T);
    uint32_t len = sizeof(SavHdr) + st + T18_SRAM_SIZE + nsec * (4 + SEC);
    free(s_snap); s_snap = heap_caps_malloc(len, MALLOC_CAP_SPIRAM); s_snap_len = 0;
    if (!s_snap) { ESP_LOGE(TAG, "T18: no PSRAM for a save (%lu bytes)", (unsigned long)len); return false; }
    SavHdr h = { SAV_MAGIC, SAV_VER, s_rom_fp, st, T18_SRAM_SIZE, nsec };
    uint8_t *p = s_snap;
    memcpy(p, &h, sizeof h); p += sizeof h;
    tg18_save_state(T, p, st); p += st;
    memcpy(p, t18_sram, T18_SRAM_SIZE); p += T18_SRAM_SIZE;
    for (uint32_t b = 0; b < 128; b++) if (s_cow[b])
        for (uint32_t s = 0; s < 16; s++) if (sec_changed(b, s)) {
            uint32_t idx = b * 16 + s;
            memcpy(p, &idx, 4); memcpy(p + 4, s_cow[b] + s * SEC, SEC); p += 4 + SEC;
        }
    s_snap_len = len;
    return true;
}

bool t18g_write_snapshot(const char *path)
{
    if (!s_snap || !s_snap_len) return false;
    char tmp[200]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { ESP_LOGE(TAG, "T18: cannot write %s", tmp); return false; }
    bool ok = fwrite(s_snap, 1, s_snap_len, f) == s_snap_len;
    ok = fclose(f) == 0 && ok;
    if (ok) { remove(path); ok = rename(tmp, path) == 0; }
    if (ok) ESP_LOGI(TAG, "T18: saved %s (%lu KB, %lu changed flash sectors)", path, (unsigned long)(s_snap_len / 1024),
                     (unsigned long)((SavHdr *)s_snap)->nsec);
    else { ESP_LOGE(TAG, "T18: save %s failed", path); remove(tmp); }
    free(s_snap); s_snap = NULL; s_snap_len = 0;
    return ok;
}

bool t18g_load(const char *path)
{
    if (!T) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    SavHdr h;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == SAV_MAGIC && h.ver == SAV_VER && h.sram_len == T18_SRAM_SIZE
              && h.state_len == tg18_state_size(T) && h.nsec <= 128 * 16;
    if (ok && h.rom_fp != s_rom_fp) { ESP_LOGW(TAG, "T18: %s belongs to another ROM - not loaded", path); ok = false; }
    uint8_t *st = ok ? heap_caps_malloc(h.state_len, MALLOC_CAP_SPIRAM) : NULL;
    if (ok) ok = st && fread(st, 1, h.state_len, f) == h.state_len;
    /* read everything before changing anything: a short file leaves the fresh start as it is */
    uint8_t *ram = ok ? heap_caps_malloc(T18_SRAM_SIZE, MALLOC_CAP_SPIRAM) : NULL;
    if (ok) ok = ram && fread(ram, 1, T18_SRAM_SIZE, f) == T18_SRAM_SIZE;
    uint8_t *secs = ok && h.nsec ? heap_caps_malloc((size_t)h.nsec * (4 + SEC), MALLOC_CAP_SPIRAM) : NULL;
    if (ok && h.nsec) ok = secs && fread(secs, 4 + SEC, h.nsec, f) == h.nsec;
    fclose(f);
    if (ok && tg18_load_state(T, st, h.state_len) != 0) ok = false;
    if (ok) {
        memcpy(t18_sram, ram, T18_SRAM_SIZE);
        for (uint32_t i = 0; i < h.nsec && ok; i++) {
            uint32_t idx; memcpy(&idx, secs + i * (4 + SEC), 4);
            if (idx >= 128 * 16) { ok = false; break; }
            uint8_t *p = cow(idx / 16);
            if (!p) { ok = false; break; }
            memcpy(p + (idx % 16) * SEC, secs + i * (4 + SEC) + 4, SEC);
        }
        ESP_LOGI(TAG, "T18: loaded %s (%lu changed flash sectors)%s", path, (unsigned long)h.nsec, ok ? "" : " - FAILED");
    } else ESP_LOGW(TAG, "T18: %s could not be read - fresh start", path);
    free(st); free(ram); free(secs);
    if (!ok) {                                         /* half applied: back to a clean power-on */
        const uint8_t *blk[128]; for (int b = 0; b < 128; b++) blk[b] = s_orig[b];
        void *mem = s_state_own ? NULL : T;
        if (!t18g_open(blk, mem)) ESP_LOGE(TAG, "[R02] T18 reopen after load failure failed");
    }
    s_pic_new = false;
    return ok;
}
