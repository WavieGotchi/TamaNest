/* Memory map, based on tamaemu mem.c. ROM reads directly from the Paradise flash,
 * written sectors are kept as a copy in RAM. */
#include "tc.h"
#include "esp_attr.h"
#define DEV const DeviceProfile *dev = &e->dev
#define FLASH_BUSY_READS 3

/* Sector for a ROM offset (top 64 KB: 8 KB sectors, otherwise 64 KB). */
static void sector_of(Emu *e, uint32_t off, uint32_t *base, uint32_t *size)
{
    DEV;
    if (dev->flash_top_boot && off >= dev->rom_size - 0x10000) { *base = off & ~0x1FFFu; *size = 0x2000; }
    else if (!dev->flash_top_boot && off < 0x10000)          { *base = off & ~0x1FFFu; *size = 0x2000; }
    else                                                      { *base = off & ~0xFFFFu; *size = 0x10000; }
}

/* Pointer to the current byte (overlay or original). Erased
 * blocks read 0xFF. */
static const uint8_t rom_ff[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
/* Spare pages (2026-12-09): one 8 KB buffer per changed part, given by the device as the game needs them
 * (was one 1 MB pool at e->pg_base: a P's English patch needs ~144 pages, the pool had 128).
 * (2026-12-21) indexed by the part itself (8 KB part of the 8 MB flash, 0..1023), not by a page number in pg_map: one
 * byte held at most 252 numbers, and a P's with the English patches plus VDPs needed more (owner's test: page store full
 * with 2.3 MB of PSRAM free). pg_map now only says ROM (0xFE) / erased (0xFF) / own page (anything else). */
EXT_RAM_BSS_ATTR uint8_t *tc_pg_page[1024];       /* (TamaNest: PSRAM, only read on the slow path / window set-up) */
/* Start of the stored 8 KB part (0 = erased). */
static inline const uint8_t *rom_chunk(Emu *e, uint32_t base)
{
    uint32_t b = (base >> 16) & 127u;
    if ((e->pg_blk[b >> 5] >> (b & 31u)) & 1u) {
        uint8_t k = e->pg_map[(base >> 13) & 1023u];
        if (k == 0xFEu) { const uint8_t *p = e->rom_src[b]; return p ? p + (base & 0xE000u) : 0; }   /* unchanged part: the ROM (2026-11-23) */
        return k == 0xFFu ? 0 : tc_pg_page[(base >> 13) & 1023u];
    }
    const uint8_t *p = e->rom_src[b];
    return p ? p + (base & 0xE000u) : 0;
}
#ifdef TC_LZ
/* 1.7.3 GUEST_LZ: cold blocks of the firmware packed in 1 KB parts (LZ4 blocks, written by the Studio). A part the guest
 * reads is unpacked into one of two 1 KB buffers in the RAM at 0x20000400 (free there: 0x20000000..0x400 belongs to the
 * boot, the mailboxes are at 0x20000FC0). Table: 128 u32 offsets of the block's part list (0 = not packed), per block
 * 65 u32 starts (same start as the next one = erased part, 1024 bytes = stored as is). Written parts (spare pages) win. */
const uint8_t *tc_lz_tab;
uint32_t tc_lz_gone[4];                    /* packed blocks the guest erased: they read empty */
#define LZ_RAM ((uint8_t *)0x20000400u)
static uint32_t lz_tag[2], lz_rr;           /* part number + 1 in each buffer (0 = empty) */
static uint32_t lz_n(const uint8_t **ps, uint32_t n)
{
    if (n == 15u) { uint32_t x; do { x = *(*ps)++; n += x; } while (x == 255u); }
    return n;
}
__attribute__((noinline, minsize)) static void lz_dec(uint8_t *d, const uint8_t *s)
{
    uint8_t *end = d + 0x400u;
    for (;;) {
        uint32_t t = *s++, n = lz_n(&s, t >> 4);
        while (n-- && d < end) *d++ = *s++;
        if (d >= end) return;
        const uint8_t *m = d - ((uint32_t)s[0] | ((uint32_t)s[1] << 8)); s += 2;
        n = lz_n(&s, t & 15u) + 4u;
        while (n-- && d < end) *d++ = *m++;
    }
}
/* the 1 KB part at ROM offset off, unpacked (0 = the block is not packed) */
__attribute__((noinline, minsize)) static const uint8_t *lz_part(uint32_t off)
{
    uint32_t b = (off >> 16) & 127u, tag = (off >> 10) + 1u;
    const uint32_t *t = (const uint32_t *)tc_lz_tab;
    if (!t || ((tc_lz_gone[b >> 5] >> (b & 31u)) & 1u) || !t[b]) return 0;
    for (uint32_t k = 0; k < 2u; k++) if (lz_tag[k] == tag) return LZ_RAM + (k << 10);
    const uint32_t *l = (const uint32_t *)(tc_lz_tab + t[b]) + ((off >> 10) & 63u);
    uint32_t a = l[0], z = l[1], i = lz_rr; lz_rr ^= 1u;
    uint8_t *d = LZ_RAM + (i << 10);
    if (z == a) memset(d, 0xFF, 0x400u);
    else if (z - a >= 0x400u) memcpy(d, tc_lz_tab + a, 0x400u);
    else lz_dec(d, tc_lz_tab + a);
    lz_tag[i] = tag;
    return d;
}
/* an 8 KB copy for a written sector (0 = the block is not packed) */
__attribute__((noinline, minsize)) static int lz_fill(uint8_t *d, uint32_t base)
{
    if (!lz_part(base)) return 0;
    for (uint32_t k = 0; k < OVL_SIZE; k += 0x400u) memcpy(d + k, lz_part(base + k), 0x400u);
    return 1;
}
#endif
static inline const uint8_t *rom_src_ptr(Emu *e, uint32_t off)
{
    uint32_t b = (off >> 16) & 127u;
    if ((e->pg_blk[b >> 5] >> (b & 31u)) & 1u) {
        const uint8_t *c = rom_chunk(e, off & ~0x1FFFu);
#ifdef TC_LZ
        if (!c) { const uint8_t *z = lz_part(off); if (z) return z + (off & 0x3FFu); }
#endif
        return c ? c + (off & 0x1FFFu) : rom_ff;
    }
    const uint8_t *p = e->rom_src[b];
    return p ? p + (off & 0xFFFFu) : rom_ff;
}
/* Slow path: parameter block, written copies, spare pages, erased blocks. */
/* (diagnostics 2026-12-06) ESP time between peripheral ticks, charged to the guest pc at the tick (32-byte buckets) */
uint32_t tc_dg_h; uint32_t tc_dg_k[256]; uint64_t tc_dg_v[256]; uint32_t tc_dg_c[256];
void tc_dg_pc_add(uint32_t pc, uint32_t h)
{
    uint32_t k = (pc >> 5) | 0x80000000u, i = (k * 2654435761u) >> 24;
    for (int n = 0; n < 256; n++, i = (i + 1) & 255) {
        if (tc_dg_k[i] == k) { tc_dg_v[i] += h; tc_dg_c[i]++; return; }
        if (!tc_dg_k[i]) { tc_dg_k[i] = k; tc_dg_v[i] = h; tc_dg_c[i] = 1; return; }
    }
}
uint32_t tc_dg_slow, tc_dg_blk[128];
uint32_t tc_side_last;               /* (diagnostics 2026-12-06) ROM reads through the slow path, per 64 KB block */
/* (TamaNest 2026-12-23) a free slot has base 0xFFFFFFFF, and "off - base < OVL_SIZE" then holds for off 0..0x1FFE
 * (off + 1 wraps round): with a slot freed in front of the real one, the first 8 KB of the flash were read from and
 * written to the free slot, one byte out, while code was fetched from the real part (tc_fetch_window matches exactly).
 * P's copies a downloaded game (and the VDP loader) there before running it: DLC games / VDPs froze. Free slots never match. */
static inline bool ovl_hit(const Emu *e, int i, uint32_t off) { return e->ovl.base[i] != 0xFFFFFFFFu && off - e->ovl.base[i] < OVL_SIZE; }
__attribute__((noinline)) static const uint8_t *rom_slow(Emu *e, uint32_t off)
{
    tc_dg_slow++; tc_dg_blk[(off >> 16) & 127u]++;
    for (int i = 0; i < e->ovl.n; i++)
        if (ovl_hit(e, i, off)) return e->ovl.mem[i] + (off - e->ovl.base[i]);
    return rom_src_ptr(e, off);
}
/* rom_blk is set only for blocks without written copies (see tc_blk_update). */
static inline const uint8_t *rom_ptr(Emu *e, uint32_t off)
{
    const uint8_t *b = e->rom_blk[(off >> 16) & 127u];
    return b ? b + (off & 0xFFFFu) : rom_slow(e, off);
}

/* Export (main.c): n bytes of the flash from offset off as the game sees it now - the original ROM with
 * everything the game has written to it (overlay sectors and spare pages). No side effects. */
void tc_rom_export(Emu *e, uint32_t off, uint8_t *dst, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) dst[i] = *rom_ptr(e, off + i);
}

