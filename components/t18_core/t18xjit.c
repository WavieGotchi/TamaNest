/* T18_XJIT: Thumb code in the game's ROM translated to Xtensa code (ESP32-S3). TamaNest, 2026-11-29.
 * Included by t18cpu.c inside the T18_THUMB_FAST part (uses its rules: every instruction does exactly what
 * thumb_run's fast path does, with the same cycles).
 *
 * A block = Thumb instructions from a start address up to a jump (which ends it), an instruction the translator
 * does not do (the block stops before it; thumb_run runs it), or 48 instructions. Blocks run only when the cycle
 * budget covers their maximum and no stop address lies inside, so interrupts and stops come at the same
 * instruction as without the translator. Loads/stores that are not plain RAM (or ROM for loads) leave the block
 * at that instruction (it then runs in thumb_run). Only code in the ROM is translated (RAM code can change);
 * every flash write empties the cache (t18_flash_gen).
 *
 * Generated code: void blk(arm7_t *c, xj_ctx *x). Host registers: a2 = guest registers (c->r), a3 = x,
 * a4 = fnz, a5 = fc, a6 = fv (thumb_run's lazy flags), a7 = 0xF8000000, a8 = host address of the guest RAM,
 * a9..a15 temporaries. Exit: a9 = next pc, a10 = cycles used -> x->npc, x->cyc. */
#include <stdio.h>
#include <stddef.h>
#include "t18xemit.h"
#include "esp_heap_caps.h"
#include "esp_cpu.h"
#include "esp_timer.h"
#include "esp_cache.h"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "esp_log.h"
#if CONFIG_ESP_SYSTEM_MEMPROT || CONFIG_ESP_SYSTEM_MEMPROT_FEATURE
#include "esp_memprot.h"
#include "esp_private/esp_memprot_internal.h"
#endif

typedef struct {                 /* shared with the generated code (offsets fixed) */
    uint32_t fnz, fc, fv;        /* 0 4 8 */
    uint32_t kG, kHost;          /* 12 16 */
    uint32_t kF, kF8M, kFblk;    /* 20 24 28 */
    uint32_t kCond, kSizeM3;     /* 32 36 */
    uint32_t cyc, npc;           /* 40 44: cycles used (all chained blocks), next pc */
    int32_t left;                /* 48: the budget at the start (chained blocks check it) */
    uint32_t slot;               /* 52: instruction address of the exit's jump (to link it), 0 = not linkable; 1 = RAM code changed,
                                  * 2 = the interpreter runs the next instruction, 3 = stop (a device access wants the outer loop) */
    uint32_t stop;               /* 56: set by xj_io: an interrupt to take / the clock changed */
    uint32_t sv0, sva, svv, svi; /* 60 64 68 72: device access in progress (T3 kept, address, value, size | write | cycles) */
    int32_t left0;               /* 76: the run's budget at its start (for the cycle count of a device access) */
    uint32_t mult;               /* 80 */
    uint32_t pad_;               /* 84 */
    uint64_t base;               /* 88: the cycle count at the run's start */
    uint32_t svipc, svback, svnpc, svcyc;   /* 96 100 104 108: slow load/store (2026-12-03): its pc, where to go back,
                                             * exit pc and cycles when xj_io2 says leave */
} xj_ctx;
enum { XO_FNZ = 0, XO_FC = 4, XO_FV = 8, XO_KG = 12, XO_KHOST = 16, XO_KF = 20, XO_KF8M = 24, XO_KFBLK = 28, XO_KCOND = 32,
       XO_KSIZE = 36, XO_CYC = 40, XO_NPC = 44, XO_LEFT = 48, XO_SLOT = 52, XO_STOP = 56, XO_SV0 = 60, XO_SVA = 64, XO_SVV = 68,
       XO_SVI = 72, XO_SVIPC = 96, XO_SVBACK = 100, XO_SVNPC = 104, XO_SVCYC = 108 };
#define T0 9
#define T1 10
#define T2 11
#define T3 12
#define T4 13
#define T5 14
#define T6 15

typedef struct { uint32_t pc; void (*fn)(arm7_t *, xj_ctx *, uint32_t); uint16_t maxcyc, len, hits, none; const uint8_t *copy; uint32_t body; uint8_t *stub; uint32_t runs, endop; uint8_t why, ni; uint16_t gen; } xj_ent;   /* gen: entries of older generations are empty (a cache reset only bumps xj_tgen) */   /* runs/endop/why/ni: statistics (why 1 jump, 2 not done, 3 size) */   /* stub: its link stub (data address), shared by all links to it */   /* body: instruction address after the prologue */   /* copy: RAM code as translated (else 0) */
#define XJ_HASH 8192
static uint32_t XJ_CODE = 28 * 1024;      /* (the platform may give a bigger block: t18_xjit_set_cache) */
static uint32_t XJ_POOL = 2048;          /* shared literals (words) at the start of the cache (4096 for a PSRAM cache) */
#define XJ_HOT 64                          /* visits before a block is translated (start; see xj_hot) */
static uint32_t xj_hot_base = XJ_HOT;
void t18_xjit_set_hot(uint32_t n) { xj_hot_base = n; }
static uint32_t xj_hot = XJ_HOT;           /* 2026-12-02: doubles (to 1024) when the cache fills again within 0.5 s, halves back
                                            * after 3 s without filling: when the game's code does not fit, only its hottest
                                            * parts are translated instead of translating and throwing away all the time */
static int64_t xj_fullt;
#define XJ_MAXI 48
#define XJ_NLIT 24
extern uint32_t t18_flash_gen, t18_flash_wm[4], t18_flash_wn;
static uint32_t xj_wn, xj_codem[4];   /* flash blocks holding translated code (or constants read from them) */
static inline void xj_codemark(uint32_t a) { uint32_t o = a - 0x20000000u; if (o < 0x800000u) xj_codem[o >> 21] |= 1u << ((o >> 16) & 31); }
/* instructions that left a block early (a device access, ...): blocks end before them and do not start there
 * (key = pc, | 1 for ARM). Direct mapped, forgotten when the cache is emptied. */
#define XJ_IOSET 1024
static uint32_t *xj_ioset;   /* (PSRAM, xj_init) */
static inline int xj_isio(uint32_t key) { return xj_ioset[((key * 2654435761u) >> 22) & (XJ_IOSET - 1)] == key; }
static inline void xj_setio(uint32_t key) { xj_ioset[((key * 2654435761u) >> 22) & (XJ_IOSET - 1)] = key; }
static void xj_flush(void);
static void xj_start(void);
/* links made (slot data address, its original 3 bytes), undone when the stop addresses change */
#define XJ_MAXLINK 2048
static struct { uint8_t *slot; uint32_t *lit; uint8_t orig[3]; } *xj_lk; static uint32_t xj_nlk;
static xj_ent *xj_tab;
static uint8_t *xj_d, *xj_i;       /* code cache: data address (write), instruction address (run) */
static inline uint8_t *xj_iaddr(const uint8_t *d) { return xj_i + (d - xj_d); }
static uint32_t xj_ndyn;
static uint16_t *xj_ph; static uint16_t xj_tgen = 1;   /* constant pool index (PSRAM, 4096 slots) */   /* predicted-link literals: from the end of the pool, never shared */
static uint32_t xj_used, xj_gen, xj_npool, xj_gepi, xj_gio, xj_gpro, xj_gdt, xj_gda, xj_stops[3];
/* 2026-12-03: DISPATCH TABLE in internal RAM (the last 4 KB of the first piece): key (pc, ARM pc | 1) -> block body, max
 * cycles. Jumps with a run-time target (returns, jump tables) look there inside the translated code instead of going
 * back to C (that round trip was ~600 ESP cycles, 1/3 of the owner's session). C fills it with blocks it would run
 * itself; emptied when links are undone (stop addresses / RAM code changed) and with the cache. */
#define XJ_DT 1024
static uint8_t *xj_dtab; static int xj_tr_arm, xj_overfail; uint32_t t18_xj_dadd;
static uint32_t xj_glf_i;   /* instruction address of the leaf trampoline (first piece), 0 = none */
static void xj_dleaf(uint32_t pc)
{
    if (!pc || !xj_glf_i || !xj_dtab) return;
    uint32_t *d = (uint32_t *)(void *)(xj_dtab + ((pc >> 1) & (XJ_DT - 1u)) * 16u);
    d[0] = 0; d[1] = xj_glf_i; d[2] = 0; d[0] = pc;
}
uint32_t t18_xj_dclr;
static void xj_dclear(void) { t18_xj_dclr++; if (xj_dtab) { memset(xj_dtab, 0, XJ_DT * 16); xj_dleaf(t18_lf_gb); xj_dleaf(t18_lf_c4); } }
static uint32_t xj_leaf(arm7_t *c, xj_ctx *x);   /* xj_gio: offset of the shared slow load/store routine */   /* xj_gepi: offset of the shared exit */
int t18_xjit_on = 0;                                     /* (switched on by the platform once verified) */
uint32_t t18_xj_redo, t18_xj_rej[4]; uint64_t t18_xj_trcyc, t18_xj_excyc, t18_xj_getcyc; uint32_t t18_xj_gets; uint32_t t18_xj_flpool, t18_xj_flcode, t18_xj_bytes, t18_xj_stubs;
uint32_t t18_xj_bb[10];
static uint32_t *xj_wset; uint32_t t18_xj_wsn, t18_xj_wsb;   /* (2026-12-03) distinct blocks ever translated + their bytes (working set study) */
static void xj_wsadd(uint32_t key, uint32_t bytes)
{
#ifdef T18_PROF_CC
    if (!xj_wset) xj_wset = heap_caps_calloc(65536, 4, MALLOC_CAP_SPIRAM);
    if (!xj_wset) return;
    uint32_t h = (key * 2654435761u) >> 16;
    for (int i = 0; i < 65536; i++, h = (h + 1u) & 65535u) { if (xj_wset[h] == key) return; if (!xj_wset[h]) { xj_wset[h] = key; t18_xj_wsn++; t18_xj_wsb += bytes; return; } }
#else
    (void)key; (void)bytes;
#endif
}
   /* (2026-12-03 size study) bytes: 0 load/store inline, 1 their out-of-line parts, 2 early exits, 3 RAM check + copy; 4 Thumb instrs, 5 ARM instrs, 6 loads/stores, 7 early exits, 8 Thumb bytes, 9 ARM bytes */
uint32_t t18_xj_lfrom[8], t18_xj_lfpc[8];
uint32_t t18_io2_n[5];   /* (diagnostics) slow loads/stores from translated code: 0 msr, 1 stores, 2 flash loads, 3 RAM (edge/unaligned), 4 device loads */
uint32_t t18_xj_regsw, t18_xj_why[8], t18_xj_leafn, t18_xj_leafbl, t18_xj_lfail[4];   /* (study) Thumb block back in C: 0 not linkable, 1 RAM changed / one instr, 2 device stop, 3 predicted (dynamic) exit, 4 linkable const exit, 5 to a native leaf, 6 odd npc; 7 ARM block runs */
uint32_t t18_xj_blocks, t18_xj_runs, t18_xj_flushes, t18_xj_fail, t18_xj_changed, t18_xj_links, t18_xj_stopflush;

#define XJ_PHBITS 14
#define XJ_PHN (1u << XJ_PHBITS)   /* constant pool index slots (more than any piece's pool) */
static uint8_t *xj_given; static uint32_t xj_given_n; static int xj_ext, xj_given_ext;
/* MEMORY PROTECTION (2026-12-05, owner): the chip's memory protection stays on; it forbids running code from the upper
 * internal RAM (IRAM0 area 3, above the code/data split line), where the translator writes its code. That one rule is
 * opened while the translator has its code memory (a Meets/On game) and closed again when it gives it back. Needs
 * CONFIG_ESP_SYSTEM_MEMPROT_PMS_LOCK off (else the rules are fixed at start-up). */
int t18_ram_code_open;
#if CONFIG_ESP_SYSTEM_MEMPROT || CONFIG_ESP_SYSTEM_MEMPROT_FEATURE
static uint32_t xj_prev_permissions;
#endif
static void xj_ram_exec(int on)
{
#if CONFIG_ESP_SYSTEM_MEMPROT || CONFIG_ESP_SYSTEM_MEMPROT_FEATURE
    uint32_t actual = 0;
    if (!on && !t18_ram_code_open) return;
    if (on && t18_ram_code_open) return;
    if (esp_mprot_get_pms_area(MEMPROT_PMS_AREA_IRAM0_3, &actual, DEFAULT_CPU_NUM) != ESP_OK) return;
    if (on) xj_prev_permissions = actual;
    const uint32_t wanted = on ? (MEMPROT_OP_READ | MEMPROT_OP_EXEC) : xj_prev_permissions;
    esp_err_t err = esp_mprot_set_pms_area(MEMPROT_PMS_AREA_IRAM0_3, wanted, DEFAULT_CPU_NUM);
    /* A locked PMS register can silently ignore a write. Read it back. */
    if (err == ESP_OK) err = esp_mprot_get_pms_area(MEMPROT_PMS_AREA_IRAM0_3, &actual, DEFAULT_CPU_NUM);
    if (err == ESP_OK && actual == wanted) t18_ram_code_open = on;
    ESP_LOGI("t18", "[R02] RAM execution %s: %s (flags=%lu)", on ? "enable" : "restore",
             err == ESP_OK && actual == wanted ? "OK" : "FAILED", (unsigned long)actual);
#else
    (void)on;
#endif
}
void t18_xjit_set_cache(void *mem, uint32_t bytes) { xj_given = mem; xj_given_n = bytes & ~3u; xj_given_ext = 0; if (mem && esp_ptr_in_diram_dram(mem)) xj_ram_exec(1); }
int t18_xjit_cache_ready(void)
{
    if (!xj_given || !xj_given_n || !esp_ptr_in_diram_dram(xj_given) ||
        !esp_ptr_in_diram_dram(xj_given + xj_given_n - 1)) return 0;
#if CONFIG_ESP_SYSTEM_MEMPROT || CONFIG_ESP_SYSTEM_MEMPROT_FEATURE
    return t18_ram_code_open;
#else
    return 1;
#endif
}
/* 2026-12-03: more internal RAM pieces for translated code (the owner's session needed ~113 KB, one block holds ~57 KB).
 * Each piece has its own constant pool and shared routines; when one is full the next is used; when all are full, all
 * are emptied. Links between pieces only where a J reaches (128 KB). */
#define XJ_MAXREG 8
static struct { uint8_t *d; uint32_t n, pool; int ext; } xj_reg[XJ_MAXREG]; static int xj_nreg, xj_cur;
static uintptr_t xj_ioff;   /* internal pieces: instruction address - data address */
static uint8_t *xj_psr[2]; static uint32_t xj_psr_n[2]; static int xj_npsr;   /* PSRAM pieces (last) */
/* (at most 124 KB each: blocks jump back to their piece's shared routines at its start, a J reaches 128 KB) */
void t18_xjit_add_cache_ext(void *mem, uint32_t bytes)
{ if (mem && xj_npsr < 2 && bytes > 32768u) { xj_psr[xj_npsr] = (uint8_t *)(((uintptr_t)mem + 63u) & ~(uintptr_t)63u); xj_psr_n[xj_npsr++] = ((bytes - 64u > 0x1F000u ? 0x1F000u : bytes - 64u) & ~63u); } }
uint8_t *xj_i2d_pub(uint32_t i);
static inline uint8_t *xj_i2d(uint32_t i) { return i >= 0x42000000u && i < 0x44000000u ? (uint8_t *)(uintptr_t)(i - 0x06000000u) : (uint8_t *)(uintptr_t)(i - xj_ioff); }
static uint8_t *xj_extra[XJ_MAXREG]; static uint32_t xj_extra_n[XJ_MAXREG]; static int xj_nextra;
void t18_xjit_add_cache(void *mem, uint32_t bytes)
{ if (xj_nextra < XJ_MAXREG - 1 && mem && bytes >= 8192u) { xj_extra[xj_nextra] = (uint8_t *)(((uintptr_t)mem + 3u) & ~(uintptr_t)3u); xj_extra_n[xj_nextra++] = (bytes - 4u) & ~3u; } }
uint32_t t18_xjit_cache_bytes(void) { uint32_t n = 0; for (int i = 0; i < xj_nreg; i++) n += xj_reg[i].n; return n; }
/* 2026-12-02: a code cache in PSRAM (64-byte aligned, at most 256 KB: l32r reaches 256 KB back to the literals at its start).
 * The ESP32-S3 maps the same PSRAM at 0x3Cxxxxxx (data) and 0x42xxxxxx (instructions); code written through the data
 * cache is written back and dropped from the instruction cache before it runs (xj_sync). */