/* Get a writable copy of the sector (create it if needed). Only
 * 8 KB sectors fit in a slot; writes to larger sectors are lost. */
int (*tc_ovl_evict)(Emu *e);
#ifdef TC_LZ
__attribute__((noinline, minsize))   /* 1.7.3: room for the unpacking (only when the guest writes its flash) */
#endif
static uint8_t *rom_wptr(Emu *e, uint32_t off)
{
    for (int i = 0; i < e->ovl.n; i++)
        if (ovl_hit(e, i, off)) return e->ovl.mem[i] + (off - e->ovl.base[i]);
    uint32_t base, size; sector_of(e, off, &base, &size);
    if (size > OVL_SIZE) {
        /* 64 KB sector: kept in 8 KB parts like the parameter sectors (v0.9.2). Before, these
         * writes were lost and the guest could hang or crash (for example when buying an item). */
        if (!tc_big_erase) { e->flash_lost_writes++; return 0; }
        base = off & ~(OVL_SIZE - 1u);
        /* (TamaNest 2026-12-19) straight into a spare page: with only 8 overlay slots, a save spread over more parts
         * (4U item and card saves) moved a part out to a page (8 KB compare + 2 x 8 KB copy) on almost every write. */
        if (tc_pg_wptr) { uint8_t *pg = tc_pg_wptr(e, base); if (pg) return pg + (off - base); }
    }
    for (int pass = 0; pass < 2; pass++) {
    if (pass && !(tc_ovl_evict && tc_ovl_evict(e))) break;
    for (int i = 0; i < OVL_SLOTS; i++)
        if (e->ovl.mem[i] && e->ovl.base[i] == 0xFFFFFFFFu) {
            e->ovl.base[i] = base;
            { const uint8_t *c = rom_chunk(e, base);
              if (c) memcpy(e->ovl.mem[i], c, OVL_SIZE);
#ifdef TC_LZ
              else if (lz_fill(e->ovl.mem[i], base)) {}
#endif
              else memset(e->ovl.mem[i], 0xFF, OVL_SIZE); }
            if (i >= e->ovl.n) e->ovl.n = i + 1;
            if (base - e->par_base >= 0x10000u) {
                uint32_t b = (base >> 16) & 127u;
                e->ovl_blk[b >> 5] |= 1u << (b & 31u);
                tc_blk_update(e, b);
            }
#ifdef TC_JIT
            else jit_rom_update(e, base);
#endif
            return e->ovl.mem[i] + (off - base);
        }
    }
    e->flash_lost_writes++;
    return 0;
}

int (*tc_big_erase)(Emu *e, uint32_t base);
uint8_t *(*tc_pg_wptr)(Emu *e, uint32_t base);
/* Fast read pointers of a 64 KB block: direct only while no written copy exists. */
__attribute__((noinline)) void tc_blk_update(Emu *e, uint32_t b)
{
    b &= 127u;
    if ((b << 16) - e->par_base < 0x10000u) return;
    int busy = (int)(((e->ovl_blk[b >> 5] | e->pg_blk[b >> 5]) >> (b & 31u)) & 1u);
    e->rom_blk[b] = busy ? 0 : e->rom_src[b];
    e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
#ifdef TC_JIT
    jit_rom_update(e, b << 16);
    e->jit_flush = 1;                      /* translated code may have read this block */
#endif
}
__attribute__((noinline)) void tc_ovl_free(Emu *e, int i)
{
    uint32_t base = e->ovl.base[i];
    if (base == 0xFFFFFFFFu) return;
    e->ovl.base[i] = 0xFFFFFFFFu;
    e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
    if (base - e->par_base < 0x10000u) {
#ifdef TC_JIT
        jit_rom_update(e, base);
#endif
        return;
    }
    uint32_t b = (base >> 16) & 127u;
    for (int k = 0; k < e->ovl.n; k++) if (e->ovl.base[k] != 0xFFFFFFFFu && ((e->ovl.base[k] >> 16) & 127u) == b) return;
    e->ovl_blk[b >> 5] &= ~(1u << (b & 31u));
    tc_blk_update(e, b);
}
void (*tc_flash_hook)(Emu *e, int kind, uint32_t off);   /* 0 erase (sector base), 1 program (offset) */
static void flash_erase_sector(Emu *e, uint32_t off)
{
    uint32_t base, size; sector_of(e, off, &base, &size);
    uint8_t *p = 0;
    if (size > OVL_SIZE) {
        /* drop the written copies of this sector, then erase the backing store */
        for (int i = 0; i < e->ovl.n; i++) if (e->ovl.base[i] - base < size) tc_ovl_free(e, i);
        e->flash_big_ops++;
        if (!(tc_big_erase && tc_big_erase(e, base))) e->flash_lost_writes++;
        tc_blk_update(e, base >> 16);
    } else p = rom_wptr(e, base);
    if (p) memset(p, 0xFF, size);
    e->flash_dirty = true;
    if (tc_flash_hook) tc_flash_hook(e, 0, base);
    e->flash_busy = FLASH_BUSY_READS; e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
    e->flash_op_data = 0xFFFF;
    e->flash_toggle = false;
}