void t18_xjit_set_cache_ext(void *mem, uint32_t bytes) { xj_given = mem; xj_given_n = (bytes > 0x40000u ? 0x40000u : bytes) & ~63u; xj_given_ext = 1; }
static void xj_sync(const uint8_t *d, uint32_t n)
{
    __asm__ volatile("memw");
    if (n && (uintptr_t)d >= 0x3C000000u && (uintptr_t)d < 0x3E000000u) {   /* (a PSRAM piece: by address, 2026-12-03) */
        uintptr_t a0 = (uintptr_t)d & ~(uintptr_t)63, a1 = ((uintptr_t)d + n + 63u) & ~(uintptr_t)63;
        esp_cache_msync((void *)a0, a1 - a0, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
        esp_cache_msync((void *)(a0 + 0x06000000u), a1 - a0, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST);
    }
    __asm__ volatile("isync");
}
static uint32_t xj_pmin, xj_pmax;   /* pool words written since the last sync */
static inline void xj_pooltouch(uint32_t i) { if (i < xj_pmin) xj_pmin = i; if (i + 1u > xj_pmax) xj_pmax = i + 1u; }
static void xj_poolsync(void) { if (xj_pmax > xj_pmin) xj_sync(xj_d + xj_pmin * 4u, (xj_pmax - xj_pmin) * 4u); xj_pmin = 0xFFFFFFFFu; xj_pmax = 0; }
static uint8_t *xj_dt_mem;   /* the dispatch table's memory (PSRAM) */
static void *xj_tp;          /* the translators' work area (PSRAM) */
static int xj_init(void)
{
    if (xj_tab) return 1;
#if CONFIG_ESP_SYSTEM_MEMPROT || CONFIG_ESP_SYSTEM_MEMPROT_FEATURE
    if (!xj_given_ext && !t18_ram_code_open) { t18_xjit_on = 0; return 0; }
#endif
    xj_tab = heap_caps_calloc(XJ_HASH, sizeof(xj_ent), MALLOC_CAP_SPIRAM);
    if (!xj_lk) xj_lk = heap_caps_calloc(XJ_MAXLINK, sizeof *xj_lk, MALLOC_CAP_SPIRAM);
    if (!xj_ioset) xj_ioset = heap_caps_calloc(XJ_IOSET, 4, MALLOC_CAP_SPIRAM);
    if (!xj_ph) xj_ph = heap_caps_calloc(XJ_PHN, 2, MALLOC_CAP_SPIRAM);
    if (xj_ioset) memset(xj_ioset, 0, XJ_IOSET * 4);
    xj_nlk = 0;
    xj_ext = 0; XJ_POOL = 2048;
    if (xj_given) { xj_d = xj_given; XJ_CODE = xj_given_n; xj_ext = xj_given_ext; if (xj_ext) XJ_POOL = 4096; }
    else { XJ_CODE = 28 * 1024; xj_d = heap_caps_aligned_alloc(4, XJ_CODE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
    if (!xj_tab || !xj_d || !xj_ioset || !xj_ph || !(xj_ext ? ((uintptr_t)xj_d >= 0x3C000000u && (uintptr_t)xj_d < 0x3E000000u) : esp_ptr_in_diram_dram(xj_d))) {
        printf("T18 translator: no room (table %p, code %p, internal free %u, largest %u)\n", (void *)xj_tab, (void *)xj_d,
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)); heap_caps_free(xj_tab); if (xj_d != xj_given) heap_caps_free(xj_d); xj_tab = 0; xj_d = 0; xj_ram_exec(0); t18_xjit_on = 0; return 0; }
    xj_i = xj_ext ? (uint8_t *)((uintptr_t)xj_d + 0x06000000u) : esp_ptr_diram_dram_to_iram(xj_d);
    xj_pmin = 0xFFFFFFFFu; xj_pmax = 0;
    xj_nreg = 1; xj_reg[0].d = xj_d; xj_reg[0].n = XJ_CODE; xj_reg[0].pool = XJ_POOL; xj_reg[0].ext = xj_ext; xj_cur = 0;
    if (!xj_ext) xj_ioff = (uintptr_t)xj_i - (uintptr_t)xj_d;
    /* (the table in PSRAM: data, read through the data cache; code space is too precious, 2026-12-03) */
    if (!xj_ext) { if (!xj_dt_mem) xj_dt_mem = heap_caps_calloc(XJ_DT, 16, MALLOC_CAP_SPIRAM); xj_dtab = xj_dt_mem; }
    if (!xj_ext)
        for (int i = 0; i < xj_nextra && xj_nreg < XJ_MAXREG; i++) {
            if (!esp_ptr_in_diram_dram(xj_extra[i]) || !esp_ptr_in_diram_dram(xj_extra[i] + xj_extra_n[i] - 1)) continue;
            /* (the same fixed data -> instruction offset as the first block: one conversion for all pieces) */
            if ((uintptr_t)esp_ptr_diram_dram_to_iram(xj_extra[i]) - (uintptr_t)xj_extra[i] != (uintptr_t)xj_i - (uintptr_t)xj_d) continue;
            uint32_t pw = xj_extra_n[i] / 32u; if (pw > 2048u) pw = 2048u;
            xj_reg[xj_nreg].d = xj_extra[i]; xj_reg[xj_nreg].n = xj_extra_n[i]; xj_reg[xj_nreg].pool = pw; xj_reg[xj_nreg].ext = 0; xj_nreg++;
        }
    for (int i = 0; i < xj_npsr && !xj_ext && xj_nreg < XJ_MAXREG; i++)
        if ((uintptr_t)xj_psr[i] >= 0x3C000000u && (uintptr_t)xj_psr[i] < 0x3E000000u) {
            /* (2026-12-03) the last pieces in PSRAM: slower to run (instruction cache misses), still much faster than interpreting */
            xj_reg[xj_nreg].d = xj_psr[i]; xj_reg[xj_nreg].n = xj_psr_n[i]; xj_reg[xj_nreg].pool = xj_psr_n[i] / 32u; xj_reg[xj_nreg].ext = 1; xj_nreg++;
        }
    xj_start();
    return 1;
}
void t18_xjit_reset(void) { if (xj_tab) xj_flush(); xj_hot = xj_hot_base; }
uint32_t t18_xjit_hot(void) { return xj_hot; }
void t18_xjit_free(void) { xj_ram_exec(0); xj_glf_i = 0; xj_dclear(); xj_dtab = 0; heap_caps_free(xj_tab); if (xj_nreg && xj_reg[0].d != xj_given) heap_caps_free(xj_reg[0].d); xj_tab = 0; xj_d = 0; xj_i = 0; xj_given = 0; xj_nreg = 0; xj_nextra = 0; xj_cur = 0; xj_npsr = 0; xj_nlk = 0; xj_stops[0] = xj_stops[1] = xj_stops[2] = 0; }
/* the game ended: give back EVERYTHING the translator kept in PSRAM, so the memory is in one piece again for the next
 * game (a 4 MB colour ROM needs one unbroken 4 MB block - owner 2026-12-05: CANNOT LOAD ROM after a Meets/On game) */
void t18_xjit_release(void)
{
    t18_xjit_free();
    heap_caps_free(xj_lk); xj_lk = 0; heap_caps_free(xj_ioset); xj_ioset = 0; heap_caps_free(xj_ph); xj_ph = 0;
    heap_caps_free(xj_dt_mem); xj_dt_mem = 0; heap_caps_free(xj_tp); xj_tp = 0; heap_caps_free(xj_wset); xj_wset = 0;
}
static void xj_epi(xe_t *e);
static void xj_gio_emit(xe_t *e);
static void xj_region(int r)                             /* start using piece r: its pool, shared routines */
{
    xj_cur = r; xj_d = xj_reg[r].d; XJ_CODE = xj_reg[r].n; XJ_POOL = xj_reg[r].pool; xj_ext = xj_reg[r].ext;
    xj_i = xj_ext ? (uint8_t *)((uintptr_t)xj_d + 0x06000000u) : (uint8_t *)((uintptr_t)xj_d + xj_ioff);
    if (xj_ph) memset(xj_ph, 0, XJ_PHN * 2);
    xj_used = XJ_POOL * 4; xj_npool = 0; xj_ndyn = 0;
    xe_t e = { xj_d + xj_used, xj_d + XJ_CODE, 0 };
    xj_gepi = xj_used; xj_epi(&e);
    xj_gio = (uint32_t)(e.p - xj_d); xj_gio_emit(&e);
    e.p = (uint8_t *)(((uintptr_t)e.p + 3u) & ~(uintptr_t)3u);   /* (entry points are called: word aligned) */
    xj_gpro = (uint32_t)(e.p - xj_d);
    xe_entry32(&e); xe_mov(&e, 15, 4);                     /* a4 = the block's body (third argument) */
    xe_l32i(&e, 4, 3, XO_FNZ); xe_l32i(&e, 5, 3, XO_FC); xe_l32i(&e, 6, 3, XO_FV);
    xe_l32i(&e, 7, 3, XO_KG); xe_l32i(&e, 8, 3, XO_KHOST);
    xe_24(&e, 0x0000A0u | (15u << 8));                     /* jx a15 */
    xj_gdt = xj_gda = 0;
    if (xj_dtab) {
        /* the dispatchers (Thumb, ARM): T0 next pc, T1 the leaving block's cycles. Found + budget left -> into the block;
         * else leave (not linkable) through the shared exit */
        uint32_t *pool = (uint32_t *)(void *)xj_d, li = xj_npool++;
        xj_pooltouch(li); pool[li] = (uint32_t)(uintptr_t)xj_dtab;
        for (int arm = 0; arm < 2; arm++) {
            uint8_t *rt = e.p;
            /* (2026-12-03) odd next pc = a mode switch: looked up in the other mode's blocks; found -> the cpsr's T bit is
             * flipped here and the chain goes on in the other mode (C reads the mode from the cpsr when the chain ends) */
            uint8_t *b0 = e.p; xe_bbsi(&e, T0, 0, 0);
            for (int cross = 0; cross < 2; cross++) {
                int tm = arm ^ cross;                          /* the target block's mode: 1 ARM, 0 Thumb */
                if (cross) { xe_t f = { b0, b0 + 3, 0 }; xe_bbsi(&f, T0, 0, (int)(e.p - b0) - 4); }
                if (tm) { xe_movi(&e, T3, 1); xe_or(&e, T3, T3, T0); xe_extui(&e, T4, T0, 2, 10); }   /* (T0 | 1: ARM key) */
                else { xe_movi(&e, T3, -2); xe_and(&e, T3, T3, T0); xe_extui(&e, T4, T0, 1, 10); }
                xe_slli(&e, T4, T4, 4);
                xe_l32r(&e, T5, xj_iaddr((uint8_t *)&pool[li]), xj_iaddr(e.p));
                xe_add(&e, T5, T5, T4);
                xe_l32i(&e, T6, T5, 0); uint8_t *o1 = e.p; xe_br(&e, XB_BNE, T6, T3, 0);
                xe_l32i(&e, T4, 3, XO_CYC); xe_add(&e, T4, T4, T1);
                xe_l32i(&e, T6, 3, XO_LEFT); xe_sub(&e, T6, T6, T4);
                xe_l32i(&e, T3, T5, 8); uint8_t *o2 = e.p; xe_br(&e, XB_BLT, T6, T3, 0);
                xe_s32i(&e, T4, 3, XO_CYC);
                if (cross) {
                    xe_l32i(&e, T4, 2, 64);                   /* c->cpsr */
                    if (tm) { xe_movi(&e, T6, -33); xe_and(&e, T4, T4, T6); }   /* T off */
                    else { xe_movi(&e, T6, 32); xe_or(&e, T4, T4, T6); }        /* T on */
                    xe_s32i(&e, T4, 2, 64);
                }
                xe_l32i(&e, T6, T5, 4);
                xe_24(&e, 0x0000A0u | (15u << 8));             /* jx a15 */
                uint8_t *out = e.p;                            /* not found / no budget: leave (not linkable) */
                { xe_t f = { o1, o1 + 3, 0 }; xe_br(&f, XB_BNE, T6, T3, (int)(out - o1) - 4); }
                { xe_t f = { o2, o2 + 3, 0 }; xe_br(&f, XB_BLT, T6, T3, (int)(out - o2) - 4); }
                xe_movi(&e, T2, 0); xe_j(&e, (int)(xj_d + xj_gepi - e.p) - 4);
            }
            if (arm) xj_gda = (uint32_t)(rt - xj_d); else xj_gdt = (uint32_t)(rt - xj_d);
        }
        if (r == 0) {
            /* (2026-12-03) leaf trampoline: a run-time jump (e.g. the game's "bx r3" call helper) to a native leaf routine:
             * call it (xj_leaf), then on to the return address through the dispatcher; T0 = the routine */
            uint32_t lf = xj_npool++; xj_pooltouch(lf); pool[lf] = (uint32_t)(uintptr_t)&xj_leaf;
            uint8_t *tr = e.p;
            xe_s32i(&e, 4, 3, XO_FNZ); xe_s32i(&e, 5, 3, XO_FC); xe_s32i(&e, 6, 3, XO_FV);
            xe_movi(&e, T5, 0); xe_s32i(&e, T5, 3, XO_SVI); xe_s32i(&e, T0, 3, XO_SVIPC);
            xe_l32r(&e, T6, xj_iaddr((uint8_t *)&pool[lf]), xj_iaddr(e.p));
            xe_mov(&e, 10, 2); xe_mov(&e, 11, 3);
            xe_24(&e, 0x0000E0u | (15u << 8));                 /* callx8 a15: a10 = 0 done / 1 not */
            xe_l32i(&e, 8, 3, XO_KHOST);
            xe_l32i(&e, 4, 3, XO_FNZ); xe_l32i(&e, 5, 3, XO_FC); xe_l32i(&e, 6, 3, XO_FV);
            uint8_t *bf = e.p; xe_bnez(&e, T1, 0);
            xe_l32i(&e, T0, 2, 14 * 4); xe_movi(&e, T5, -2); xe_and(&e, T0, T0, T5);
            xe_movi(&e, T1, 0); xe_j(&e, (int)(xj_d + xj_gdt - e.p) - 4);
            { int32_t off = (int32_t)(e.p - bf) - 4; xe_t f = { bf, bf + 3, 0 }; xe_bnez(&f, T1, off); }
            xe_l32i(&e, T0, 3, XO_SVIPC); xe_movi(&e, T1, 0); xe_movi(&e, T2, 0); xe_j(&e, (int)(xj_d + xj_gepi - e.p) - 4);
            xj_glf_i = (uint32_t)(uintptr_t)xj_iaddr(tr);
        }
    }
    xj_sync(xj_d + xj_gepi, (uint32_t)(e.p - (xj_d + xj_gepi)));
    xj_used = (uint32_t)((e.p - xj_d + 3) & ~3);
}
static void xj_start(void)                              /* empty cache (all pieces): the first piece again */
{
    xj_gen = t18_flash_gen; xj_wn = t18_flash_wn; memset(xj_codem, 0, sizeof xj_codem);
    if (!xj_nreg) { xj_nreg = 1; xj_reg[0].d = xj_d; xj_reg[0].n = XJ_CODE; xj_reg[0].pool = XJ_POOL; xj_reg[0].ext = xj_ext; if (!xj_ext) xj_ioff = (uintptr_t)xj_i - (uintptr_t)xj_d; }
    xj_region(0);
    xj_dclear();                                        /* (with the leaf trampoline's entries) */
}
uint8_t *xj_i2d_pub(uint32_t i) { return xj_i2d(i); }
/* the piece holding data address p (-1: none); J reach between two code addresses */
static int xj_regof(const uint8_t *p) { for (int r = 0; r < xj_nreg; r++) if (p >= xj_reg[r].d && p < xj_reg[r].d + xj_reg[r].n) return r; return -1; }
static inline int xj_jreach(const uint8_t *from, const uint8_t *to) { int32_t o = (int32_t)(to - from) - 4; return o >= -131072 && o < 131072; }
static void xj_flush(void) { xj_dclear(); memset(xj_ioset, 0, XJ_IOSET * 4); if (++xj_tgen == 0) { memset(xj_tab, 0, XJ_HASH * sizeof(xj_ent)); xj_tgen = 1; } xj_start(); xj_nlk = 0; t18_xj_flushes++; }
static void xj_unlink_all(void)
{
    xj_dclear();
    for (uint32_t i = 0; i < xj_nlk; i++) {
        memcpy(xj_lk[i].slot, xj_lk[i].orig, 3);
        if (xj_lk[i].lit) *xj_lk[i].lit = 1u;
        xj_sync(xj_lk[i].slot, 3); if (xj_lk[i].lit) xj_sync((const uint8_t *)xj_lk[i].lit, 4);
    }
    xj_nlk = 0;
    __asm__ volatile("memw"); __asm__ volatile("isync");
}

/* ---- translation ---- */
typedef struct {
    xe_t e;
    uint8_t *pool_d; uint8_t *code_d; int nlit; uint32_t lit[XJ_NLIT];
    uint32_t start;
    struct { uint8_t *at; uint32_t npc; uint32_t cyc; int narrow; } ex[XJ_MAXI * 4]; int nex;   /* early exits to patch */
    struct { uint8_t *jat, *back; int8_t ra, rv, load; uint32_t info, ipc; } io[XJ_MAXI]; int nio;   /* device accesses (out of line) */
    uint8_t *exstub[XJ_MAXI * 4];                                                                /* (identical exits share one) */
    uint8_t *epi;                    /* exit without a link (a11 = 0 already) */
    uint8_t *epil;                   /* exit of a linkable jump: a11 = offset of its slot from code_d -> instruction address */
} xj_tr;
#define RO(r) ((r) * 4)              /* guest register r in c->r[] */
static void xj_epi(xe_t *e)                             /* exit: a9 npc, a10 cycles of this block, a11 link slot (or 0) */
{
    xe_s32i(e, 4, 3, XO_FNZ); xe_s32i(e, 5, 3, XO_FC); xe_s32i(e, 6, 3, XO_FV);
    xe_s32i(e, T0, 3, XO_NPC); xe_s32i(e, T2, 3, XO_SLOT);
    xe_l32i(e, T3, 3, XO_CYC); xe_add(e, T3, T3, T1); xe_s32i(e, T3, 3, XO_CYC);
    xe_retw_n(e);
}
/* a 32-bit constant into register r (literal pool before the code) */
static void xj_const(xj_tr *t, int r, uint32_t v)
{
    if ((int32_t)v >= -2048 && (int32_t)v <= 2047) { xe_movi(&t->e, r, (int)v); return; }
    uint32_t *pool = (uint32_t *)(void *)xj_d, i, h = (v * 2654435761u) >> (32 - XJ_PHBITS);   /* index: XJ_PHN slots, pool index + 1 */
    for (;;) {
        uint32_t x = xj_ph[h];
        if (!x) {
            if (xj_npool + xj_ndyn >= XJ_POOL) { t->e.over = 1; return; }
            i = xj_npool; xj_pooltouch(i); pool[xj_npool++] = v; xj_ph[h] = (uint16_t)(i + 1u); break;
        }
        if (pool[x - 1u] == v) { i = x - 1u; break; }
        h = (h + 1u) & (XJ_PHN - 1u);
    }
    xe_l32r(&t->e, r, xj_iaddr((uint8_t *)&pool[i]), xj_iaddr(t->e.p));
}
/* leave the block: next pc npc, cycles used cyc (both constants) */
static void xj_exit_const(xj_tr *t, uint32_t npc, uint32_t cyc)
{
    xj_const(t, T0, npc); xe_movi(&t->e, T1, (int)cyc);
    /* the J below is the link slot: its instruction address goes to x->slot (literal: the next instruction is 3 bytes
     * after this l32r) */
    int32_t off = (int32_t)(t->e.p + 3 - t->code_d);             /* the J follows this movi (3 bytes) */
    if (cyc && off > 0 && off <= 2047) { xe_movi(&t->e, T2, (int)off); xe_j(&t->e, (int)(t->epil - t->e.p) - 4); }
    else { xe_movi(&t->e, T2, 0); xe_j(&t->e, (int)(t->epi - t->e.p) - 4); }
}
/* leave at npc, which the interpreter runs (one instruction), then it looks for a block right after it (a11 = 2) */
static void xj_exit_one(xj_tr *t, uint32_t npc, uint32_t cyc)
{
    xj_const(t, T0, npc); xe_movi(&t->e, T1, (int)cyc); xe_movi(&t->e, T2, 2); xe_j(&t->e, (int)(t->epi - t->e.p) - 4);
}
/* leave with a next pc known only at run time (T0): a predicted link. The exit remembers one target (a literal, set by
 * xj_link) and jumps to that block's stub when T0 matches; otherwise (or not linked yet) it leaves, linkable again
 * (the slot is the l32r: C sees its opcode and updates the literal + the J). */
static void xj_exit_dyn(xj_tr *t, uint32_t cyc)
{
    xe_t *e = &t->e;
    xe_movi(e, T1, (int)cyc);
    int32_t off = (int32_t)(e->p - t->code_d);
    if (!cyc || off <= 0 || off > 2047 || xj_npool + xj_ndyn >= XJ_POOL) { xe_movi(e, T2, 0); xe_j(e, (int)(t->epi - e->p) - 4); return; }
    uint32_t *pool = (uint32_t *)(void *)xj_d, li = XJ_POOL - 1u - xj_ndyn++;
    pool[li] = 1u; xj_pooltouch(li);                       /* (no pc is 1) */
    xe_l32r(e, T3, xj_iaddr((uint8_t *)&pool[li]), xj_iaddr(e->p));
    xe_movi(e, T2, (int)off);
    xe_br(e, XB_BNE, T0, T3, 2);                           /* over the J */
    xe_j(e, (int)(t->epil - e->p) - 4);                    /* the link slot */
    uint32_t gd = xj_tr_arm ? xj_gda : xj_gdt;
    if (gd && (int32_t)(e->p - t->epil) + 12 < 2040) {
        /* (2026-12-03) not the predicted target: not linked yet (literal 1) -> C (links it); else the dispatch table */
        xe_addi(e, T4, T3, -1); xe_beqz(e, T4, (int)(t->epil - e->p) - 4);
        xe_j(e, (int)(xj_d + gd - e->p) - 4);
    } else xe_j(e, (int)(t->epil - e->p) - 4);
}
/* C: a predicted exit (xj_exit_dyn) whose target cannot be linked (a native leaf, not translated, a stop): mark its
 * literal 3 (no pc: pcs are even, mode switches 1 mod 4) so its misses use the dispatch table from now on */
static void xj_dynmark(uint32_t slot_i)
{
    if (slot_i < 16u) return;
    uint8_t *slot_d = xj_i2d(slot_i);
    int sr = xj_regof(slot_d);
    if (sr < 0 || slot_d + 12 > xj_reg[sr].d + xj_reg[sr].n || (slot_d[0] & 0xFu) != 1u) return;
    int32_t imm = (int16_t)(uint16_t)((uint32_t)slot_d[1] | (uint32_t)slot_d[2] << 8);
    uint32_t li = ((slot_i + 3u) & ~3u) + (uint32_t)(imm * 4);
    uint32_t *dlit = (uint32_t *)(void *)xj_i2d(li);
    if ((uint8_t *)dlit < xj_reg[sr].d || (uint8_t *)dlit >= xj_reg[sr].d + xj_reg[sr].pool * 4 || *dlit != 1u) return;
    __asm__ volatile("memw"); *dlit = 3u; xj_sync((const uint8_t *)dlit, 4);
}
/* C: this block may be entered from the dispatch table (it would run it itself here) */
static inline void xj_dispadd(uint32_t key, const xj_ent *b)
{
    if (!xj_dtab || b->maxcyc > 0x7FFFu) return;
    uint32_t *d = (uint32_t *)(void *)(xj_dtab + (((key & 1u) ? (key >> 2) : (key >> 1)) & (XJ_DT - 1u)) * 16u);
    if ((d[0] == key && d[1] == b->body) || (d[0] && (d[0] == t18_lf_gb || d[0] == t18_lf_c4))) return;
    d[0] = 0; d[1] = b->body; d[2] = b->maxcyc; d[0] = key; t18_xj_dadd++;
}
/* a conditional jump to an early exit (patched when the exits are placed after the code) */
static void xj_exit_if(xj_tr *t, int kind, int as, int at, uint32_t npc, uint32_t cyc)
{
    if (t->nex >= (int)(sizeof t->ex / sizeof t->ex[0])) { t->e.over = 1; return; }
    t->ex[t->nex].at = t->e.p; t->ex[t->nex].npc = npc; t->ex[t->nex].cyc = cyc; t->ex[t->nex].narrow = kind; t->nex++;
    if (kind >= 100) xe_bnez(&t->e, as, 0);              /* 100: bnez as (12-bit reach) */
    else if (kind >= 50) xe_beqz(&t->e, as, 0);          /* 50: beqz as */
    else {                                                /* bgeu: "bltu over; j exit" (the J reaches anywhere) */
        int inv = kind == XB_BGEU ? XB_BLTU : kind == XB_BLTU ? XB_BGEU : kind == XB_BEQ ? XB_BNE : XB_BEQ;
        t->nex--;                                         /* (re-recorded at the J) */
        xe_br(&t->e, inv, as, at, 2);                     /* skip the next 3-byte J */
        t->ex[t->nex].at = t->e.p; t->ex[t->nex].npc = npc; t->ex[t->nex].cyc = cyc; t->ex[t->nex].narrow = 0; t->nex++;
        xe_j(&t->e, 0);
    }
}
/* guest address in register ra -> host address in register rh for an n-byte RAM access, else leave the block;
 * ROM too when load. Clobbers T5, T6. */
static void xj_addr(xj_tr *t, int ra, int rh, int n, int load, uint32_t ipc, uint32_t cyc)
{
    xe_t *e = &t->e;
    if (n > 1) { xe_extui(e, T5, ra, 0, n == 4 ? 2 : 1); xj_exit_if(t, 100, T5, 0, ipc, cyc); }   /* unaligned: thumb_run */
    xe_sub(e, T5, ra, 7);                                 /* o = a - 0xF8000000 */
    xe_l32i(e, T6, 3, XO_KSIZE);
    if (!load) { xj_exit_if(t, XB_BGEU, T5, T6, ipc, cyc); xe_add(e, rh, T5, 8); return; }
    /* RAM: o < size - 3 -> host = kHost + o; else ROM: fblk[(a - 0x20000000) >> 16] */
    uint8_t *b1 = e->p; xe_br(e, XB_BGEU, T5, T6, 0);    /* to the ROM part */
    xe_add(e, rh, T5, 8);
    uint8_t *b2 = e->p; xe_j(e, 0);                       /* over it */
    { int32_t off = (int32_t)(e->p - b1) - 4; xe_t f = { b1, b1 + 3, 0 }; xe_br(&f, XB_BGEU, T5, T6, off); }
    xe_l32i(e, T6, 3, XO_KF); xe_sub(e, T5, ra, T6);
    xe_l32i(e, T6, 3, XO_KF8M); xj_exit_if(t, XB_BGEU, T5, T6, ipc, cyc);
    xe_extui(e, T6, T5, 16, 7); xe_l32i(e, rh, 3, XO_KFBLK);
    xe_addx4(e, T6, T6, rh);                              /* &t18_fblk[index] */
    xe_l32i(e, T6, T6, 0);
    xj_exit_if(t, 50, T6, 0, ipc, cyc);                   /* erased block: thumb_run */
    xe_extui(e, T5, T5, 0, 16); xe_add(e, rh, T5, T6);
    { int32_t off = (int32_t)(e->p - b2) - 4; xe_t f = { b2, b2 + 3, 0 }; xe_j(&f, off); }
}
/* 2026-12-03: device accesses from translated code. xj_io runs the access as the interpreter's rd32/rd16/rd8 /
 * wr32/wr16/wr8 do for an address that is neither RAM nor mapped flash, with the cycle count the interpreter would
 * have at that instruction; x->stop when the outer loop must act (an interrupt it takes, the clock changed). */
/* (2026-12-03 v2, smaller code) every load/store that is not a plain aligned RAM access comes here through the shared
 * routine (xj_gio): x->svi = info (bits 0-2 size, 3 store, 4 sign-extend, 5-9 rd+1, 10-14 writeback reg+1, 15-17
 * cycles of the instruction, 18 ARM, 19-31 the block's cycles before it), x->svipc its pc, x->sva the address,
 * x->svv the value (store) / the result (load), x->sv0 the writeback value. Returns 0 = go on (result in x->svv),
 * 2 = leave before the instruction (the interpreter runs it: unaligned, the RAM's last bytes), 3 = done, leave after
 * it (an interrupt to take / the clock changed: registers written here). Same accesses, same cycles as before. */
int tg18_sf_fast(void *ctx, uint32_t a, uint32_t *v, int wr);
static uint32_t xj_io2(arm7_t *c, xj_ctx *x)
{
    uint32_t a = x->sva, info = x->svi, sz = info & 7u, cyc = info >> 19, r = 0;
    t18_io2_n[sz == 0u ? 0 : (info & 8u) ? 1 : (a - x->kF < x->kF8M) ? 2 : (a - x->kG < T18_SRAM_SIZE) ? 3 : 4]++;
    if (sz == 0u) {   /* MSR cpsr_c (exec_arm: set_cpsr; user mode: no change) */
        uint32_t cps = c->cpsr, nv = (cps & ~0xFFu) | (x->svv & 0xFFu);
        if ((cps & 0x1Fu) == 0x10u) return 0u;
        if ((nv ^ cps) & 0x3Fu) { x->svnpc = x->svipc; x->svcyc = cyc; return 2u; }   /* mode / T: the interpreter */
        c->cpsr = nv;
        if (c->halted || (c->fiq_line && !(nv & ARM7_F)) || (c->irq_line && !(nv & ARM7_I))) {
            x->stop = 1u; x->svnpc = x->svipc + 4u; x->svcyc = cyc + 1u; return 3u;
        }
        return 0u;
    }
    if ((sz == 4u && (a & 3u)) || (sz == 2u && (a & 1u)) || a - x->kG < x->kSizeM3 + 3u) {
        x->svnpc = x->svipc; x->svcyc = cyc; return 2u;
    }
    if (!(info & 8u)) {
        uint32_t fo = a - x->kF;
        if (fo < x->kF8M) {
            const uint8_t *b = ((const uint8_t *const *)(uintptr_t)x->kFblk)[(fo >> 16) & 127u];
            if (b) {
                b += fo & 0xFFFFu;
                if (sz == 4u) r = *(const uint32_t *)(const void *)b;
                else if (sz == 2u) { r = *(const uint16_t *)(const void *)b; if (info & 16u) r = (uint32_t)(int32_t)(int16_t)r; }
                else { r = *b; if (info & 16u) r = (uint32_t)(int32_t)(int8_t)r; }
                x->svv = r; return 0;
            }
        }
    }
    if (sz == 4u && (a == 0xD0000064u || a - 0xC0150000u < 0x20u)) {   /* (2026-12-03) the flash port: straight, as io_rd / io_wr */
        uint32_t v = x->svv;
        if (a == 0xD0000064u) { if (info & 8u) goto generic; r = 0; x->svv = 0; goto io_done; }
        if (tg18_sf_fast(c->ctx, a, &v, (info & 8u) ? 1 : 0)) { if (!(info & 8u)) { r = v; x->svv = v; } goto io_done; }
    }
generic:
    c->cycles = x->base + (uint64_t)(uint32_t)(x->left0 - x->left + (int32_t)(x->cyc + cyc)) * x->mult;
    if (info & 8u) c->wr(c->ctx, a, sz == 4u ? x->svv : sz == 2u ? (x->svv & 0xFFFFu) : (x->svv & 0xFFu), (int)sz);
    else {
        r = c->rd(c->ctx, a, (int)sz);
        if (sz == 2u) { r &= 0xFFFFu; if (info & 16u) r = (uint32_t)(int32_t)(int16_t)r; }
        else if (sz == 1u) { r &= 0xFFu; if (info & 16u) r = (uint32_t)(int32_t)(int8_t)r; }
        x->svv = r;
    }
io_done:
    c->attn = c->irq_line | c->fiq_line | c->halted;
    if ((c->attn && (c->halted || (c->fiq_line && !(c->cpsr & ARM7_F)) || (c->irq_line && !(c->cpsr & ARM7_I)))) || c->cyc_mult != x->mult) {
        x->stop = 1u;
        uint32_t rd = (info >> 5) & 31u, wb = (info >> 10) & 31u;
        if (!(info & 8u) && rd) c->r[rd - 1u] = r;
        if (wb) c->r[wb - 1u] = x->sv0;
        x->svnpc = x->svipc + ((info & (1u << 18)) ? 4u : 2u); x->svcyc = cyc + ((info >> 15) & 7u);
        return 3u;
    }
    return 0u;
}
/* (2026-12-03) the native leaf routines (getbit / cmp4, see thumb_run's leafcheck) called straight from a translated BL:
 * x->svi = the block's cycles up to and including the BL, x->svipc = the routine. Exactly what leafcheck does, with the
 * budget the interpreter would have there. 0 = done (registers, flags, stack, x->cyc), 1 = not here (C does the call). */
static uint32_t xj_leaf(arm7_t *c, xj_ctx *x)
{
    uint32_t *R = c->r, pc = x->svipc;
    int32_t left = x->left - (int32_t)(x->cyc + x->svi);
    uint32_t len = pc == t18_lf_gb ? 0x2Eu : 0x46u;
    if (!pc || (pc != t18_lf_gb && pc != t18_lf_c4) || !(R[14] & 1u)) { t18_xj_lfail[0]++; return 1u; }
    if (xj_stops[0] - pc < len || xj_stops[1] - pc < len || xj_stops[2] - pc < len) { t18_xj_lfail[1]++; return 1u; }
    uint32_t sp = R[13], so = sp - 8u - 0xF8000000u, cyc, fnz = x->fnz, fc = x->fc, fv = x->fv;
    if ((sp & 3u) || so >= T18_SRAM_SIZE - 7u) return 1u;
#define XL_SUB(a, b) do { uint32_t a_ = (a), b_ = (b), r_ = a_ - b_; fnz = r_; fc = a_ >= b_; fv = ((a_ ^ b_) & (a_ ^ r_)) >> 31; } while (0)
    if (pc == t18_lf_gb) {
        uint32_t nn = R[0];
        if (nn <= 0x1Du) {
            if (left < 39) { t18_xj_lfail[2]++; return 1u; }
            const uint8_t *m = tf_rd(t18_lf_gb_base + t18_lf_gb_off + (nn >> 3), 1);
            if (!m) return 1u;
            uint32_t v = (uint32_t)*m >> (nn & 7u);
            R[3] = v; R[2] = nn & 7u; R[0] = v & 1u; R[12] = t18_lf_gb_off;
            fnz = R[0]; fc = 0; fv = 0; cyc = 39;
        } else {
            if (left < 19) return 1u;
            R[2] = nn; R[0] = 0; XL_SUB(nn, 0x1Du); cyc = 19;
        }
    } else {
        uint32_t p = R[0], ref = t18_lf_c4_base + t18_lf_c4_off;
        if (left < 84) { t18_xj_lfail[2]++; return 1u; }
        const uint8_t *d = tf_rd(p, 1), *d1 = tf_rd(p + 1u, 1), *d2 = tf_rd(p + 2u, 1), *d3 = tf_rd(p + 3u, 1);
        const uint8_t *f = tf_rd(ref, 1), *f1 = tf_rd(ref + 1u, 1), *f2 = tf_rd(ref + 2u, 1), *f3 = tf_rd(ref + 3u, 1);
        if (!d || !d1 || !d2 || !d3 || !f || !f1 || !f2 || !f3) return 1u;
        const uint8_t *dd[3] = { d1, d2, d3 }, *ff[3] = { f1, f2, f3 };
        if (*d != *f) { R[2] = *d; R[3] = *f; XL_SUB(*d, *f); fnz = 1; R[0] = 1; cyc = 33; }
        else {
            uint32_t i = 0;
            for (; i < 3; i++) if (*dd[i] != *ff[i]) break;
            if (i < 3) { R[2] = *ff[i]; R[3] = i; XL_SUB(*dd[i], *ff[i]); fnz = 1; R[0] = 1; cyc = 48u + 18u * i; }
            else { R[2] = *ff[2]; R[3] = 3; fnz = 0; fc = 1; fv = 0; R[0] = 0; cyc = 82; }
        }
    }
#undef XL_SUB
    st32(t18_sram + so, R[4]); st32(t18_sram + so + 4u, R[14]);
    R[1] = R[14];
    x->fnz = fnz; x->fc = fc; x->fv = fv; x->cyc += cyc; t18_xj_leafn++;
    return 0u;
}
static void xj_ldst(xe_t *e, int load, int n, int sgn, int rv, int rb)
{
    if (load) {
        if (n == 4) xe_l32i(e, rv, rb, 0);
        else if (n == 2) { if (sgn) xe_l16si(e, rv, rb, 0); else xe_l16ui(e, rv, rb, 0); }
        else { xe_l8ui(e, rv, rb, 0); if (sgn) { xe_slli(e, rv, rv, 24); xe_srai(e, rv, rv, 24); } }
    } else { if (n == 4) xe_s32i(e, rv, rb, 0); else if (n == 2) xe_s16i(e, rv, rb, 0); else xe_s8i(e, rv, rb, 0); }
}
static inline void xj_patch_br(uint8_t *at, uint8_t *to, int kind, int as, int at_)
{
    int32_t off = (int32_t)(to - at) - 4; xe_t f = { at, at + 3, 0 };
    if (kind == 1) xe_beqz(&f, as, off); else if (kind == 2) xe_j(&f, off); else xe_br(&f, XB_BGEU, as, at_, off);
}
/* a load / store of n bytes at the guest address in register ra (value in / to register rv): RAM (and flash for loads)
 * directly, devices out of line through xj_io; unaligned and the RAM's last 3 bytes: the interpreter (early exit).
 * rd / wbrn: guest registers a load writes / that get T3 (ARM writeback) - written by the out-of-line code when a
 * device access stops the block right after this instruction (npc, cycstop: where and with which cycles). */
static void xj_mem(xj_tr *t, int ra, int n, int load, int sgn, int rv, uint32_t ipc, uint32_t cyc, uint32_t npc, uint32_t cycstop, int rd, int wbrn)
{
    xe_t *e = &t->e; uint8_t *p0_ = e->p;
    if (t->nio >= XJ_MAXI) { e->over = 1; return; }
    /* (2026-12-03 v2) inline only the aligned RAM access; anything else jumps to a small stub after the block
     * (xj_io_stubs), which calls xj_io2 through the shared routine. Was ~120 bytes per access, now ~45. */
    int k = t->nio++;
    uint8_t *ba = 0;
    if (n > 1) { xe_extui(e, T5, ra, 0, n == 4 ? 2 : 1); ba = e->p; xe_bnez(e, T5, 0); }
    xe_sub(e, T5, ra, 7);
    xe_l32i(e, T6, 3, XO_KSIZE);
    xe_br(e, XB_BLTU, T5, T6, 2);                          /* RAM: over the J below */
    t->io[k].jat = e->p; xe_j(e, 0);
    if (ba) { int32_t off = (int32_t)(t->io[k].jat - ba) - 4; xe_t f = { ba, ba + 3, 0 }; xe_bnez(&f, T5, off); }
    xe_add(e, T2, T5, 8); xj_ldst(e, load, n, sgn, rv, T2);
    t->io[k].back = e->p;
    t->io[k].ra = (int8_t)ra; t->io[k].rv = (int8_t)rv; t->io[k].load = (int8_t)load; t->io[k].ipc = ipc;
    uint32_t ds = cycstop - cyc;
    if (ds > 7u || cyc > 8191u || rd > 15 || wbrn > 15) { e->over = 1; return; }
    t->io[k].info = (uint32_t)n | (load ? 0u : 8u) | (sgn ? 16u : 0u) | ((uint32_t)(rd + 1) << 5) | ((uint32_t)(wbrn + 1) << 10)
                  | (ds << 15) | (npc - ipc == 4u ? 1u << 18 : 0u) | (cyc << 19);
    t18_xj_bb[0] += (uint32_t)(e->p - p0_); t18_xj_bb[6]++;
}
static void xj_msr(xj_tr *t, int rv, uint32_t ipc, uint32_t cyc, uint32_t npc)
{
    xe_t *e = &t->e;
    if (t->nio >= XJ_MAXI || cyc > 8191u) { e->over = 1; return; }
    int k = t->nio++;
    t->io[k].jat = e->p; xe_j(e, 0);
    t->io[k].back = e->p;
    t->io[k].ra = (int8_t)rv; t->io[k].rv = (int8_t)rv; t->io[k].load = 0; t->io[k].ipc = ipc;
    t->io[k].info = 0u | 8u | (1u << 15) | (npc - ipc == 4u ? 1u << 18 : 0u) | (cyc << 19);   /* size 0 = MSR, 1 cycle */
}
/* the out-of-line part of each load/store (after the block's exits): save the address (and value), info, where to come
 * back, the pc -> the shared routine; loads come back through "result -> rv" */
static void xj_io_stubs(xj_tr *t)
{
    xe_t *e = &t->e;
    for (int k = 0; k < t->nio && !e->over; k++) {
        uint8_t *stub = e->p;
        int rv = t->io[k].rv;
        xe_s32i(e, t->io[k].ra, 3, XO_SVA);
        if (!t->io[k].load) xe_s32i(e, rv, 3, XO_SVV);
        uint8_t *back2 = t->io[k].back;
        uint8_t *lb = 0;
        xj_const(t, T5, t->io[k].info);
        lb = e->p; xj_const(t, T6, 0x7FFFFFFFu);              /* placeholder: patched below (its literal slot) */
        xj_const(t, T0, t->io[k].ipc);
        xe_j(e, (int)(xj_d + xj_gio - e->p) - 4);
        if (t->io[k].load) { back2 = e->p; xe_l32i(e, rv, 3, XO_SVV); xe_j(e, (int)(t->io[k].back - e->p) - 4); }
        /* the back address literal: a fresh pool word, set now */
        {   if (xj_npool + xj_ndyn >= XJ_POOL) { e->over = 1; break; }
            uint32_t *pool = (uint32_t *)(void *)xj_d, i = xj_npool++;
            xj_pooltouch(i); pool[i] = (uint32_t)(uintptr_t)xj_iaddr(back2);
            xe_t f = { lb, lb + 3, 0 }; xe_l32r(&f, T6, xj_iaddr((uint8_t *)&pool[i]), xj_iaddr(lb)); }
        { int32_t off = (int32_t)(stub - t->io[k].jat) - 4; xe_t f = { t->io[k].jat, t->io[k].jat + 3, 0 }; xe_j(&f, off); }
    }
}
/* the shared slow load/store routine (once per cache): T5 info, T6 where to go back, T0 the pc, SVA/SVV set */
static void xj_gio_emit(xe_t *e)
{
    uint32_t *pool = (uint32_t *)(void *)xj_d, i = xj_npool++;
    xj_pooltouch(i); pool[i] = (uint32_t)(uintptr_t)&xj_io2;
    xe_s32i(e, T3, 3, XO_SV0); xe_s32i(e, T5, 3, XO_SVI); xe_s32i(e, T6, 3, XO_SVBACK); xe_s32i(e, T0, 3, XO_SVIPC);
    xe_l32r(e, T6, xj_iaddr((uint8_t *)&pool[i]), xj_iaddr(e->p));
    xe_mov(e, 10, 2); xe_mov(e, 11, 3);
    xe_24(e, 0x0000E0u | (15u << 8));                      /* callx8 a15: a10 = 0 / 2 / 3 */
    xe_l32i(e, 8, 3, XO_KHOST); xe_l32i(e, T3, 3, XO_SV0);
    uint8_t *bx = e->p; xe_bnez(e, T1, 0);
    xe_l32i(e, T6, 3, XO_SVBACK);
    xe_24(e, 0x0000A0u | (15u << 8));                      /* jx a15 */
    { int32_t off = (int32_t)(e->p - bx) - 4; xe_t f = { bx, bx + 3, 0 }; xe_bnez(&f, T1, off); }
    xe_mov(e, T2, T1); xe_l32i(e, T0, 3, XO_SVNPC); xe_l32i(e, T1, 3, XO_SVCYC);
    xe_j(e, (int)(xj_d + xj_gepi - e->p) - 4);
}
/* 2026-12-02: flags only where something reads them. Each block is translated twice: pass 0 notes per instruction
 * which flags it writes (W), reads (R: also every early exit and the block's end, which store all flags) and kills
 * (K: W unless conditional); pass 1 emits only the flags still live after the instruction (xj_fl: 1 N/Z, 2 C, 4 V). */
static uint32_t xj_fl = 7, xj_pass = 1, xj_nins;
static uint8_t xj_W[XJ_MAXI + 2], xj_R[XJ_MAXI + 2], xj_K[XJ_MAXI + 2], xj_need[XJ_MAXI + 2];
static void xj_live(void)
{
    uint32_t live = 7;
    for (int i = (int)xj_nins - 1; i >= 0; i--) { xj_need[i] = (uint8_t)(xj_W[i] & live); live = (live & ~xj_K[i]) | xj_R[i]; }
}
#define XNZ(r) do { if (xj_fl & 1u) xe_mov(e, 4, (r)); } while (0)
/* flags of an addition / subtraction res = a +/- b (registers) */
static void xj_addflags(xj_tr *t, int res, int a, int b)
{
    xe_t *e = &t->e;
    if (xj_fl & 2u) xe_saltu(e, 5, res, a);
    if (xj_fl & 4u) { xe_xor(e, T3, a, res); xe_xor(e, T4, b, res); xe_and(e, T3, T3, T4); xe_extui(e, 6, T3, 31, 1); }
    if (xj_fl & 1u) xe_mov(e, 4, res);
}
static void xj_subflags(xj_tr *t, int res, int a, int b)
{
    xe_t *e = &t->e;
    if (xj_fl & 2u) { xe_saltu(e, 5, a, b); xe_neg(e, 5, 5); xe_addi(e, 5, 5, 1); }
    if (xj_fl & 4u) { xe_xor(e, T3, a, b); xe_xor(e, T4, a, res); xe_and(e, T3, T3, T4); xe_extui(e, 6, T3, 31, 1); }
    if (xj_fl & 1u) xe_mov(e, 4, res);
}
/* Thumb: flags written / read (an instruction that can leave the block early reads all) */
static void xj_tclass(uint32_t op, uint8_t *w, uint8_t *r)
{
    uint32_t g = op >> 11;
    *w = 0; *r = 7;
    switch (g) {
    case 0: *w = ((op >> 6) & 31) ? 3 : 1; *r = 0; return;
    case 1: case 2: *w = 3; *r = 0; return;
    case 3: case 5: case 6: case 7: *w = 7; *r = 0; return;
    case 4: *w = 1; *r = 0; return;
    case 8:
        if (!(op & (1u << 10))) {
            uint32_t sub = (op >> 6) & 15;
            if (sub >= 2 && sub <= 7) return;
            *w = (sub >= 9 && sub <= 11) ? 7 : 1; *r = 0; return;
        }
        if ((op >> 10) == 0x11) {
            uint32_t rd = (op & 7) | ((op >> 4) & 8), sub = (op >> 8) & 3;
            if (rd == 15 || sub == 3) return;
            if (sub == 1) { *w = 7; *r = 0; return; }
            *r = 0; return;
        }
        return;
    case 9: case 20: case 21: case 30: *r = 0; return;
    case 22: case 23: if ((op & 0xFF00) == 0xB000) *r = 0; return;
    default: return;
    }
}

/* a stop address within the instruction at a (size sz): 1 = end the block before it, -1 = inside the first instruction
 * (no block here), 0 = none (a stop exactly at the block's start is fine) */
static inline int xj_stop_in(uint32_t a, uint32_t sz, uint32_t ni)
{
    for (int i = 0; i < 3; i++) {
        uint32_t d = xj_stops[i] - a;
        if (d < sz) { if (ni) return 1; if (d) return -1; }
    }
    return 0;
}
/* RAM code (2026-12-02): a copy of the guest code after the exits, then the block's entry check that the code is
 * unchanged (C and links enter there). Changed -> it leaves with a11 = 1 ("stale"), npc = its pc, no cycles.
 * Returns the check's address (0 = no room). */
static uint8_t *xj_ramcheck(xj_tr *t, uint32_t pc, uint32_t len, uint8_t *body, const uint8_t **copy)
{
    xe_t *e = &t->e;
    uint32_t o = pc - 0xF8000000u, s0 = pc & 2u, e0 = s0 + len, q = s0;
    uint8_t *cp = (uint8_t *)(((uintptr_t)e->p + 3u) & ~(uintptr_t)3u);
    if (cp + s0 + len + 8 > e->end) { e->over = 1; return 0; }
    memcpy(cp + s0, t18_sram + o, len);
    *copy = cp + s0;
    e->p = (uint8_t *)(((uintptr_t)(cp + e0) + 3u) & ~(uintptr_t)3u);
    uint8_t *check = e->p;
    xj_const(t, T0, o & ~3u); xe_add(e, T0, T0, 8);       /* the guest code (word aligned) */
    xj_const(t, T1, (uint32_t)(uintptr_t)cp);              /* its copy */
    /* (2026-12-03: a small loop instead of 4 instructions per word - RAM blocks were up to half checks, and the cache
     * overflowed in busy scenes) partial halfwords at the ends first, then the whole words */
    uint32_t qa = (s0 + 3u) & ~3u, qb = e0 & ~3u; (void)q;
    uint8_t *bx[4]; int nb = 0;
    if (s0 & 2u) { xe_l16ui(e, T2, T0, (int)s0); xe_l16ui(e, T3, T1, (int)s0); bx[nb++] = e->p; xe_br(e, XB_BNE, T2, T3, 0); }
    if ((e0 & 2u) && qb >= qa) { xe_l16ui(e, T2, T0, (int)qb); xe_l16ui(e, T3, T1, (int)qb); bx[nb++] = e->p; xe_br(e, XB_BNE, T2, T3, 0); }
    if (qb > qa) {
        if (qa) { xe_addi(e, T0, T0, (int)qa); xe_addi(e, T1, T1, (int)qa); }
        xe_movi(e, T4, (int)(qb - qa)); xe_add(e, T4, T4, T1);
        uint8_t *lp = e->p;
        xe_l32i(e, T2, T0, 0); xe_l32i(e, T3, T1, 0); bx[nb++] = e->p; xe_br(e, XB_BNE, T2, T3, 0);
        xe_addi(e, T0, T0, 4); xe_addi(e, T1, T1, 4);
        xe_br(e, XB_BLTU, T1, T4, (int)(lp - e->p) - 4);
    }
    xe_j(e, (int)(body - e->p) - 4);
    for (int i = 0; i < nb; i++) { int32_t off = (int32_t)(e->p - bx[i]) - 4; xe_t f = { bx[i], bx[i] + 3, 0 }; xe_br(&f, XB_BNE, T2, T3, off); }
    xj_const(t, T0, pc); xe_movi(e, T1, 0); xe_movi(e, T2, 1); xe_j(e, (int)(t->epi - e->p) - 4);
    return e->over ? 0 : check;
}
/* flags (of w) the instruction at a must produce: read before being written again by the next instructions, or still
 * there where the block ends (look-ahead of up to 8 instructions in the same block; anything unclear = needed) */
static uint32_t xj_need_t(const uint8_t *k, uint32_t a, uint32_t pc, uint32_t ni, uint32_t w)
{
    uint32_t need = 0, left = w;
    for (uint32_t i = 1; i <= 8 && left; i++) {
        uint32_t b = a + 2 * i;
        if ((b >> 16) != (pc >> 16) || ni + i >= XJ_MAXI || xj_stop_in(b, 2, 1) || xj_isio(b)) return need | left;
        uint32_t op = (uint32_t)k[b & 0xFFFFu] | (uint32_t)k[(b & 0xFFFFu) + 1] << 8;
        uint8_t W, R; xj_tclass(op, &W, &R);
        need |= R & left; left &= ~(uint32_t)W;
        if (R == 7) return need | left;
    }
    return need | left;
}
/* translate the block at pc; 0 = nothing translatable there (one pass: see xj_translate) */
static int xj_translate1(uint32_t pc, xj_ent *ent)
{
    /* k + (a & 0xFFFF) = the code at a: a ROM block, or the guest RAM (its 64 KB half) */
    const uint8_t *k = pc - 0x20000000u < 0x800000u ? t18_fblk[(pc - 0x20000000u) >> 16]
                     : pc - 0xF8000000u < T18_SRAM_SIZE ? t18_sram + ((pc - 0xF8000000u) & ~0xFFFFu) : 0;
    int inram = pc - 0xF8000000u < T18_SRAM_SIZE;
    if (!k || (pc & 1u)) return 0;
    /* (2026-12-03) the work area in PSRAM: only used while translating, the internal RAM is for translated code */
    if (!xj_tp && !(xj_tp = heap_caps_malloc(sizeof(xj_tr), MALLOC_CAP_SPIRAM))) return 0;
    xj_tr *tp_ = xj_tp;
#define t (*tp_)
    memset(&t, 0, sizeof t);
    t.start = pc;
    t.pool_d = 0;
    t.code_d = xj_d + xj_used;
    t.e.p = t.code_d; t.e.end = xj_d + XJ_CODE; t.e.over = 0;
    xe_t *e = &t.e;
    /* (2026-12-03 v2) no prologue per block: entered through the shared one (xj_gpro) */
    t.epil = e->p;                                        /* linkable: a11 = slot offset -> + this block's address */
    xj_const(&t, T3, (uint32_t)(uintptr_t)xj_iaddr(t.code_d)); xe_add(e, T2, T2, T3);
    t.epi = xj_d + xj_gepi;                               /* exit (shared): a9 npc, a10 cycles of this block, a11 link slot (or 0) */
    xe_j(e, (int)(t.epi - e->p) - 4);
    uint8_t *body = e->p;

    uint32_t a = pc, cyc = 0, maxc = 0, ni = 0, end = 0, bl_lr = 0, have_bl = 0, kr3 = 0, kr3_ok = 0;   /* kr3: r3 = a known ROM constant */
    while (ni < XJ_MAXI && !end && !e->over) {
        if ((a >> 16) != (pc >> 16)) break;                /* stay in the 64 KB block */
        {   int sx = xj_stop_in(a, 2, ni);                  /* end before a stop address (or fail: one inside the first) */
            if (sx < 0) return 0;
            if (sx) break; }
        uint32_t op = (uint32_t)k[a & 0xFFFFu] | (uint32_t)k[(a & 0xFFFFu) + 1] << 8;
        uint32_t p2 = a + 2, n = 0, mx = 0;
        if (ni && xj_isio(a)) break;                       /* a device access (seen before): the interpreter does it */
        { uint8_t W, R; xj_tclass(op, &W, &R); xj_fl = W ? xj_need_t(k, a, pc, ni, W) : 0; }
        switch (op >> 11) {
        case 0: case 1: case 2: {
            uint32_t rd = op & 7, rs = (op >> 3) & 7, amt = (op >> 6) & 31, kind = op >> 11;
            xe_l32i(e, T0, 2, RO(rs));
            int wc = (xj_fl & 2u) != 0;
            if (kind == 0) { if (amt) { if (wc) xe_extui(e, 5, T0, 32 - amt, 1); xe_slli(e, T0, T0, (int)amt); } }
            else if (kind == 1) {
                if (!amt) { if (wc) xe_extui(e, 5, T0, 31, 1); xe_movi(e, T0, 0); }
                else { if (wc) xe_extui(e, 5, T0, amt - 1, 1); if (amt < 16) xe_srli(e, T0, T0, (int)amt); else xe_extui(e, T0, T0, (int)amt, 32 - (int)amt); }
            } else {
                if (!amt) { if (wc) xe_extui(e, 5, T0, 31, 1); xe_srai(e, T0, T0, 31); }
                else { if (wc) xe_extui(e, 5, T0, amt - 1, 1); xe_srai(e, T0, T0, (int)amt); }
            }
            xe_s32i(e, T0, 2, RO(rd)); XNZ(T0); n = 1; break;
        }
        case 3: {
            uint32_t rd = op & 7;
            xe_l32i(e, T0, 2, RO((op >> 3) & 7));
            if (op & (1u << 10)) xe_movi(e, T1, (int)((op >> 6) & 7)); else xe_l32i(e, T1, 2, RO((op >> 6) & 7));
            if (op & (1u << 9)) { xe_sub(e, T2, T0, T1); xj_subflags(&t, T2, T0, T1); }
            else { xe_add(e, T2, T0, T1); xj_addflags(&t, T2, T0, T1); }
            xe_s32i(e, T2, 2, RO(rd)); n = 1; break;
        }
        case 4: { xe_movi(e, T0, (int)(op & 0xFF)); xe_s32i(e, T0, 2, RO((op >> 8) & 7)); XNZ(T0); n = 1; break; }
        case 5: case 6: case 7: {
            uint32_t rd = (op >> 8) & 7;
            xe_l32i(e, T0, 2, RO(rd)); xe_movi(e, T1, (int)(op & 0xFF));
            if ((op >> 11) == 6) { xe_add(e, T2, T0, T1); xj_addflags(&t, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); }
            else { xe_sub(e, T2, T0, T1); xj_subflags(&t, T2, T0, T1); if ((op >> 11) == 7) xe_s32i(e, T2, 2, RO(rd)); }
            n = 1; break;
        }
        case 8:
            if (!(op & (1u << 10))) {
                uint32_t rd = op & 7, rs = (op >> 3) & 7, sub = (op >> 6) & 15;
                if (sub >= 2 && sub <= 7) { end = 2; break; }   /* shifts by register, adc, sbc: thumb_run */
                xe_l32i(e, T0, 2, RO(rd)); xe_l32i(e, T1, 2, RO(rs));
                n = 1;
                switch (sub) {
                case 0: xe_and(e, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); break;
                case 1: xe_xor(e, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); break;
                case 8: if (xj_fl & 1u) xe_and(e, 4, T0, T1); break;
                case 9: xe_movi(e, T0, 0); xe_sub(e, T2, T0, T1); xj_subflags(&t, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); break;
                case 10: xe_sub(e, T2, T0, T1); xj_subflags(&t, T2, T0, T1); break;
                case 11: xe_add(e, T2, T0, T1); xj_addflags(&t, T2, T0, T1); break;
                case 12: xe_or(e, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); break;
                case 13: xe_mull(e, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); n = 3; break;
                case 14: xe_movi(e, T3, -1); xe_xor(e, T3, T1, T3); xe_and(e, T2, T0, T3); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); break;
                case 15: xe_movi(e, T3, -1); xe_xor(e, T2, T1, T3); xe_s32i(e, T2, 2, RO(rd)); XNZ(T2); break;
                default: end = 2; break;
                }
                break;
            }
            if ((op >> 10) == 0x11) {
                uint32_t rd = (op & 7) | ((op >> 4) & 8), rs = (op >> 3) & 15, sub = (op >> 8) & 3;
                if (rd == 15 && (sub == 0 || sub == 2) && rs != 15) {   /* add pc, rs / mov pc, rs (jump tables): as exec_thumb */
                    xe_l32i(e, T0, 2, RO(rs));
                    if (sub == 0) { xj_const(&t, T1, p2 + 2); xe_add(e, T0, T0, T1); }
                    xe_movi(e, T1, -2); xe_and(e, T0, T0, T1);
                    cyc += 3; maxc += 3;
                    xj_exit_dyn(&t, cyc);
                    end = 1; ni++; a = p2; break;
                }
                if (rd == 15 || rs == 15) { end = 2; break; }
                if (sub == 3) {   /* BX (BLX: as thumb_run): odd target stays Thumb, even switches to ARM -> npc (t & ~3) | 1 */
                    xe_l32i(e, T0, 2, RO(rs));
                    if (op & 0x80) { xj_const(&t, T1, p2 | 1u); xe_s32i(e, T1, 2, RO(14)); }
                    xe_extui(e, T3, T0, 0, 1); xe_movi(e, T4, -2); xe_and(e, T4, T0, T4);
                    xe_movi(e, T5, -4); xe_and(e, T5, T0, T5); xe_addi(e, T5, T5, 1);
                    xe_moveqz(e, T4, T5, T3); xe_mov(e, T0, T4);
                    cyc += 3; maxc += 3;
                    xj_exit_dyn(&t, cyc);
                    end = 1; ni++; a = p2; break;
                }
                xe_l32i(e, T1, 2, RO(rs));
                if (sub == 0) { xe_l32i(e, T0, 2, RO(rd)); xe_add(e, T2, T0, T1); xe_s32i(e, T2, 2, RO(rd)); }
                else if (sub == 1) { xe_l32i(e, T0, 2, RO(rd)); xe_sub(e, T2, T0, T1); xj_subflags(&t, T2, T0, T1); }
                else xe_s32i(e, T1, 2, RO(rd));
                n = 1; break;
            }
            end = 2; break;
        case 9: {   /* ldr rd,[pc,#x]: a ROM literal is a constant (flash writes empty the cache) */
            uint32_t la = ((p2 + 2) & ~3u) + (op & 0xFF) * 4;
            const uint8_t *m = tf_rd(la, 4);
            if (!m) { end = 2; break; }
            if (la - 0x20000000u < 0x800000u) { xj_codemark(la); xj_const(&t, T0, ld32(m)); xe_s32i(e, T0, 2, RO((op >> 8) & 7)); n = 3; if (((op >> 8) & 7) == 3) { kr3 = ld32(m); kr3_ok = 2; } break; }
            /* a literal in RAM: read it at run time (RAM address constant) */
            xj_const(&t, T0, (uint32_t)(uintptr_t)m); xe_l32i(e, T0, T0, 0); xe_s32i(e, T0, 2, RO((op >> 8) & 7)); n = 3; break;
        }
        case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18: case 19: {
            uint32_t g = op >> 11, rd, sz, load, sgn = 0;
            /* the label routine's "strh r0,[r5]; adds r6,#1" (T18_RAW_LABEL notes its stores): thumb_run */
            if (op == 0x8028u && (a & 0xFFFFu) + 3u < 0x10000u && ((uint32_t)k[(a & 0xFFFFu) + 2] | (uint32_t)k[(a & 0xFFFFu) + 3] << 8) == 0x3601u) { end = 2; break; }
            if (g <= 11) {
                uint32_t kk = (op >> 9) & 7;
                rd = op & 7; xe_l32i(e, T0, 2, RO((op >> 3) & 7)); xe_l32i(e, T1, 2, RO((op >> 6) & 7)); xe_add(e, T0, T0, T1);
                static const uint8_t SZ[8] = { 4, 2, 1, 1, 4, 2, 1, 2 };
                sz = SZ[kk]; load = kk >= 3; sgn = kk == 3 || kk == 7;
            } else if (g <= 17) {
                static const uint8_t SZ[6] = { 4, 4, 1, 1, 2, 2 };
                sz = SZ[g - 12]; load = g & 1; rd = op & 7;
                xe_l32i(e, T0, 2, RO((op >> 3) & 7));
                uint32_t off = ((op >> 6) & 31) * sz;
                if (off) xe_addi(e, T0, T0, (int)off);
            } else {
                sz = 4; load = g & 1; rd = (op >> 8) & 7;
                xe_l32i(e, T0, 2, RO(13));
                uint32_t off = (op & 0xFF) * 4;
                if (off <= 127) { if (off) xe_addi(e, T0, T0, (int)off); } else { xe_movi(e, T1, (int)off); xe_add(e, T0, T0, T1); }
            }
            /* unaligned word / halfword: thumb_run (it rotates / aligns) */
            if (g < 18) {                              /* (not sp-relative: may be a device) */
                if (!load) xe_l32i(e, T1, 2, RO(rd));
                xj_mem(&t, T0, (int)sz, (int)load, (int)sgn, T1, a, cyc, p2, cyc + (load ? 3u : 2u), load ? (int)rd : -1, -1);
                if (load) { xe_s32i(e, T1, 2, RO(rd)); n = 3; } else n = 2;
                break;
            }
            xj_addr(&t, T0, T2, (int)sz, (int)load, a, cyc);
            if (load) {
                if (sz == 4) xe_l32i(e, T1, T2, 0);
                else if (sz == 2) { if (sgn) xe_l16si(e, T1, T2, 0); else xe_l16ui(e, T1, T2, 0); }
                else { xe_l8ui(e, T1, T2, 0); if (sgn) { xe_slli(e, T1, T1, 24); xe_srai(e, T1, T1, 24); } }
                xe_s32i(e, T1, 2, RO(rd)); n = 3;
            } else {
                xe_l32i(e, T1, 2, RO(rd));
                if (sz == 4) xe_s32i(e, T1, T2, 0); else if (sz == 2) xe_s16i(e, T1, T2, 0); else xe_s8i(e, T1, T2, 0);
                n = 2;
            }
            break;
        }
        case 20: xj_const(&t, T0, ((p2 + 2) & ~3u) + (op & 0xFF) * 4); xe_s32i(e, T0, 2, RO((op >> 8) & 7)); n = 1; break;
        case 21: { uint32_t off = (op & 0xFF) * 4; xe_l32i(e, T0, 2, RO(13)); xj_const(&t, T1, off); xe_add(e, T0, T0, T1); xe_s32i(e, T0, 2, RO((op >> 8) & 7)); n = 1; break; }
        case 22: case 23:
            if ((op & 0xFF00) == 0xB000) {
                uint32_t v = (op & 0x7F) * 4;
                xe_l32i(e, T0, 2, RO(13)); xj_const(&t, T1, v);
                if (op & 0x80) xe_sub(e, T0, T0, T1); else xe_add(e, T0, T0, T1);
                xe_s32i(e, T0, 2, RO(13)); n = 1; break;
            }
            if ((op & 0xF600) == 0xB400) {
                uint32_t l = (op >> 11) & 1, rbit = (op >> 8) & 1, list = op & 0xFF, cnt = (uint32_t)__builtin_popcount(list) + rbit;
                /* a = sp (pop) or sp - 4*cnt (push); word aligned and the whole block in RAM, else thumb_run */
                xe_l32i(e, T0, 2, RO(13));
                if (!l) { xj_const(&t, T1, 4 * cnt); xe_sub(e, T0, T0, T1); }
                xe_extui(e, T5, T0, 0, 2); xj_exit_if(&t, 100, T5, 0, a, cyc);
                xe_sub(e, T5, T0, 7); xj_const(&t, T6, T18_SRAM_SIZE - 4 * cnt + 1); xj_exit_if(&t, XB_BGEU, T5, T6, a, cyc);
                xe_add(e, T2, T5, 8);
                if (!l) {
                    xe_s32i(e, T0, 2, RO(13));
                    int o = 0;
                    for (uint32_t b = list; b; b &= b - 1) { xe_l32i(e, T1, 2, RO(__builtin_ctz(b))); xe_s32i(e, T1, T2, o); o += 4; }
                    if (rbit) { xe_l32i(e, T1, 2, RO(14)); xe_s32i(e, T1, T2, o); }
                } else {
                    int o = 0;
                    for (uint32_t b = list; b; b &= b - 1) { xe_l32i(e, T1, T2, o); xe_s32i(e, T1, 2, RO(__builtin_ctz(b))); o += 4; }
                    xj_const(&t, T1, 4 * cnt); xe_add(e, T0, T0, T1); xe_s32i(e, T0, 2, RO(13));
                    if (rbit) {   /* pop {.., pc}: the block ends with a jump to the loaded address */
                        xe_l32i(e, T0, T2, o); xe_movi(e, T1, -2); xe_and(e, T0, T0, T1);
                        cyc += cnt + 2; maxc += cnt + 2;
                        xj_exit_dyn(&t, cyc);
                        end = 1; ni++; a = p2; break;
                    }
                }
                n = cnt + 2; break;
            }
            end = 2; break;
        case 26: case 27: {
            uint32_t cond = (op >> 8) & 15;
            if (cond >= 14) { end = 2; break; }
            uint32_t target = p2 + 2 + (uint32_t)((int32_t)(int8_t)(op & 0xFF) * 2);
            /* taken? -> T2 != 0 */
            switch (cond) {
            case 0: xe_movi(e, T2, 1); xe_movi(e, T3, 0); xe_movnez(e, T2, T3, 4); break;       /* Z: fnz == 0 */
            case 1: xe_mov(e, T2, 4); break;
            case 2: xe_mov(e, T2, 5); break;
            case 3: xe_movi(e, T2, 1); xe_xor(e, T2, T2, 5); break;
            case 4: xe_extui(e, T2, 4, 31, 1); break;
            case 5: xe_extui(e, T2, 4, 31, 1); xe_movi(e, T3, 1); xe_xor(e, T2, T2, T3); break;
            case 6: xe_mov(e, T2, 6); break;
            case 7: xe_movi(e, T2, 1); xe_xor(e, T2, T2, 6); break;
            default: {  /* the condition table on the NZCV nibble, as thumb_run */
                xe_extui(e, T0, 4, 31, 1); xe_slli(e, T0, T0, 3);
                xe_movi(e, T1, 4); xe_movi(e, T2, 0); xe_moveqz(e, T2, T1, 4); xe_or(e, T0, T0, T2);
                xe_slli(e, T1, 5, 1); xe_or(e, T0, T0, T1); xe_or(e, T0, T0, 6);
                xe_l32i(e, T3, 3, XO_KCOND); xe_slli(e, T0, T0, 1); xe_add(e, T3, T3, T0); xe_l16ui(e, T3, T3, 0);
                xe_extui(e, T2, T3, (int)cond, 1); break; }
            }
            /* not taken: next instruction, +1; taken: target, +3 */
            uint8_t *bt = e->p; xe_bnez(e, T2, 0);
            xj_exit_const(&t, p2, cyc + 1);
            { int32_t off = (int32_t)(e->p - bt) - 4; xe_t f = { bt, bt + 3, 0 }; xe_bnez(&f, T2, off); }
            xj_exit_const(&t, target, cyc + 3);
            maxc += 3; ni++; end = 1; a = p2; break;
        }
        case 28: {
            uint32_t target = p2 + 2 + (uint32_t)((int32_t)(op << 21) >> 20);
            xj_exit_const(&t, target, cyc + 3); maxc += 3; ni++; end = 1; a = p2; break;
        }
        case 30: { bl_lr = p2 + 2 + (uint32_t)((int32_t)(op << 21) >> 9); have_bl = 1; xj_const(&t, T0, bl_lr); xe_s32i(e, T0, 2, RO(14)); n = 1; break; }
        case 31: {
            xj_const(&t, T1, p2 | 1u);
            if (have_bl) {
                uint32_t target = (bl_lr + ((op & 0x7FF) << 1)) & ~1u; xe_s32i(e, T1, 2, RO(14));
                /* (2026-12-03) "ldr r3, =leaf; bl helper" where the helper is "bx r3" (the game's call helper 0x2012d044):
                 * the leaf straight away, with the bx's 3 cycles (as thumb_run: BL, BX, leaf) */
                uint32_t lfpc = target, xc_ = 0;
                if (kr3_ok && (kr3 & 1u) && ((kr3 & ~1u) == t18_lf_gb || (kr3 & ~1u) == t18_lf_c4) && target - 0x20000000u < 0x800000u) {
                    const uint8_t *th = tf_rd(target, 2);
                    if (th && th[0] == 0x18 && th[1] == 0x47 && !xj_stop_in(target, 2, 1) && !xj_isio(target)) { lfpc = kr3 & ~1u; xc_ = 3; xj_codemark(target); }
                }
                if (lfpc && (lfpc == t18_lf_gb || lfpc == t18_lf_c4)) {
                    uint32_t target_ = target; target = lfpc; (void)target_;
                    /* (2026-12-03) a native leaf routine: called from here (xj_leaf), the block goes on to the return address;
                     * when it cannot (budget, stop address inside) the block leaves for the routine as before */
                    xe_s32i(e, 4, 3, XO_FNZ); xe_s32i(e, 5, 3, XO_FC); xe_s32i(e, 6, 3, XO_FV);
                    xj_const(&t, T5, cyc + 3 + xc_); xe_s32i(e, T5, 3, XO_SVI);
                    xj_const(&t, T5, target); xe_s32i(e, T5, 3, XO_SVIPC);
                    xj_const(&t, T6, (uint32_t)(uintptr_t)&xj_leaf);
                    xe_mov(e, 10, 2); xe_mov(e, 11, 3);
                    xe_24(e, 0x0000E0u | (15u << 8));          /* callx8 a15: a10 = 0 done / 1 not */
                    xe_l32i(e, 8, 3, XO_KHOST);
                    xe_l32i(e, 4, 3, XO_FNZ); xe_l32i(e, 5, 3, XO_FC); xe_l32i(e, 6, 3, XO_FV);
                    uint8_t *bn = e->p; xe_bnez(e, T1, 0);
                    xj_exit_const(&t, p2, cyc + 3 + xc_);
                    { int32_t off = (int32_t)(e->p - bn) - 4; xe_t f = { bn, bn + 3, 0 }; xe_bnez(&f, T1, off); }
                    xj_exit_const(&t, target, cyc + 3 + xc_);
                    maxc += xc_;
                    t18_xj_leafbl++;
                } else xj_exit_const(&t, target, cyc + 3);
            }
            else {
                xe_l32i(e, T0, 2, RO(14)); xj_const(&t, T2, (op & 0x7FF) << 1); xe_add(e, T0, T0, T2);
                xe_s32i(e, T1, 2, RO(14)); xe_movi(e, T1, -2); xe_and(e, T0, T0, T1);
                xj_exit_dyn(&t, cyc + 3);
            }
            maxc += 3; ni++; end = 1; a = p2; break;
        }
        default: end = 2; break;
        }
        if (end) break;
        if (op >> 11 != 30) have_bl = 0;
        if (kr3_ok) { if (op >> 11 != 30) kr3_ok--; }
        cyc += n; mx = n; maxc += mx; ni++; a = p2;
    }
    if (!ni || e->over) { xj_overfail = e->over; return 0; }
    if (end == 2 || (!end && xj_isio(a))) xj_exit_one(&t, a, cyc);                /* an instruction thumb_run does */
    else if (end != 1) xj_exit_const(&t, a, cyc);        /* size limit: the next block may follow */
    /* the early exits: each sets the pc of its instruction and the cycles before it */
    uint8_t *pe_ = e->p; t18_xj_bb[7] += (uint32_t)t.nex;
    for (int i = 0; i < t.nex && !e->over; i++) {
        uint8_t *stub = e->p;
        int dup = -1;
        for (int j2 = 0; j2 < i; j2++) if (t.ex[j2].npc == t.ex[i].npc && t.ex[j2].cyc == t.ex[i].cyc) { dup = j2; break; }
        if (dup >= 0) stub = t.exstub[dup]; else xj_exit_one(&t, t.ex[i].npc, t.ex[i].cyc);
        t.exstub[i] = stub;
        int32_t off = (int32_t)(stub - t.ex[i].at) - 4;
        xe_t f = { t.ex[i].at, t.ex[i].at + 3, 0 };
        int k2 = t.ex[i].narrow;
        uint32_t w = (uint32_t)t.ex[i].at[0] | (uint32_t)t.ex[i].at[1] << 8 | (uint32_t)t.ex[i].at[2] << 16;
        if (k2 == 0) xe_j(&f, off);
        else { if (off > 2047) { e->over = 1; break; } if (k2 >= 100) xe_bnez(&f, (int)((w >> 8) & 15), off); else xe_beqz(&f, (int)((w >> 8) & 15), off); }
    }
    uint8_t *ps_ = e->p; t18_xj_bb[2] += (uint32_t)(ps_ - pe_);
    if (!e->over) xj_io_stubs(&t);
    t18_xj_bb[1] += (uint32_t)(e->p - ps_); uint8_t *pr_ = e->p;
    uint8_t *entry = body; const uint8_t *cpy = 0;
    if (inram && !e->over) {
        entry = xj_ramcheck(&t, pc, a - pc, body, &cpy);
        t18_xj_bb[3] += (uint32_t)(t.e.p - pr_);
    }
    if (e->over) { xj_overfail = 1; return 0; }
    __asm__ volatile("memw");
    ent->pc = pc; ent->fn = (void (*)(arm7_t *, xj_ctx *, uint32_t))(void *)(xj_i + xj_gpro);
    ent->maxcyc = (uint16_t)maxc; ent->len = (uint16_t)(a - pc); ent->none = 0; ent->copy = 0; ent->gen = xj_tgen;
    ent->body = (uint32_t)(uintptr_t)xj_iaddr(body); ent->stub = 0;
    ent->runs = 0; ent->ni = (uint8_t)ni; ent->why = end == 1 ? 1 : end == 2 ? 2 : 3;
    { uint32_t ea = (a - (end == 1 ? 2u : 0u)) & 0xFFFFu; ent->endop = ea < 0xFFFFu ? (uint32_t)k[ea] | (uint32_t)k[ea + 1] << 8 : 0; }
    ent->copy = cpy; ent->body = (uint32_t)(uintptr_t)xj_iaddr(entry);
    t18_xj_bytes += (uint32_t)(e->p - t.code_d); t18_xj_bb[4] += ni; t18_xj_bb[8] += (uint32_t)(e->p - t.code_d); xj_wsadd(pc, (uint32_t)(e->p - t.code_d));
    xj_used = (uint32_t)((e->p - xj_d + 3) & ~3);
    xj_sync(t.code_d, (uint32_t)(e->p - t.code_d)); xj_poolsync();
    xj_codemark(pc);
    t18_xj_blocks++;
    return 1;
#undef t
}

/* ---- ARM blocks (2026-12-02): every instruction does what arm_run's fast path does, with its cycles ----
 * Conditional instructions: the condition is tested in the block; a skipped one costs 1 cycle (counted in the
 * block's constant), an executed one adds its other n - 1 cycles to x->cyc at run time. maxcyc counts every
 * instruction as executed. A BX to Thumb leaves with an odd next pc (the caller switches to Thumb). */
static void xj_cond(xj_tr *t, uint32_t cond)          /* T2 != 0 when cond (0..13) holds; clobbers T0, T1, T3 */
{
    xe_t *e = &t->e;
    switch (cond) {
    case 0: xe_movi(e, T2, 1); xe_movi(e, T3, 0); xe_movnez(e, T2, T3, 4); break;
    case 1: xe_mov(e, T2, 4); break;
    case 2: xe_mov(e, T2, 5); break;
    case 3: xe_movi(e, T2, 1); xe_xor(e, T2, T2, 5); break;
    case 4: xe_extui(e, T2, 4, 31, 1); break;
    case 5: xe_extui(e, T2, 4, 31, 1); xe_movi(e, T3, 1); xe_xor(e, T2, T2, T3); break;
    case 6: xe_mov(e, T2, 6); break;
    case 7: xe_movi(e, T2, 1); xe_xor(e, T2, T2, 6); break;
    default:
        xe_extui(e, T0, 4, 31, 1); xe_slli(e, T0, T0, 3);
        xe_movi(e, T1, 4); xe_movi(e, T2, 0); xe_moveqz(e, T2, T1, 4); xe_or(e, T0, T0, T2);
        xe_slli(e, T1, 5, 1); xe_or(e, T0, T0, T1); xe_or(e, T0, T0, 6);
        xe_l32i(e, T3, 3, XO_KCOND); xe_slli(e, T0, T0, 1); xe_add(e, T3, T3, T0); xe_l16ui(e, T3, T3, 0);
        xe_extui(e, T2, T3, (int)cond, 1); break;
    }
}
/* what kind of instruction arm_run's fast path does: 0 none, 1 data processing, 2 LDR/STR, 3 LDM/STM, 4 B/BL, 5 BX */
static int xj_arm_kind(uint32_t op)
{
    if ((op >> 28) == 15u) return 0;
    if ((op & 0x0FBF0FFFu) == 0x010F0000u && ((op >> 12) & 15) != 15u) return 6;   /* MRS rd, cpsr / spsr */
    if ((op & 0x0FFFFFF0u) == 0x0121F000u && (op & 15u) != 15u) return 7;            /* MSR cpsr_c, rm (2026-12-03) */
    switch ((op >> 25) & 7) {
    case 0: case 1: {
        if ((op & 0x0FFFFFF0u) == 0x012FFF10u) return (op & 15u) == 15u ? 0 : 5;
        if (!(op & (1u << 25)) && ((op & 0x90u) == 0x90u || (op & 0x10u))) return 0;
        uint32_t opc = (op >> 21) & 15, s = (op >> 20) & 1, rd = (op >> 12) & 15;
        if (rd == 15u || (opc >= 8u && opc <= 11u && !s)) return 0;
        return 1;
    }
    case 2: case 3: {
        if ((op & (1u << 25)) && (op & 0x10u)) return 0;
        uint32_t pre = (op >> 24) & 1, w = (op >> 21) & 1, rn = (op >> 16) & 15, rd = (op >> 12) & 15;
        if (rd == 15u || (rn == 15u && (!pre || w))) return 0;
        if ((op & (1u << 25)) && (op & 15u) == 15u) return 0;
        return 2;
    }
    case 4: {
        uint32_t sb = (op >> 22) & 1, l = (op >> 20) & 1, rn = (op >> 16) & 15, list = op & 0xFFFF;
        if (sb || rn == 15u || !list || (!l && (list & 0x8000u))) return 0;
        return 3;
    }
    case 5: return 4;
    default: return 0;
    }
}
/* ARM: flags written / read / killed */
static void xj_aclass(uint32_t op, uint8_t *w, uint8_t *r, uint8_t *k)
{
    int kind = xj_arm_kind(op);
    uint32_t cond = op >> 28;
    *w = 0; *r = 7; *k = 0;
    if (kind == 1) {
        uint32_t opc = (op >> 21) & 15, s = (op >> 20) & 1;
        int logic = opc <= 1u || opc == 8u || opc == 9u || opc >= 12u;
        *r = 0;
        if (opc >= 5u && opc <= 7u) *r |= 2;
        if (!(op & (1u << 25)) && ((op >> 5) & 3) == 3u && !((op >> 7) & 31)) *r |= 2;   /* RRX */
        if (s) {
            if (!logic) *w = 7;
            else {
                int cw;
                if (op & (1u << 25)) cw = ((op >> 8) & 15) != 0;
                else { uint32_t sh = (op >> 5) & 3, amt = (op >> 7) & 31; cw = sh != 0 || amt != 0; }
                *w = cw ? 3 : 1;
            }
        }
    }
    if (cond != 14u) *r = 7; else *k = *w;
}
static uint32_t xj_need_a(const uint8_t *k, uint32_t a, uint32_t pc, uint32_t ni, uint32_t w)
{
    uint32_t need = 0, left = w;
    for (uint32_t i = 1; i <= 8 && left; i++) {
        uint32_t b = a + 4 * i;
        if ((b >> 16) != (pc >> 16) || ni + i >= XJ_MAXI || xj_stop_in(b, 4, 1) || xj_isio(b | 1u)) return need | left;
        uint32_t op = ld32(k + (b & 0xFFFFu));
        uint8_t W, R, K; xj_aclass(op, &W, &R, &K);
        if (!xj_arm_kind(op)) return need | left;
        need |= R & left; left &= ~(uint32_t)K;
        if (R == 7) return need | left;
    }
    return need | left;
}
/* register value v (in register r) shifted by an immediate as an offset (no carry out); clobbers T3 */
static void xj_arm_shoff(xj_tr *t, int r, uint32_t sh, uint32_t amt)
{
    xe_t *e = &t->e;
    switch (sh) {
    case 0: if (amt) xe_slli(e, r, r, (int)amt); break;
    case 1: if (!amt) xe_movi(e, r, 0); else if (amt < 16) xe_srli(e, r, r, (int)amt); else xe_extui(e, r, r, (int)amt, 32 - (int)amt); break;
    case 2: xe_srai(e, r, r, amt ? (int)amt : 31); break;
    default:
        if (!amt) { xe_srli(e, r, r, 1); xe_slli(e, T3, 5, 31); xe_or(e, r, r, T3); }
        else { xe_slli(e, T3, r, 32 - (int)amt); if (amt < 16) xe_srli(e, r, r, (int)amt); else xe_extui(e, r, r, (int)amt, 32 - (int)amt); xe_or(e, r, r, T3); }
        break;
    }
}
static void xj_arm_dp(xj_tr *t, uint32_t op, uint32_t a)
{
    xe_t *e = &t->e;
    uint32_t p4 = a + 4, opc = (op >> 21) & 15, s = (op >> 20) & 1, rd = (op >> 12) & 15, rn = (op >> 16) & 15;
    int logic = opc <= 1u || opc == 8u || opc == 9u || opc >= 12u;
    int need_c = s && logic, csrc = 0;                    /* carry: 0 unchanged, 1 constant cval, 2 in T6 */
    uint32_t cval = 0;
    if (op & (1u << 25)) {
        uint32_t imm = op & 0xFF, rot = ((op >> 8) & 15) * 2, v = rot ? (imm >> rot) | (imm << (32 - rot)) : imm;
        xj_const(t, T1, v);
        if (rot) { csrc = 1; cval = v >> 31; }
    } else {
        uint32_t rm = op & 15, amt = (op >> 7) & 31, sh = (op >> 5) & 3;
        if (rm == 15u) xj_const(t, T1, p4 + 4); else xe_l32i(e, T1, 2, RO(rm));
        switch (sh) {
        case 0: if (amt) { if (need_c) { xe_extui(e, T6, T1, 32 - (int)amt, 1); csrc = 2; } xe_slli(e, T1, T1, (int)amt); } break;
        case 1: case 2:
            if (need_c) { xe_extui(e, T6, T1, amt ? (int)amt - 1 : 31, 1); csrc = 2; }
            xj_arm_shoff(t, T1, sh, amt); break;
        default:
            if (need_c) { xe_extui(e, T6, T1, amt ? (int)amt - 1 : 0, 1); csrc = 2; }
            xj_arm_shoff(t, T1, 3, amt); break;
        }
    }
    if (opc != 13u && opc != 15u) { if (rn == 15u) xj_const(t, T0, p4 + 4); else xe_l32i(e, T0, 2, RO(rn)); }
    int X = T0, Y = T1;                                    /* first / second operand (swapped for RSB / RSC) */
    if (opc == 3u || opc == 7u) { X = T1; Y = T0; }
    switch (opc) {
    case 0: case 8: xe_and(e, T2, T0, T1); break;
    case 1: case 9: xe_xor(e, T2, T0, T1); break;
    case 2: case 3: case 10:
        xe_sub(e, T2, X, Y); if (s) xj_subflags(t, T2, X, Y); break;
    case 4: case 11:
        xe_add(e, T2, T0, T1); if (s) xj_addflags(t, T2, T0, T1); break;
    case 5: case 6: case 7: {
        int Yb = Y;
        if (opc != 5u) { xe_movi(e, T4, -1); xe_xor(e, T5, Y, T4); Yb = T5; }   /* a + ~b + c */
        if (!s) { xe_add(e, T2, X, Yb); xe_add(e, T2, T2, 5); break; }
        xe_add(e, T3, X, Yb); xe_saltu(e, T4, T3, X);      /* carry of a + b */
        xe_add(e, T2, T3, 5); xe_saltu(e, T6, T2, T3);     /* carry of + c */
        if (xj_fl & 2u) xe_or(e, 5, T4, T6);
        if (xj_fl & 4u) {
            if (opc == 5u) { xe_xor(e, T3, X, T2); xe_xor(e, T4, Y, T2); }
            else { xe_xor(e, T3, X, Y); xe_xor(e, T4, X, T2); }
            xe_and(e, T3, T3, T4); xe_extui(e, 6, T3, 31, 1);
        }
        XNZ(T2);
        break;
    }
    case 12: xe_or(e, T2, T0, T1); break;
    case 13: xe_mov(e, T2, T1); break;
    case 14: xe_movi(e, T3, -1); xe_xor(e, T3, T1, T3); xe_and(e, T2, T0, T3); break;
    default: xe_movi(e, T3, -1); xe_xor(e, T2, T1, T3); break;
    }
    if (need_c) {
        XNZ(T2);
        if (xj_fl & 2u) { if (csrc == 1) xe_movi(e, 5, (int)cval); else if (csrc == 2) xe_mov(e, 5, T6); }
    }
    if (opc < 8u || opc > 11u) xe_s32i(e, T2, 2, RO(rd));
}
/* LDR/STR: returns the cycles (3 load, 2 store) */
static uint32_t xj_arm_ls(xj_tr *t, uint32_t op, uint32_t a, uint32_t cyc)
{
    xe_t *e = &t->e;
    uint32_t p4 = a + 4, pre = (op >> 24) & 1, up = (op >> 23) & 1, byte = (op >> 22) & 1, w = (op >> 21) & 1, l = (op >> 20) & 1;
    uint32_t rn = (op >> 16) & 15, rd = (op >> 12) & 15, wb = !pre || w;
    /* a literal in the ROM: a constant (flash writes empty the cache) */
    if (rn == 15u && l && !byte && !(op & (1u << 25))) {
        uint32_t la = up ? p4 + 4 + (op & 0xFFF) : p4 + 4 - (op & 0xFFF);
        const uint8_t *m = (la & 3u) ? 0 : tf_rd(la, 4);
        if (m && la - 0x20000000u < 0x800000u) { xj_codemark(la); xj_const(t, T0, ld32(m)); xe_s32i(e, T0, 2, RO(rd)); return 3; }
    }
    if (rn == 15u) xj_const(t, T0, p4 + 4); else xe_l32i(e, T0, 2, RO(rn));
    int ar = T0;
    if (op & (1u << 25)) {
        xe_l32i(e, T1, 2, RO(op & 15));
        xj_arm_shoff(t, T1, (op >> 5) & 3, (op >> 7) & 31);
        if (up) xe_add(e, T3, T0, T1); else xe_sub(e, T3, T0, T1);
        if (pre) ar = T3;
    } else {
        uint32_t off = op & 0xFFF;
        if (!off) { if (wb) xe_mov(e, T3, T0); }
        else {
            int32_t so = up ? (int32_t)off : -(int32_t)off;
            if (so >= -128 && so <= 127) xe_addi(e, T3, T0, (int)so);
            else { xj_const(t, T1, off); if (up) xe_add(e, T3, T0, T1); else xe_sub(e, T3, T0, T1); }
            if (pre) ar = T3;
        }
    }
    if (rn != 13u) {                                   /* (not sp-based: may be a device) */
        if (!l) xe_l32i(e, T4, 2, RO(rd));
        xj_mem(t, ar, byte ? 1 : 4, (int)l, 0, T4, a, cyc, a + 4, cyc + (l ? 3u : 2u), l ? (int)rd : -1, wb ? (int)rn : -1);
        if (l) { if (wb) xe_s32i(e, T3, 2, RO(rn)); xe_s32i(e, T4, 2, RO(rd)); return 3; }
        if (wb) xe_s32i(e, T3, 2, RO(rn));
        return 2;
    }
    xj_addr(t, ar, T2, byte ? 1 : 4, (int)l, a, cyc);
    if (l) {
        if (byte) xe_l8ui(e, T4, T2, 0); else xe_l32i(e, T4, T2, 0);
        if (wb) xe_s32i(e, T3, 2, RO(rn));
        xe_s32i(e, T4, 2, RO(rd));
        return 3;
    }
    xe_l32i(e, T4, 2, RO(rd));
    if (byte) xe_s8i(e, T4, T2, 0); else xe_s32i(e, T4, T2, 0);
    if (wb) xe_s32i(e, T3, 2, RO(rn));
    return 2;
}
/* LDM/STM: returns the cycles; *pcload set when it loads r15 (the code that leaves the block follows: T0 = next pc) */
static uint32_t xj_arm_lsm(xj_tr *t, uint32_t op, uint32_t a, uint32_t cyc, int *pcload)
{
    xe_t *e = &t->e;
    uint32_t pre = (op >> 24) & 1, up = (op >> 23) & 1, w = (op >> 21) & 1, l = (op >> 20) & 1, rn = (op >> 16) & 15, list = op & 0xFFFF;
    uint32_t cnt = (uint32_t)__builtin_popcount(list);
    int32_t so = up ? (pre ? 4 : 0) : (pre ? -(int32_t)(4 * cnt) : -(int32_t)(4 * cnt) + 4);
    int32_t nb = up ? (int32_t)(4 * cnt) : -(int32_t)(4 * cnt);
    xe_l32i(e, T0, 2, RO(rn));
    if (so) xe_addi(e, T3, T0, (int)so); else xe_mov(e, T3, T0);
    xe_addi(e, T4, T0, (int)nb);                           /* the new base */
    xe_extui(e, T5, T3, 0, 2); xj_exit_if(t, 100, T5, 0, a, cyc);
    xe_sub(e, T5, T3, 7); xj_const(t, T6, T18_SRAM_SIZE - 4 * cnt + 1); xj_exit_if(t, XB_BGEU, T5, T6, a, cyc);
    xe_add(e, T2, T5, 8);
    int o = 0;
    *pcload = 0;
    if (l) {
        if (w) xe_s32i(e, T4, 2, RO(rn));
        for (uint32_t b = list & 0x7FFFu; b; b &= b - 1) { xe_l32i(e, T1, T2, o); xe_s32i(e, T1, 2, RO(__builtin_ctz(b))); o += 4; }
        if (list & 0x8000u) { xe_l32i(e, T0, T2, o); xe_movi(e, T1, -4); xe_and(e, T0, T0, T1); *pcload = 1; }
    } else {
        int first = 1;
        for (uint32_t b = list; b; b &= b - 1) {
            uint32_t i = (uint32_t)__builtin_ctz(b);
            if (i == rn && !first) xe_s32i(e, T4, T2, o);
            else { xe_l32i(e, T1, 2, RO(i)); xe_s32i(e, T1, T2, o); }
            o += 4; first = 0;
        }
        if (w) xe_s32i(e, T4, 2, RO(rn));
    }
    return cnt + 2;
}
static void xj_patch_bz(uint8_t *at, uint8_t *to, xe_t *e)
{
    int32_t off = (int32_t)(to - at) - 4;
    if (off > 2047) { e->over = 1; return; }
    xe_t f = { at, at + 3, 0 }; xe_beqz(&f, T2, off);
}
static int xj_translate_arm1(uint32_t pc, xj_ent *ent)
{
    const uint8_t *k = pc - 0x20000000u < 0x800000u ? t18_fblk[(pc - 0x20000000u) >> 16]
                     : pc - 0xF8000000u < T18_SRAM_SIZE ? t18_sram + ((pc - 0xF8000000u) & ~0xFFFFu) : 0;
    int inram = pc - 0xF8000000u < T18_SRAM_SIZE;
    if (!k || (pc & 3u)) return 0;
    /* (2026-12-03) the work area in PSRAM: only used while translating, the internal RAM is for translated code */
    if (!xj_tp && !(xj_tp = heap_caps_malloc(sizeof(xj_tr), MALLOC_CAP_SPIRAM))) return 0;
    xj_tr *tp_ = xj_tp;
#define t (*tp_)
    memset(&t, 0, sizeof t);
    t.start = pc;
    t.code_d = xj_d + xj_used;
    t.e.p = t.code_d; t.e.end = xj_d + XJ_CODE; t.e.over = 0;
    xe_t *e = &t.e;
    /* (2026-12-03 v2) no prologue per block: entered through the shared one (xj_gpro) */
    t.epil = e->p;
    xj_const(&t, T3, (uint32_t)(uintptr_t)xj_iaddr(t.code_d)); xe_add(e, T2, T2, T3);
    t.epi = xj_d + xj_gepi;
    xe_j(e, (int)(t.epi - e->p) - 4);
    uint8_t *body = e->p;

    uint32_t a = pc, cyc = 0, maxc = 0, ni = 0, end = 0;
    int atstop = 0;
    while (ni < XJ_MAXI && !end && !e->over) {
        if ((a >> 16) != (pc >> 16)) break;
        {   int sx = xj_stop_in(a, 4, ni);
            if (sx < 0) return 0;
            if (sx) { atstop = 1; break; } }
        uint32_t op = ld32(k + (a & 0xFFFFu)), p4 = a + 4, cond = op >> 28;
        int kind = xj_arm_kind(op);
        if (!kind) break;
        if (ni && xj_isio(a | 1u)) break;
        { uint8_t W, R, K; xj_aclass(op, &W, &R, &K); xj_fl = W ? xj_need_a(k, a, pc, ni, W) : 0; }
        uint8_t *skip = 0;
        if (cond != 14u) { xj_cond(&t, cond); skip = e->p; xe_beqz(e, T2, 0); }
        uint32_t n = 0;
        int term = 0;
        switch (kind) {
        case 1: xj_arm_dp(&t, op, a); n = 1; break;
        case 2: n = xj_arm_ls(&t, op, a, cyc); break;
        case 3: {
            int pcl = 0;
            n = xj_arm_lsm(&t, op, a, cyc, &pcl);
            if (pcl) { xj_exit_dyn(&t, cyc + n); term = 1; }
            break;
        }
        case 4: {
            uint32_t target = p4 + 4 + (uint32_t)((int32_t)(op << 8) >> 6);
            if (op & (1u << 24)) { xj_const(&t, T0, p4); xe_s32i(e, T0, 2, RO(14)); }
            n = 3; xj_exit_const(&t, target, cyc + n); term = 1; break;
        }
        case 7: {    /* MSR cpsr_c, rm: through xj_io2 (size 0): the mask bits; a mode change -> the interpreter; unmasking a pending
                      * interrupt -> leave after it (as arm_run's slow path) */
            xe_l32i(e, T4, 2, RO(op & 15));
            xj_msr(&t, T4, a, cyc, a + 4); n = 1; break;
        }
        case 6: {    /* MRS: the cpsr with the flags from the lazy ones (arm_run wrote the rest), or the spsr */
            uint32_t rd = (op >> 12) & 15;
            if (op & (1u << 22)) { xe_l32i(e, T0, 2, (int)(offsetof(arm7_t, spsr) - offsetof(arm7_t, r))); }
            else {
                xe_l32i(e, T0, 2, (int)(offsetof(arm7_t, cpsr) - offsetof(arm7_t, r)));
                xe_slli(e, T0, T0, 4); xe_srli(e, T0, T0, 4);
                xe_extui(e, T1, 4, 31, 1); xe_slli(e, T1, T1, 3);
                xe_movi(e, T2, 0); xe_movi(e, T3, 4); xe_moveqz(e, T2, T3, 4); xe_or(e, T1, T1, T2);
                xe_slli(e, T3, 5, 1); xe_or(e, T1, T1, T3); xe_or(e, T1, T1, 6);
                xe_slli(e, T1, T1, 28); xe_or(e, T0, T0, T1);
            }
            xe_s32i(e, T0, 2, RO(rd)); n = 1; break;
        }
        default: {   /* BX: an even target stays ARM (word aligned), odd = Thumb (the caller switches) */
            xe_l32i(e, T0, 2, RO(op & 15));
            xe_extui(e, T3, T0, 0, 1); xe_movi(e, T4, -4); xe_and(e, T5, T0, T4); xe_moveqz(e, T0, T5, T3);
            n = 3; xj_exit_dyn(&t, cyc + n); term = 1; break;
        }
        }
        if (term) {
            if (skip) { xj_patch_bz(skip, e->p, e); xj_exit_const(&t, p4, cyc + 1); }
            maxc += n; ni++; a = p4; end = 1; break;
        }
        if (skip) {
            if (n > 1) { xe_l32i(e, T3, 3, XO_CYC); xe_addi(e, T3, T3, (int)n - 1); xe_s32i(e, T3, 3, XO_CYC); }
            xj_patch_bz(skip, e->p, e);
            cyc += 1;
        } else cyc += n;
        maxc += n; ni++; a = p4;
    }
    if (!ni || e->over) { xj_overfail = e->over; return 0; }
    if (!end) { if (!atstop && xj_isio(a | 1u)) xj_exit_one(&t, a, cyc); else if (atstop || (a >> 16) != (pc >> 16) || ni >= XJ_MAXI) xj_exit_const(&t, a, cyc); else xj_exit_one(&t, a, cyc); }
    uint8_t *pe_ = e->p; t18_xj_bb[7] += (uint32_t)t.nex;
    for (int i = 0; i < t.nex && !e->over; i++) {
        uint8_t *stub = e->p;
        int dup = -1;
        for (int j2 = 0; j2 < i; j2++) if (t.ex[j2].npc == t.ex[i].npc && t.ex[j2].cyc == t.ex[i].cyc) { dup = j2; break; }
        if (dup >= 0) stub = t.exstub[dup]; else xj_exit_one(&t, t.ex[i].npc, t.ex[i].cyc);
        t.exstub[i] = stub;
        int32_t off = (int32_t)(stub - t.ex[i].at) - 4;
        xe_t f = { t.ex[i].at, t.ex[i].at + 3, 0 };
        int k2 = t.ex[i].narrow;
        uint32_t w = (uint32_t)t.ex[i].at[0] | (uint32_t)t.ex[i].at[1] << 8 | (uint32_t)t.ex[i].at[2] << 16;
        if (k2 == 0) xe_j(&f, off);
        else { if (off > 2047) { e->over = 1; break; } if (k2 >= 100) xe_bnez(&f, (int)((w >> 8) & 15), off); else xe_beqz(&f, (int)((w >> 8) & 15), off); }
    }
    uint8_t *ps_ = e->p; t18_xj_bb[2] += (uint32_t)(ps_ - pe_);
    if (!e->over) xj_io_stubs(&t);
    t18_xj_bb[1] += (uint32_t)(e->p - ps_); uint8_t *pr_ = e->p;
    uint8_t *entry = body; const uint8_t *cpy = 0;
    if (inram && !e->over) {
        entry = xj_ramcheck(&t, pc, a - pc, body, &cpy);
        t18_xj_bb[3] += (uint32_t)(t.e.p - pr_);
    }
    if (e->over) { xj_overfail = 1; return 0; }
    __asm__ volatile("memw");
    ent->pc = pc | 1u; ent->fn = (void (*)(arm7_t *, xj_ctx *, uint32_t))(void *)(xj_i + xj_gpro);
    ent->maxcyc = (uint16_t)maxc; ent->len = (uint16_t)(a - pc); ent->none = 0; ent->copy = 0; ent->gen = xj_tgen;
    ent->body = (uint32_t)(uintptr_t)xj_iaddr(body); ent->stub = 0;
    ent->runs = 0; ent->ni = (uint8_t)ni; ent->why = end ? 1 : ((a >> 16) != (pc >> 16) || ni >= XJ_MAXI) ? 3 : 2;
    { uint32_t ea = (a - (end ? 4u : 0u)) & 0xFFFFu; ent->endop = ea <= 0xFFFCu ? ld32(k + ea) : 0; }
    ent->copy = cpy; ent->body = (uint32_t)(uintptr_t)xj_iaddr(entry);
    t18_xj_bytes += (uint32_t)(e->p - t.code_d); t18_xj_bb[5] += ni; t18_xj_bb[9] += (uint32_t)(e->p - t.code_d); xj_wsadd(pc | 1u, (uint32_t)(e->p - t.code_d));
    xj_used = (uint32_t)((e->p - xj_d + 3) & ~3);
    xj_sync(t.code_d, (uint32_t)(e->p - t.code_d)); xj_poolsync();
    xj_codemark(pc);
    t18_xj_blocks++;
    return 1;
#undef t
}

/* the cache is emptied first when a block might not fit */
static int xj_translate2(uint32_t pc, xj_ent *ent, int arm)
{
    /* (2026-12-03) a block that does not fit at the end of a piece is translated again in the next piece (or after emptying
     * the cache): pieces fill up almost completely, so small ones are worth having (was a fixed 6 KB margin) */
    int ok = 0;
    for (int attempt = 0; attempt < 3; attempt++) {
        int full = attempt > 0 || XJ_CODE - xj_used < 1536u || xj_npool + xj_ndyn > XJ_POOL - 96u;
        if (full && xj_cur + 1 < xj_nreg) { xj_region(xj_cur + 1); t18_xj_regsw++; }
        else if (full) {
            if (xj_npool + xj_ndyn > XJ_POOL - 96u) t18_xj_flpool++; else t18_xj_flcode++;
            int64_t now = esp_timer_get_time();
            if (now - xj_fullt < 500000) { if (xj_hot < 1024u) xj_hot *= 2u; }
            else if (now - xj_fullt > 3000000 && xj_hot > xj_hot_base) xj_hot /= 2u;
            xj_fullt = now;
            xj_flush();
        }
        xj_pass = 1; xj_tr_arm = arm; xj_overfail = 0;
        ok = arm ? xj_translate_arm1(pc, ent) : xj_translate1(pc, ent);
        xj_fl = 7;
        if (ok || !xj_overfail) break;
    }
    return ok;
}
static int xj_translate(uint32_t pc, xj_ent *ent) { return xj_translate2(pc, ent, 0); }
static int xj_translate_arm(uint32_t pc, xj_ent *ent) { return xj_translate2(pc, ent, 1); }
/* link the exit at slot (instruction address of its J) to block tb: a stub that adds this block's cycles (a10) to x->cyc,
 * checks x->left - cyc >= tb->maxcyc and jumps into tb's body, else leaves through the shared exit (slot 0) */
static void xj_link(uint32_t slot_i, xj_ent *tb)
{
    if ((!tb->stub && XJ_CODE - xj_used < 64u) || !xj_lk || xj_nlk >= XJ_MAXLINK) return;
    uint8_t *slot_d = xj_i2d(slot_i);
    int sr = xj_regof(slot_d);
    if (sr < 0 || slot_d + 12 > xj_reg[sr].d + xj_reg[sr].n) return;
    uint32_t *dlit = 0;
    if ((slot_d[0] & 0xFu) == 1u) {                       /* a predicted exit (xj_exit_dyn): l32r, movi, bne, J */
        int32_t imm = (int16_t)(uint16_t)((uint32_t)slot_d[1] | (uint32_t)slot_d[2] << 8);
        uint32_t li = ((slot_i + 3u) & ~3u) + (uint32_t)(imm * 4);
        dlit = (uint32_t *)(void *)xj_i2d(li);
        if ((uint8_t *)dlit < xj_reg[sr].d || (uint8_t *)dlit >= xj_reg[sr].d + xj_reg[sr].pool * 4) return;
        if (*dlit != 1u) return;                          /* linked once already: keeps its first target (no ping-pong) */
        slot_d += 9; slot_i += 9;
    }
    uint8_t *stub = tb->stub;
    uint8_t *body_d = xj_i2d(tb->body);
    if (stub) goto patch;
    if (!xj_jreach(xj_d + xj_used + 40, body_d)) return;   /* (the stub's J to the body must reach) */
    xe_t e = { xj_d + xj_used, xj_d + XJ_CODE, 0 };
    stub = e.p;
    xe_l32i(&e, T3, 3, XO_CYC); xe_add(&e, T3, T3, T1);           /* cycles so far */
    xe_l32i(&e, T4, 3, XO_LEFT); xe_sub(&e, T4, T4, T3);          /* budget left */
    xe_movi(&e, T5, tb->maxcyc);
    xe_br(&e, XB_BGE, T4, T5, 5);                                 /* enough: skip "movi a11,0; j exit" (2 + 3 bytes? see below) */
    uint8_t *no = e.p;
    xe_movi(&e, T2, 0); xe_j(&e, (int)(xj_d + xj_gepi - e.p) - 4);
    /* fix the skip distance: from the branch to here */
    { uint8_t *br = no - 3; int32_t off = (int32_t)(e.p - br) - 4; xe_t f = { br, br + 3, 0 }; xe_br(&f, XB_BGE, T4, T5, off); }
    xe_s32i(&e, T3, 3, XO_CYC);
    xe_j(&e, (int)(body_d - e.p) - 4);
    if (e.over) return;
    t18_xj_stubs += (uint32_t)(e.p - stub);
    xj_sync(stub, (uint32_t)(e.p - stub));
    xj_used = (uint32_t)((e.p - xj_d + 3) & ~3);
    tb->stub = stub;
patch:
    if (!xj_jreach(slot_d, stub)) return;                 /* (pieces too far apart: no link) */
    __asm__ volatile("memw");
    if (dlit) *dlit = tb->pc & ~1u;                       /* predicted exit: its target pc */
    xj_lk[xj_nlk].slot = slot_d; xj_lk[xj_nlk].lit = dlit; memcpy(xj_lk[xj_nlk].orig, slot_d, 3); xj_nlk++;
    xe_t f = { slot_d, slot_d + 3, 0 }; xe_j(&f, (int)(stub - slot_d) - 4);
    if (dlit) xj_sync((const uint8_t *)dlit, 4);
    xj_sync(slot_d, 3);
    t18_xj_links++;
}
/* the outer loop has something to do for attn: an interrupt it can take now, or a halt (a masked interrupt line, as
 * inside an interrupt routine before it acknowledges the device, needs nothing: the run goes on) */
static inline int xj_attn_takes(const arm7_t *c)
{
    return c->halted || (c->fiq_line && !(c->cpsr & ARM7_F)) || (c->irq_line && !(c->cpsr & ARM7_I));
}
/* table: 2 entries per slot, the slot from a multiplicative hash (addresses 16 KB apart used to share one entry) */
static inline xj_ent *xj_find(uint32_t key)
{
    xj_ent *e = &xj_tab[((key * 2654435761u) >> 19) & (XJ_HASH - 2)];
    if (e[0].pc == key && e[0].gen == xj_tgen) return e;
    if (e[1].pc == key && e[1].gen == xj_tgen) return e + 1;
    return 0;
}
static inline xj_ent *xj_claim(uint32_t key)          /* a new entry for key: an untranslated one is given up first */
{
    xj_ent *e = &xj_tab[((key * 2654435761u) >> 19) & (XJ_HASH - 2)];
    int f0 = e[0].gen == xj_tgen && e[0].fn, f1 = e[1].gen == xj_tgen && e[1].fn;
    int h0 = e[0].gen == xj_tgen ? e[0].hits : 0, h1 = e[1].gen == xj_tgen ? e[1].hits : 0;
    xj_ent *v = !f0 ? (!f1 && h1 < h0 ? e + 1 : e) : e + 1;
    v->pc = key; v->fn = 0; v->none = 0; v->hits = 0; v->gen = xj_tgen;
    return v;
}
/* a RAM block found its code changed: translate again later; links to it go (they would keep landing in the old one) */
static void xj_stale(uint32_t key)
{
    xj_ent *en = xj_find(key);
    if (en) { en->fn = 0; en->hits = 0; en->none = 0; }
    t18_xj_changed++;
    xj_unlink_all();
}
/* the stop addresses changed and one lies inside this block: translate it again (it then ends before the stop) */
static xj_ent *xj_redo(uint32_t key)
{
    xj_ent *en = xj_find(key);
    if (!en) return 0;
    int ok = (key & 1u) ? xj_translate_arm(key & ~1u, en) : xj_translate(key, en);
    if (!ok) { en->pc = key; en->fn = 0; en->none = 1; return 0; }
    en->pc = key; t18_xj_redo++;
    return en;
}
/* flash writes since the last look: empty the cache only when one hit a block with translated code */
static inline void xj_flashcheck(void)
{
    if (__builtin_expect(t18_flash_wn != xj_wn, 0)) {
        xj_wn = t18_flash_wn;
        uint32_t hit = 0;
        for (int i = 0; i < 4; i++) { hit |= t18_flash_wm[i] & xj_codem[i]; t18_flash_wm[i] = 0; }
        if (hit) xj_flush();
    }
}
/* a block is ready at key (no visit counted) */
static inline int xj_has(uint32_t key)
{
    xj_flashcheck();
    xj_ent *en = xj_find(key);
    return en && en->fn;
}
/* key = pc for Thumb code, pc | 1 for ARM code (both modes share the table slot; the key tells them apart) */
static int xj_translate_arm(uint32_t pc, xj_ent *ent);
static inline xj_ent *xj_get2(uint32_t key);
static inline xj_ent *xj_get(uint32_t key)
{
#ifdef T18_PROF_CC
    uint32_t g0_ = esp_cpu_get_cycle_count(); xj_ent *r_ = xj_get2(key); t18_xj_getcyc += esp_cpu_get_cycle_count() - g0_; return r_;
#else
    return xj_get2(key);
#endif
}
static inline xj_ent *xj_get2(uint32_t key)
{
    t18_xj_gets++;
    xj_flashcheck();
    xj_ent *en = xj_find(key);
    uint32_t pc = key & ~1u;
    if (en) {
        if (en->fn) return en;                            /* (RAM blocks check their code themselves) */
        if (en->none) return 0;
    }
    else { if (xj_isio(key)) return 0; en = xj_claim(key); }
    if (++en->hits < xj_hot) return 0;
    uint32_t c0_ = esp_cpu_get_cycle_count();
    int ok_ = (key & 1u) ? xj_translate_arm(pc, en) : xj_translate(pc, en);
    t18_xj_trcyc += esp_cpu_get_cycle_count() - c0_;
    if (!ok_) { en->pc = key; en->fn = 0; en->none = 1; t18_xj_fail++; return 0; }
    en->pc = key;
    return en;
}

/* ---- self-test (bench build): random instructions, translator against exec_thumb ---- */
static uint32_t xj_rng = 12345;
static uint32_t xj_rand(void) { xj_rng ^= xj_rng << 13; xj_rng ^= xj_rng >> 17; xj_rng ^= xj_rng << 5; return xj_rng; }
static uint32_t xj_rval(void)
{
    switch (xj_rand() & 7) { case 0: return 0; case 1: return 0xFFFFFFFFu; case 2: return 0x80000000u; case 3: return 0x7FFFFFFFu;
    case 4: return xj_rand() & 0xFF; default: return xj_rand(); }
}
/* one random instruction of the kinds the translator does */
static uint32_t xj_rop(uint32_t *n2, uint32_t *op2)
{
    *n2 = 0;
    for (;;) {
        uint32_t r = xj_rand(), f = r % 15, op = 0;
        switch (f) {
        case 0: op = ((r >> 4) % 3) << 11 | (xj_rand() & 0x7FF); break;                      /* shifts */
        case 1: op = 0x1800 | (xj_rand() & 0x7FF); break;                                     /* add/sub */
        case 2: op = (0x2000 + 0x800 * ((r >> 4) & 3)) | (xj_rand() & 0x7FF); break;          /* mov/cmp/add/sub imm8 */
        case 3: { static const uint8_t ok[] = { 0, 1, 8, 9, 10, 11, 12, 13, 14, 15 }; op = 0x4000 | ok[(r >> 4) % 10] << 6 | (xj_rand() & 0x3F); break; }
        case 4: { uint32_t sub = (r >> 4) % 4, rd = xj_rand() & 15, rs = xj_rand() & 15; if (rs == 15 || (rd == 15 && (sub & 1))) continue;
                  op = 0x4400 | sub << 8 | (rd & 8) << 4 | rs << 3 | (rd & 7); break; }
        case 5: op = 0x5000 | (xj_rand() & 0xFFF); break;                                     /* reg offset ld/st */
        case 6: op = (0x6000 + 0x800 * ((r >> 4) % 6)) | (xj_rand() & 0x7FF); break;          /* imm offset */
        case 7: op = (0x9000 + 0x800 * ((r >> 4) & 1)) | (xj_rand() & 0x7FF); break;          /* sp relative */
        case 8: op = (0xA000 + 0x800 * ((r >> 4) & 1)) | (xj_rand() & 0x7FF); break;          /* add pc / sp */
        case 9: op = 0xB000 | (xj_rand() & 0xFF); break;                                      /* add sp, imm */
        case 10: op = 0xB400 | ((r >> 4) & 1) << 11 | ((r >> 5) & 1) << 8 | (xj_rand() & 0xFF); break;   /* push / pop */
        case 11: { uint32_t cond = (r >> 4) % 14; op = 0xD000 | cond << 8 | (xj_rand() & 0xFF); break; }
        case 12: op = 0xE000 | (xj_rand() & 0x7FF); break;
        case 13: op = 0xF000 | (xj_rand() & 0x7FF); *op2 = 0xF800 | (xj_rand() & 0x7FF); *n2 = 1; break;   /* BL pair */
        default: op = 0x4800 | (xj_rand() & 0x7FF); break;                                    /* ldr pc */
        }
        return op;
    }
}
static uint32_t xj_trd(void *ctx, uint32_t a, int size) { (void)ctx; (void)size; return a * 2654435761u; }   /* a "device": answers from the address */
static void xj_twr(void *ctx, uint32_t a, uint32_t v, int size) { (void)ctx; (void)a; (void)v; (void)size; }
int t18_xjit_selftest(int count, int multi)
{
    if (!xj_init()) return -1;
    static arm7_t A, B;
    uint8_t *page = heap_caps_malloc(0x10000, MALLOC_CAP_SPIRAM);
    uint8_t *ram0 = heap_caps_malloc(0x2000, MALLOC_CAP_SPIRAM), *ramA = heap_caps_malloc(0x2000, MALLOC_CAP_SPIRAM);
    if (!page || !ram0 || !ramA) return -2;
    const uint8_t *keep = t18_fblk[0x10]; t18_fblk[0x10] = page;
    int bad = 0;
    for (uint32_t k = 0; k < 0x10000; k++) page[k] = (uint8_t)xj_rand();   /* ROM contents for loads */
    for (int i = 0; i < count && bad < 12; i++) {
        if ((i & 1023) == 0) vTaskDelay(1);
        uint32_t pc = 0x20100000u + ((xj_rand() & 0x3FF) << 2), n2, op2 = 0, op = xj_rop(&n2, &op2);
        uint32_t o = pc & 0xFFFFu;
        /* a sequence of 1..12 instructions (multi mode), then swi (ends the block) */
        int len = multi ? 1 + (int)(xj_rand() % 12) : 1, w = 0;
        for (int q = 0; q < len; q++) {
            uint32_t m2, mo2 = 0, mo = q == 0 ? op : xj_rop(&m2, &mo2);
            if (q == 0) { m2 = n2; mo2 = op2; }
            page[o + w] = (uint8_t)mo; page[o + w + 1] = (uint8_t)(mo >> 8); w += 2;
            if (m2) { page[o + w] = (uint8_t)mo2; page[o + w + 1] = (uint8_t)(mo2 >> 8); w += 2; }
        }
        for (int q = 0; q < 8; q++) { page[o + w] = 0x00; page[o + w + 1] = 0xDF; w += 2; }
        /* random registers; addresses for loads/stores point into RAM 0xF8001000.. */
        memset(&A, 0, sizeof A); arm7_init(&A); A.cyc_mult = 1; A.rd = xj_trd; A.wr = xj_twr;
        for (int r = 0; r < 15; r++) A.r[r] = xj_rval();
        if ((op >> 12) == 5 || (op >> 13) == 3 || (op >> 12) == 8 || (op >> 12) == 9 || (op & 0xF600) == 0xB400) {
            for (int r = 0; r < 8; r++) { uint32_t k3 = xj_rand() % 3;
                A.r[r] = k3 == 0 ? 0xF8001000u + (xj_rand() & 0x3FF) : k3 == 1 ? 0x20100000u + (xj_rand() & 0xFFF0) : (xj_rand() & 0x1FF); }
            A.r[13] = 0xF8001800u + ((xj_rand() & 0xFF) << 2);
            if (xj_rand() & 3) for (int r = 0; r < 8; r++) A.r[r] &= ~3u;
        }
        uint32_t f = xj_rand() >> 28; if ((f >> 2) == 3) f &= 7;                  /* (N and Z not both) */
        A.cpsr = 0x1F | ARM7_T | (f << 28);
        for (uint32_t k = 0; k < 0x2000; k++) t18_sram[0x1000 + k] = (uint8_t)xj_rand();
        memcpy(ram0, t18_sram + 0x1000, 0x2000);
        B = A;
        /* the translator */
        xj_flush();
        xj_ent ent;
        if (!xj_translate(pc, &ent)) { printf("XJTEST %d: op %04x not translated\n", i, op); bad++; continue; }
        xj_ctx xc = { 0 };
        uint32_t fB = B.cpsr >> 28;
        xc.fc = (fB >> 1) & 1u; xc.fv = fB & 1u; xc.fnz = (fB & 4u) ? 0u : (fB & 8u) ? 0x80000000u : 1u;
        xc.kG = 0xF8000000u; xc.kHost = (uint32_t)(uintptr_t)t18_sram; xc.kF = 0x20000000u; xc.kF8M = 0x800000u;
        xc.kFblk = (uint32_t)(uintptr_t)t18_fblk; xc.kCond = (uint32_t)(uintptr_t)cond_table; xc.kSizeM3 = T18_SRAM_SIZE - 3u;
        xc.mult = 1; xc.left = 0x10000; xc.left0 = 0x10000;
        ent.fn(&B, &xc, ent.body);
        uint32_t flB = (B.cpsr & 0x0FFFFFFFu) | (tf_nib(xc.fnz, xc.fc, xc.fv) << 28);
        if (xc.npc & 1u) { flB &= ~ARM7_T; xc.npc &= ~1u; }
        /* an early exit at the first instruction (address not RAM/aligned): nothing ran - fine, thumb_run runs it */
        if (xc.npc == pc && xc.cyc == 0) { memcpy(t18_sram + 0x1000, ram0, 0x2000); continue; }
        uint8_t *ramB = ram0 + 0;   /* (the translated block's RAM, kept aside) */
        static uint8_t keepB[0x2000]; memcpy(keepB, t18_sram + 0x1000, 0x2000); (void)ramB;
        memcpy(t18_sram + 0x1000, ram0, 0x2000);
        /* the interpreter, instruction by instruction, until it has used the same cycles */
        int cyc = 0; uint32_t ip = pc, steps = 0;
        while (cyc < (int)xc.cyc && steps < 64) {
            uint32_t iop = (uint32_t)page[ip & 0xFFFFu] | (uint32_t)page[(ip & 0xFFFFu) + 1] << 8;
            A.r[15] = ip + 2; cyc += exec_thumb(&A, iop); ip = A.r[15]; steps++;
            if (!(A.cpsr & ARM7_T)) break;
        }
        uint32_t npcA = A.r[15];
        memcpy(ramA, t18_sram + 0x1000, 0x2000);
        memcpy(t18_sram + 0x1000, keepB, 0x2000);
        int diff = xc.npc != npcA || (int)xc.cyc != cyc || flB != A.cpsr || memcmp(ramA, t18_sram + 0x1000, 0x2000);
        for (int r = 0; r < 15; r++) diff |= A.r[r] != B.r[r];
        if (diff) {
            bad++;
            printf("XJTEST %d WRONG (%s, %d instructions) op %04x%s%04x: npc %08lx/%08lx cyc %d/%lu cpsr %08lx/%08lx ram %s\n", i, multi ? "sequence" : "single", len, op, n2 ? "+" : "", n2 ? op2 : 0,
                   (unsigned long)npcA, (unsigned long)xc.npc, cyc, (unsigned long)xc.cyc, (unsigned long)A.cpsr, (unsigned long)flB,
                   memcmp(ramA, t18_sram + 0x1000, 0x2000) ? "DIFF" : "ok");
            for (int r = 0; r < 15; r++) if (A.r[r] != B.r[r]) printf("   r%d %08lx / %08lx\n", r, (unsigned long)A.r[r], (unsigned long)B.r[r]);
            if (multi) { printf("   code:"); for (int q = 0; q < w; q += 2) printf(" %02x%02x", page[o + q + 1], page[o + q]); printf("\n"); }
        }
        memcpy(t18_sram + 0x1000, ram0, 0x2000);
    }
    t18_fblk[0x10] = keep;
    heap_caps_free(page); heap_caps_free(ram0); heap_caps_free(ramA);
    xj_flush();
    return bad;
}

/* ---- ARM self-test: random ARM instructions of the kinds the translator does, against exec_arm ---- */
static uint32_t xj_arop(void)
{
    for (;;) {
        uint32_t r = xj_rand(), cond = (r & 1) ? 14u : xj_rand() % 15u, op;
        switch ((r >> 1) % 10) {
        case 0: case 1: op = (xj_rand() & 0x03FFFF6Fu) | (cond << 28); op &= ~(1u << 4); break;     /* dp, reg imm-shift or imm */
        case 2: op = 0x02000000u | (xj_rand() & 0x01FFFFFFu) | (cond << 28); break;               /* dp imm */
        case 3: op = 0x04000000u | (xj_rand() & 0x01FFFFFFu) | (cond << 28); break;               /* ldr/str imm */
        case 4: op = 0x06000000u | (xj_rand() & 0x01FFFFEFu) | (cond << 28); break;               /* ldr/str reg */
        case 5: op = 0x08000000u | (xj_rand() & 0x01BFFFFFu) | (cond << 28); break;               /* ldm/stm */
        case 6: op = 0x0A000000u | (xj_rand() & 0x01FFFFFFu) | (cond << 28); break;               /* b/bl */
        case 7: op = 0x012FFF10u | (xj_rand() & 15u) | (cond << 28); break;                       /* bx */
        case 8: op = 0x05900000u | (15u << 16) | (xj_rand() & 0xF0FFu) | (cond << 28); break;     /* ldr rd,[pc,#x] */
        default: op = 0x010F0000u | ((xj_rand() & 1u) << 22) | ((xj_rand() % 15u) << 12) | (cond << 28); break;   /* mrs */
        }
        if (xj_arm_kind(op)) return op;
    }
}
int t18_xjit_selftest_arm(int count, int multi)
{
    if (!xj_init()) return -1;
    static arm7_t A, B;
    uint8_t *page = heap_caps_malloc(0x10000, MALLOC_CAP_SPIRAM);
    uint8_t *ram0 = heap_caps_malloc(0x2000, MALLOC_CAP_SPIRAM), *ramA = heap_caps_malloc(0x2000, MALLOC_CAP_SPIRAM);
    if (!page || !ram0 || !ramA) return -2;
    const uint8_t *keep = t18_fblk[0x10]; t18_fblk[0x10] = page;
    int bad = 0, ran = 0;
    for (uint32_t k = 0; k < 0x10000; k++) page[k] = (uint8_t)xj_rand();
    for (int i = 0; i < count && bad < 12; i++) {
        if ((i & 1023) == 0) vTaskDelay(1);
        uint32_t pc = 0x20100000u + ((xj_rand() & 0x3FF) << 2), o = pc & 0xFFFFu;
        int len = multi ? 1 + (int)(xj_rand() % 12) : 1, w = 0;
        uint32_t op0 = 0;
        for (int q = 0; q < len; q++) { uint32_t m = xj_arop(); if (!q) op0 = m; st32(page + o + w, m); w += 4; }
        for (int q = 0; q < 4; q++) { st32(page + o + w, 0xEF000000u); w += 4; }          /* swi: not translated */
        memset(&A, 0, sizeof A); arm7_init(&A); A.cyc_mult = 1; A.rd = xj_trd; A.wr = xj_twr;
        for (int r = 0; r < 15; r++) A.r[r] = xj_rval();
        if (xj_rand() & 1) {   /* addresses: RAM, ROM, small numbers; small register offsets */
            for (int r = 0; r < 15; r++) { uint32_t k3 = xj_rand() % 4;
                A.r[r] = k3 == 0 ? 0xF8001000u + (xj_rand() & 0x3FF) : k3 == 1 ? 0x20100000u + (xj_rand() & 0xFFF0) : k3 == 2 ? (xj_rand() & 0x1F) : xj_rval(); }
            A.r[13] = 0xF8001800u + ((xj_rand() & 0xFF) << 2);
            if (xj_rand() & 3) for (int r = 0; r < 15; r++) if (A.r[r] > 0x1000u) A.r[r] &= ~3u;
        }
        uint32_t f = xj_rand() >> 28; if ((f >> 2) == 3) f &= 7;
        A.cpsr = 0x1F | (f << 28);
        for (uint32_t k = 0; k < 0x2000; k++) t18_sram[0x1000 + k] = (uint8_t)xj_rand();
        memcpy(ram0, t18_sram + 0x1000, 0x2000);
        B = A;
        xj_flush();
        xj_ent ent;
        if (!xj_translate_arm(pc, &ent)) { printf("XJTESTA %d: op %08lx not translated\n", i, (unsigned long)op0); bad++; continue; }
        xj_ctx xc = { 0 };
        uint32_t fB = B.cpsr >> 28;
        xc.fc = (fB >> 1) & 1u; xc.fv = fB & 1u; xc.fnz = (fB & 4u) ? 0u : (fB & 8u) ? 0x80000000u : 1u;
        xc.kG = 0xF8000000u; xc.kHost = (uint32_t)(uintptr_t)t18_sram; xc.kF = 0x20000000u; xc.kF8M = 0x800000u;
        xc.kFblk = (uint32_t)(uintptr_t)t18_fblk; xc.kCond = (uint32_t)(uintptr_t)cond_table; xc.kSizeM3 = T18_SRAM_SIZE - 3u;
        xc.mult = 1; xc.left = 0x10000; xc.left0 = 0x10000;
        ent.fn(&B, &xc, ent.body);
        uint32_t flB = (B.cpsr & 0x0FFFFFFFu) | (tf_nib(xc.fnz, xc.fc, xc.fv) << 28), npcB = xc.npc;
        if (npcB & 1u) { flB |= ARM7_T; npcB &= ~1u; }
        if (xc.npc == pc && xc.cyc == 0) { memcpy(t18_sram + 0x1000, ram0, 0x2000); continue; }
        ran++;
        static uint8_t keepB[0x2000]; memcpy(keepB, t18_sram + 0x1000, 0x2000);
        memcpy(t18_sram + 0x1000, ram0, 0x2000);
        int cyc = 0; uint32_t ip = pc, steps = 0;
        while (cyc < (int)xc.cyc && steps < 64) {
            uint32_t iop = ld32(page + (ip & 0xFFFFu));
            A.r[15] = ip + 4; cyc += exec_arm(&A, iop); ip = A.r[15]; steps++;
            if (A.cpsr & ARM7_T) break;
            if (ip - 0x20100000u >= 0x10000u) break;
        }
        uint32_t npcA = A.r[15];
        memcpy(ramA, t18_sram + 0x1000, 0x2000);
        memcpy(t18_sram + 0x1000, keepB, 0x2000);
        int diff = npcB != npcA || (int)xc.cyc != cyc || flB != A.cpsr || memcmp(ramA, t18_sram + 0x1000, 0x2000);
        for (int r = 0; r < 15; r++) diff |= A.r[r] != B.r[r];
        if (diff) {
            bad++;
            printf("XJTESTA %d WRONG (%d instructions) npc %08lx/%08lx cyc %d/%lu cpsr %08lx/%08lx ram %s\n", i, len,
                   (unsigned long)npcA, (unsigned long)npcB, cyc, (unsigned long)xc.cyc, (unsigned long)A.cpsr, (unsigned long)flB,
                   memcmp(ramA, t18_sram + 0x1000, 0x2000) ? "DIFF" : "ok");
            for (int r = 0; r < 15; r++) if (A.r[r] != B.r[r]) printf("   r%d %08lx / %08lx\n", r, (unsigned long)A.r[r], (unsigned long)B.r[r]);
            printf("   code:"); for (int q = 0; q < w; q += 4) printf(" %08lx", (unsigned long)ld32(page + o + q)); printf("\n");
        }
        memcpy(t18_sram + 0x1000, ram0, 0x2000);
    }
    printf("XJTESTA %s: %d blocks ran\n", multi ? "sequences" : "single", ran);
    t18_fblk[0x10] = keep;
    heap_caps_free(page); heap_caps_free(ram0); heap_caps_free(ramA);
    xj_flush();
    return bad;
}

/* statistics: the blocks that ran most (bench) */
void t18_xjit_stats(void)
{
    if (!xj_tab) return;
    uint32_t tot = 0, totw = 0, why[4] = { 0 };
    for (int i = 0; i < XJ_HASH; i++) if (xj_tab[i].fn && xj_tab[i].gen == xj_tgen) { tot += xj_tab[i].runs; totw += xj_tab[i].runs * xj_tab[i].ni; why[xj_tab[i].why & 3] += xj_tab[i].runs; }
    printf("XJSTAT time: translating %llu M ESP cycles, in translated code (entered from C) %llu M, lookups %lu taking %llu M (incl. translating)\n", (unsigned long long)(t18_xj_trcyc / 1000000u), (unsigned long long)(t18_xj_excyc / 1000000u), (unsigned long)t18_xj_gets, (unsigned long long)(t18_xj_getcyc / 1000000u));
    printf("XJSTAT redone for stops %lu | flushes: pool %lu, code %lu | block code %lu bytes, link stubs %lu bytes, pool now %lu\n", (unsigned long)t18_xj_redo, (unsigned long)t18_xj_flpool, (unsigned long)t18_xj_flcode,
           (unsigned long)t18_xj_bytes, (unsigned long)t18_xj_stubs, (unsigned long)xj_npool);
    printf("XJSTAT SIZE Thumb %lu instrs %lu bytes | ARM %lu instrs %lu bytes | loads/stores %lu: inline %lu + out-of-line %lu bytes | early exits %lu: %lu bytes | RAM checks %lu bytes\n",
           (unsigned long)t18_xj_bb[4], (unsigned long)t18_xj_bb[8], (unsigned long)t18_xj_bb[5], (unsigned long)t18_xj_bb[9], (unsigned long)t18_xj_bb[6], (unsigned long)t18_xj_bb[0], (unsigned long)t18_xj_bb[1], (unsigned long)t18_xj_bb[7], (unsigned long)t18_xj_bb[2], (unsigned long)t18_xj_bb[3]);
    printf("XJSTAT WORKING SET %lu distinct blocks, %lu bytes of code (cache %lu bytes in %d pieces, %lu piece changes)\n", (unsigned long)t18_xj_wsn, (unsigned long)t18_xj_wsb, (unsigned long)t18_xjit_cache_bytes(), xj_nreg, (unsigned long)t18_xj_regsw);
    printf("XJSTAT back in C (Thumb blocks): not linkable %lu, RAM/one %lu, device %lu, dynamic %lu, linkable %lu, to native leaf %lu, mode switch %lu | ARM block runs %lu\n", (unsigned long)t18_xj_why[0], (unsigned long)t18_xj_why[1], (unsigned long)t18_xj_why[2], (unsigned long)t18_xj_why[3], (unsigned long)t18_xj_why[4], (unsigned long)t18_xj_why[5], (unsigned long)t18_xj_why[6], (unsigned long)t18_xj_why[7]);
    printf("XJSTAT dispatch table (%u entries, emptied %lu times): %lu entries made | native leaf calls from translated code %lu (%lu call sites)\n", XJ_DT, (unsigned long)t18_xj_dclr, (unsigned long)t18_xj_dadd, (unsigned long)t18_xj_leafn, (unsigned long)t18_xj_leafbl); for (int q = 0; q < 8; q++) if (t18_xj_lfpc[q]) printf("XJSTAT block %08lx -> leaf %lu times\n", (unsigned long)t18_xj_lfpc[q], (unsigned long)t18_xj_lfrom[q]); printf("XJSTAT leaf not here: other %lu, stop inside %lu, budget %lu\n", (unsigned long)t18_xj_lfail[0], (unsigned long)t18_xj_lfail[1], (unsigned long)t18_xj_lfail[2]);
    printf("XJSTAT lookups turned down: no block %lu, budget %lu, stop inside %lu\n", (unsigned long)t18_xj_rej[0], (unsigned long)t18_xj_rej[1], (unsigned long)t18_xj_rej[2]);
    printf("XJSTAT runs %lu, instructions %lu (%.1f per run) | ended by: jump %lu, not done %lu, size %lu\n", (unsigned long)tot, (unsigned long)totw,
           tot ? (double)totw / tot : 0.0, (unsigned long)why[1], (unsigned long)why[2], (unsigned long)why[3]);
    for (int n = 0; n < 40; n++) {
        int best = -1;
        for (int i = 0; i < XJ_HASH; i++) if (xj_tab[i].fn && xj_tab[i].gen == xj_tgen && xj_tab[i].runs && (best < 0 || xj_tab[i].runs > xj_tab[best].runs)) best = i;
        if (best < 0) break;
        xj_ent *b = &xj_tab[best];
        printf("XJSTAT %08lx %s n%u runs %lu end %s %08lx%s\n", (unsigned long)(b->pc & ~1u), (b->pc & 1u) ? "ARM  " : "THUMB", b->ni, (unsigned long)b->runs,
               b->why == 1 ? "jump" : b->why == 2 ? "STOP" : "size", (unsigned long)b->endop, b->copy ? " ram" : "");
        b->runs = 0;
    }
}

/* PSRAM code cache probe (bench): code changed in place must run the new version after xj_sync */
int t18_xjit_probe_ext(void *mem)
{
    uint8_t *d = mem; typedef int (*fn_t)(void); fn_t f = (fn_t)(void *)((uintptr_t)d + 0x06000000u);
    int ext0 = xj_ext; xj_ext = 1;
    xe_t e = { d, d + 64, 0 }; xe_entry32(&e); xe_movi(&e, 2, 1); xe_retw_n(&e);
    xj_sync(d, 16);
    int r1 = f();
    e.p = d; xe_entry32(&e); xe_movi(&e, 2, 2); xe_retw_n(&e);
    uint32_t c0 = esp_cpu_get_cycle_count();
    xj_sync(d, 16);
    uint32_t c1 = esp_cpu_get_cycle_count();
    int r2 = f();
    e.p = d + 3; xe_movi(&e, 2, 3);                  /* only the movi changes */
    xj_sync(d + 3, 3);
    int r3 = f();
    printf("XJPROBE ext: first %d (want 1), changed %d (want 2), patched %d (want 3), one sync %lu ESP cycles\n", r1, r2, r3, (unsigned long)(c1 - c0));
    xj_ext = ext0;
    return r1 == 1 && r2 == 2 && r3 == 3;
}