/* DLC installs (2026-11-23): the host writes the game's flash between run chunks, the same way the game's own flash
 * commands do (programming only clears bits; erasing works on whole sectors), so the result is kept and saved like
 * the game's own writes. Unlike the guest commands these leave the flash state machine alone (not busy). */
void tc_flash_sector(Emu *e, uint32_t off, uint32_t *base, uint32_t *size) { sector_of(e, off, base, size); }
int tc_flash_program(Emu *e, uint32_t off, const uint8_t *src, uint32_t n)
{
    DEV;
    for (uint32_t i = 0; i < n; i++) {
        if (src[i] == 0xFF) continue;
        uint8_t *p = rom_wptr(e, (off + i) & (dev->rom_size - 1));
        if (!p) return -1;
        *p &= src[i];
    }
    e->flash_dirty = true; e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
    return 0;
}
int tc_flash_erase(Emu *e, uint32_t off)
{
    uint32_t base, size; sector_of(e, off, &base, &size);
    int ok = 1;
    if (size > OVL_SIZE) {
        for (int i = 0; i < e->ovl.n; i++) if (e->ovl.base[i] - base < size) tc_ovl_free(e, i);
        if (!(tc_big_erase && tc_big_erase(e, base))) ok = 0;
        tc_blk_update(e, base >> 16);
    } else {
        uint8_t *p = rom_wptr(e, base);
        if (p) memset(p, 0xFF, size); else ok = 0;
    }
    e->flash_dirty = true; e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
    return ok ? 0 : -1;
}

static uint16_t flash_status(Emu *e)
{
    e->flash_toggle = !e->flash_toggle;
    uint16_t s = 0;
    if (!((e->flash_op_data >> 7) & 1)) s |= 0x80;
    if (e->flash_toggle) s |= 0x40;
    if (--e->flash_busy <= 0) e->flash_busy = 0;
    return s;
}

static void flash_write(Emu *e, uint32_t a, uint32_t v, int size)
{
    DEV;
    uint32_t off = a - dev->rom_base;
    uint8_t d = (uint8_t)v;
    if (e->flash_state == 3) {
        uint16_t final = 0;
        for (int i = 0; i < size; i++) {
            uint32_t o = (off + (uint32_t)i) & (dev->rom_size - 1);
            uint8_t *p = rom_wptr(e, o);
            uint8_t nb = p ? (*p &= (uint8_t)(v >> (8 * i))) : rom_ptr(e, o)[0];
            final |= (uint16_t)nb << (8 * i);
        }
        e->flash_dirty = true;
        if (tc_flash_hook) tc_flash_hook(e, 1, off);
        e->flash_state = 0;
        e->flash_busy = FLASH_BUSY_READS; e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
        e->flash_op_data = size >= 2 ? final : (uint16_t)(0xFF00 | final);
        e->flash_toggle = false;
        return;
    }
    if (d == 0xF0) { e->flash_state = 0; e->flash_autoselect = false; return; }
    switch (e->flash_state) {
    case 0: if (d == 0xAA) e->flash_state = 1; break;
    case 1: e->flash_state = (d == 0x55) ? 2 : 0; break;
    case 2:
        if (d == 0xA0) e->flash_state = 3;
        else if (d == 0x80) e->flash_state = 4;
        else if (d == 0x90) { e->flash_autoselect = true; e->flash_state = 0; e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu; }
        else e->flash_state = 0;
        break;
    case 4: e->flash_state = (d == 0xAA) ? 5 : 0; break;
    case 5: e->flash_state = (d == 0x55) ? 6 : 0; break;
    case 6:
        if (d == 0x30) flash_erase_sector(e, off);
        e->flash_state = 0;      /* chip erase (0x10) is ignored */
        break;
    default: e->flash_state = 0; break;
    }
}

static uint8_t flash_read8(Emu *e, uint32_t a)
{
    DEV;
    if (e->flash_busy) return (uint8_t)flash_status(e);
    if (e->flash_autoselect) {
        uint32_t w = (a - dev->rom_base) >> 1;
        if ((w & 0xFF) == 0) return (a & 1) ? 0x00 : 0x01;
        return (a & 1) ? 0x22 : 0xF6;
    }
    return *rom_ptr(e, a - dev->rom_base);
}

#ifdef LCDRD_DEBUG
extern uint32_t g_lcdrd, g_lcdrd_pc[16]; extern int g_np;
#endif
static void prof_io(uint32_t a)
{
    int k, free_k = -1;
    for (k = 0; k < 8; k++) {
        if (tc_prof.io_cnt[k] && tc_prof.io_addr[k] == a) { tc_prof.io_cnt[k]++; return; }
        if (!tc_prof.io_cnt[k] && free_k < 0) free_k = k;
    }
    if (free_k >= 0) { tc_prof.io_addr[free_k] = a; tc_prof.io_cnt[free_k] = 1; }
}
/* Reads without side effects that do not change by themselves between peripheral events: the button
 * port and the interrupt flag/enable registers. Everything else in I/O counts as a side effect. */
/* (2026-12-20) during an infrared link session the IR status/control reads are quiet too (the RX data read is not: it
 * clears the RX-ready bit), so a game waiting for the other device's bytes is skipped to the next byte event */
/* (2026-12-25) M!X: the buttons (P02-P04 at 0x300302, P33 at 0x300306), the T16 volume/tone timer registers and the T8
 * interrupt flags read without side effects. Sanrio's Gudetama game polls them in a flat-out loop between its frame timer
 * ticks (~180k passes a second); counting them as side effects stopped the busy-loop skip and the game ran at ~1/10 speed. */
static inline int mix_read_quiet(uint32_t a) { return a == 0x300302u || a == 0x300306u || a - 0x301180u < 0x20u ||
                                                      (a - 0x301100u < 0x60u && (a & 15) == 8); }
static inline int io_read_quiet(const Emu *e, uint32_t a) { return a == 0x300380u || (a >= 0x300260u && a < 0x3002B0u) ||
                                                    (tc_ir_quiet && a - 0x300B10u < 8u && a != 0x300B11u) ||
                                                    (tc_is_mix(e) && mix_read_quiet(a)); }
#ifdef TC_DIAG
#include "esp_cpu.h"
#define IOT(acc, x) do { uint32_t _t0 = esp_cpu_get_cycle_count(); x; tc_prof.acc += esp_cpu_get_cycle_count() - _t0; } while (0)
#else
#define IOT(acc, x) do { x; } while (0)
#endif
uint8_t mem_read8(Emu *e, uint32_t a)
{
    DEV;
    tc_prof.mem_rd++; tc_slow_ops++;
#ifdef LCDRD_DEBUG
    if (a == dev->lcd_cmd_addr || a == dev->lcd_data_addr) { g_lcdrd++; int k; for (k = 0; k < g_np && g_lcdrd_pc[k] != e->pc; k++); if (k == g_np && g_np < 16) g_lcdrd_pc[g_np++] = e->pc; }
#endif
    if (a - dev->rom_base < dev->rom_size) {
        if (e->flash_busy || e->flash_autoselect) { tc_side_ops++; return flash_read8(e, a); }
        return *rom_ptr(e, a - dev->rom_base);
    }
    if (a - 0x8000u < 0x8000u && tc_is_mix(e)) return tc_mix_ram(e)[a - 0x8000u];
    if (a - dev->a0ram_base < dev->a0ram_size)  return e->a0ram[a - dev->a0ram_base];
    if (a - dev->io_base < dev->io_size) { tc_prof.io_rd++; prof_io(a); if (!io_read_quiet(e, a)) { tc_side_ops++; tc_side_last = a; } uint8_t _v; IOT(io_rd_cyc, _v = periph_read8(e, a)); return _v; }
    if (a - dev->ivram_base < dev->ivram_size)  return e->ivram[a - dev->ivram_base];
    if (a - dev->dstram_base < dev->dstram_size) return e->dstram[a - dev->dstram_base];
    return 0;
}

void mem_write8(Emu *e, uint32_t a, uint8_t v)
{
    DEV;
    tc_prof.mem_wr++; tc_slow_ops++; tc_side_ops++; tc_side_last = a;
    if (a - 0x8000u < 0x8000u && tc_is_mix(e)) { tc_mix_ram(e)[a - 0x8000u] = v; return; }
    if (a - dev->a0ram_base < dev->a0ram_size) { e->a0ram[a - dev->a0ram_base] = v; return; }
    if (a == dev->lcd_cmd_addr)  { e->lcd_writes++; lcd_cmd(e, v);  return; }
    if (a == dev->lcd_data_addr) { e->lcd_writes++; lcd_data(e, v); return; }
    if (a - dev->io_base < dev->io_size) { tc_prof.io_wr++; IOT(io_wr_cyc, periph_write8(e, a, v); if (tc_io_write_hook) tc_io_write_hook(e)); return; }
    if (a - dev->ivram_base < dev->ivram_size)  { e->ivram[a - dev->ivram_base] = v; return; }
    if (a - dev->dstram_base < dev->dstram_size) { e->dstram[a - dev->dstram_base] = v; return; }
    if (a - dev->rom_base < dev->rom_size) { flash_write(e, a, v, 1); return; }
}

uint16_t mem_read16(Emu *e, uint32_t a)
{
    DEV;
    tc_prof.mem_rd++; tc_slow_ops++;
    if (a - dev->rom_base < dev->rom_size - 1) {
        if (e->flash_busy || e->flash_autoselect) tc_side_ops++;
        if (e->flash_busy) return flash_status(e);
        if (e->flash_autoselect)
            return (uint16_t)(flash_read8(e, a) | (flash_read8(e, a + 1) << 8));
        const uint8_t *p = rom_ptr(e, a - dev->rom_base);
        return (uint16_t)(p[0] | (p[1] << 8));
    }
    if (a - dev->a0ram_base < dev->a0ram_size - 1) {
        const uint8_t *p = e->a0ram + (a - dev->a0ram_base);
        return (uint16_t)(p[0] | (p[1] << 8));
    }
    return (uint16_t)(mem_read8(e, a) | (mem_read8(e, a + 1) << 8));
}

uint32_t mem_read32(Emu *e, uint32_t a)
{
    DEV;
    tc_prof.mem_rd++; tc_slow_ops++;
    if (a - dev->rom_base < dev->rom_size - 3) {
        if (e->flash_busy || e->flash_autoselect)
            return (uint32_t)mem_read16(e, a) | ((uint32_t)mem_read16(e, a + 2) << 16);
        const uint8_t *p = rom_ptr(e, a - dev->rom_base);
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    if (a - dev->a0ram_base < dev->a0ram_size - 3) {
        const uint8_t *p = e->a0ram + (a - dev->a0ram_base);
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    if (a - dev->io_base < dev->io_size - 3) { tc_prof.io_rd++; prof_io(a); if (!io_read_quiet(e, a)) { tc_side_ops++; tc_side_last = a; } return periph_read32(e, a); }
    return (uint32_t)mem_read16(e, a) | ((uint32_t)mem_read16(e, a + 2) << 16);
}

void mem_write16(Emu *e, uint32_t a, uint16_t v)
{
    DEV;
    tc_prof.mem_wr++; tc_slow_ops++; tc_side_ops++; tc_side_last = a;
    if (a - dev->a0ram_base < dev->a0ram_size - 1) {
        e->a0ram[a - dev->a0ram_base] = (uint8_t)v;
        e->a0ram[a - dev->a0ram_base + 1] = (uint8_t)(v >> 8);
        return;
    }
    if (a - dev->rom_base < dev->rom_size - 1) { flash_write(e, a, v, 2); return; }
    mem_write8(e, a, (uint8_t)v);
    mem_write8(e, a + 1, (uint8_t)(v >> 8));
}

void mem_write32(Emu *e, uint32_t a, uint32_t v)
{
    DEV;
    tc_prof.mem_wr++; tc_slow_ops++; tc_side_ops++; tc_side_last = a;
    if (a - dev->a0ram_base < dev->a0ram_size - 3) {
        uint8_t *p = e->a0ram + (a - dev->a0ram_base);
        p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
        return;
    }
    if (a - dev->io_base < dev->io_size - 3) { tc_prof.io_wr++; IOT(io_wr_cyc, periph_write32(e, a, v); if (tc_io_write_hook) tc_io_write_hook(e)); return; }
    if (a - dev->rom_base < dev->rom_size - 3) {
        flash_write(e, a, v & 0xFFFF, 2);
        flash_write(e, a + 2, v >> 16, 2);
        return;
    }
    mem_write16(e, a, (uint16_t)v);
    mem_write16(e, a + 2, (uint16_t)(v >> 16));
}

/* Set the instruction window for fast fetch (or clear it if none fits). */
void tc_fetch_window(Emu *e, uint32_t pc)
{
    DEV;
    tc_prof.fetchwin++;
    e->fw_len = 0; e->fw_lo = 0xFFFFFFFFu;
    if (pc - dev->rom_base < dev->rom_size && !e->flash_busy && !e->flash_autoselect) {
        /* 64 KB window of the block */
        const uint8_t *b = e->rom_blk[(pc - dev->rom_base) >> 16];
        if (!b) {
            /* a block the game has written (2026-11-23): an 8 KB window of this part - its written copy, its page,
             * or the ROM. After the 4U English patch many code blocks were "paged" and every instruction was
             * fetched through the slow path (button presses lagged up to 1.4 s). Writes reset the window. */
            uint32_t off = pc - dev->rom_base, base = off & ~0x1FFFu;
            const uint8_t *p = 0;
            for (int i = 0; i < e->ovl.n; i++) if (e->ovl.base[i] == base) { p = e->ovl.mem[i]; break; }
            if (!p) p = rom_chunk(e, base);
            if (!p) return;                                  /* erased: the slow path reads 0xFF */
            e->fw_ptr = p; e->fw_lo = pc & ~0x1FFFu; e->fw_len = 0x2000u; return;
        }
        e->fw_ptr = b; e->fw_lo = pc & ~0xFFFFu; e->fw_len = 0x10000u; return; }
    if (pc - 0x8000u < 0x8000u && tc_is_mix(e)) { e->fw_ptr = tc_mix_ram(e); e->fw_lo = 0x8000u; e->fw_len = 0x8000u; return; }
    if (pc - dev->a0ram_base < dev->a0ram_size) { e->fw_ptr = e->a0ram; e->fw_lo = dev->a0ram_base; e->fw_len = dev->a0ram_size; return; }
    if (pc - dev->ivram_base < dev->ivram_size) { e->fw_ptr = e->ivram; e->fw_lo = dev->ivram_base; e->fw_len = dev->ivram_size; return; }
    if (pc - dev->dstram_base < dev->dstram_size) { e->fw_ptr = e->dstram; e->fw_lo = dev->dstram_base; e->fw_len = dev->dstram_size; return; }
}
