// SPDX-License-Identifier: GPL-3.0-or-later
// TamaNest AMOLED 2.16, Digimon Color and Pendulum Color adapter. 2026-12-21
#include "dmc.h"
#include "digi_contact.h"
#include "dmc_bank.h"
#include "gpce4.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"   // (TamaNest 2026-12-30: dma_io)
extern "C" void vTaskDelay(const uint32_t ticks);   // (TamaNest 2027-01-02: poop_find; FreeRTOS's headers clash with BIT here)
#endif

namespace {
struct Edition {
    uint32_t prefix, image; // stable index and snapshot IDs, independent of mod contents
    const char *title;
    uint32_t wait, blit;
    uint16_t tick, calls;
    uint16_t debug_idle, debug_status; // cartridge word indices for the two ABC handlers
    bool pendulum=false;
};
constexpr Edition editions[] = {
    {0xc0f1c9a2,0x2b998d83,"DMC VER.1",     0x230321,0x207ca3,0x850,0,0x4680,0x55be},
    {0xe05f1c5c,0x62680702,"DMC VER.2",     0x230321,0x207b96,0x850,0,0x4a81,0x54b1},
    {0x868e0002,0xd830ccd6,"DMC VER.3",     0x230321,0x207f7a,0x850,0,0x4728,0x5196},
    {0xe42b880b,0xa2441053,"DMC VER.4",     0x230321,0x207e8a,0x850,0,0x4714,0x5628},
    {0xc2b6a9ab,0xfb76ca73,"DMC VER.5",     0x230321,0x207e9f,0x850,0,0x4714,0x563d},
    {0x2e3ac192,0xf7f22537,"DMC GODZILLA",  0x230349,0,0x863,2,0x4abd,0x78d9},
    {0x7ec74954,0x61989cec,"MONSTER HUNTER",0x230339,0,0x857,1,0x4bf0,0x5bdb},
    {0x9cdb84c2,0x9f29e56a,"DMC XROS WARS",0x23034b,0,0x8ca,3,0x56e9,0x7f43},
    // 231024A. 0..5 share the original service layout. 6 and 7 move
    // the power/pendulum variables. Godzilla also moves the entry points.
    {0x2f8d8e2f,0xa0a9ef41,"0 VIRUS BUSTERS",  0x23037f,0,0x85e,0,0x6b89,0x95dc,true},
    {0x9d67ab38,0x4345232b,"1 NATURE SPIRITS", 0x23037f,0,0x85e,0,0x6e37,0x9a2b,true},
    {0x7eb0e6e3,0xc6e8da50,"2 DEEP SAVERS",    0x23037f,0,0x85e,0,0x6e16,0x9a0a,true},
    {0xd6171aa0,0x3a05a8b6,"3 NIGHTMARE SOLDIERS",0x23037f,0,0x85e,0,0x6e19,0x9a0d,true},
    {0x0588b694,0x9c4300c7,"4 WIND GUARDIANS", 0x23037f,0,0x85e,0,0x706f,0x9552,true},
    {0xd475afad,0x9bac563d,"5 METAL EMPIRE",   0x23037f,0,0x85e,0,0x7075,0x9558,true},
    {0x004b3989,0x7271b666,"6 SAIYU WARRIORS", 0x230384,0,0x85e,5,0x6c30,0x9c96,true},
    {0x8b67f6fb,0xb7801737,"7 TOHO BRAVES",    0x230384,0,0x85e,5,0x6bf8,0x9c4e,true},
    {0x271af257,0xc805e278,"PENC GODZILLA",    0x2303ab,0,0x8c6,4,0x7173,0x9687,true},
    {0xc7fe23e5,0x41e06d33,"8 CELESTIAL WALKER",0x230384,0,0x8bc,6,0x7813,0xab2a,true},
    {0x279c4af9,0x9e1d8ca0,"9 ASTRAL SENTINEL", 0x230384,0,0x8bc,6,0x7837,0xaae7,true},
    {DMC_FP_20TH,0xea622cbe,"DIGIMON COLOR 20TH",0x230321,0x207ca3,0x850,0,0,0},
};
constexpr uint32_t penc_bios_hash=0xec200594u;
constexpr uint32_t initial=2166136261u, bios_hash=0x49cacad7u;
constexpr size_t block_size=65536;
// Each cartridge has a native dispatch table of little-endian, 32-bit
// word addresses. These slots differ even between Ver.1/2, Ver.4/5,
// PenC 8/9 and the two-partner 20TH layout. A mod may hook several.
// Use IDs instead of table order so Bank edition numbers stay unchanged.
constexpr uint8_t slots[]={6,7,8,9,10,11,19,36,39};
struct Dispatch {
    uint32_t id, offset;
    uint32_t handler[sizeof slots];
};
constexpr Dispatch dispatch[] = {
    {0xc0f1c9a2,0x0c46,{0x205484,0x202b1f,0x204f76,0x201333,0x2060ce,0x2059b7,0x20023f,0x2099dd,0x207d2a}}, // DMC VER.1
    {0xe05f1c5c,0x0c46,{0x205377,0x202b1f,0x203975,0x201333,0x205fc1,0x2058aa,0x20023f,0x2098d0,0x207c1d}}, // DMC VER.2
    {0x868e0002,0x0c46,{0x20505c,0x202bc7,0x20558f,0x2013af,0x206ac6,0x205b11,0x20023f,0x209cdc,0x208001}}, // DMC VER.3
    {0xe42b880b,0x0c46,{0x2054ee,0x202bb3,0x204b60,0x2013af,0x2069d6,0x205a21,0x20023f,0x209bdb,0x207f11}}, // DMC VER.4
    {0xc2b6a9ab,0x0c46,{0x205503,0x202bb3,0x20502a,0x2013af,0x2069eb,0x205a36,0x20023f,0x209bf0,0x207f26}}, // DMC VER.5
    {0x2e3ac192,0x0ad4,{0x207796,0x20275a,0x20813b,0x2011be,0x206ed5,0x20597c,0x20022a,0x20ba3f,0x209769}}, // DMC GODZILLA
    {0x7ec74954,0x0abc,{0x205a79,0x202c3f,0x2005c6,0x2011ac,0x207080,0x205515,0x200226,0x20a48e,0x2085a9}}, // MONSTER HUNTER
    {0x9cdb84c2,0x195c,{0x203d7c,0x207deb,0x2071e7,0x2083fd,0x2040ec,0x203a1d,0x200f58,0x200d40,0x200d40}}, // DMC XROS WARS
    {0x2f8d8e2f,0x0aea,{0x201ab9,0x209477,0x202a24,0x204d3d,0x2061c1,0x201fc1,0x2058a9,0x20048e,0x2005f3}}, // 0 VIRUS BUSTERS
    {0x9d67ab38,0x0c32,{0x201a2e,0x2098c6,0x202972,0x204fef,0x206497,0x201f36,0x204c83,0x200532,0x200697}}, // 1 NATURE SPIRITS
    {0x7eb0e6e3,0x0da2,{0x201a04,0x2098a5,0x202948,0x204fc5,0x206476,0x201f0c,0x204c59,0x200532,0x20074f}}, // 2 DEEP SAVERS
    {0xd6171aa0,0x0dba,{0x201a10,0x2098a8,0x202954,0x204fd1,0x206479,0x201f18,0x204c65,0x200532,0x20075b}}, // 3 NIGHTMARE SOLDIERS
    {0x0588b694,0x0aea,{0x201a84,0x2093ed,0x2029ef,0x204d00,0x206184,0x201f8c,0x20586c,0x20048e,0x2005f3}}, // 4 WIND GUARDIANS
    {0xd475afad,0x0aea,{0x201a8d,0x2093f3,0x2029f8,0x204d0c,0x206190,0x201f95,0x205878,0x20048e,0x2005f3}}, // 5 METAL EMPIRE
    {0x004b3989,0x0c2c,{0x201aa4,0x209b31,0x2087c6,0x20498d,0x206258,0x201fac,0x2054f9,0x20052f,0x200694}}, // 6 SAIYU WARRIORS
    {0x8b67f6fb,0x0c2c,{0x201a6c,0x209ae9,0x20878e,0x204955,0x206220,0x201f74,0x2054c1,0x20052f,0x200694}}, // 7 TOHO BRAVES
    {0x271af257,0x141c,{0x201968,0x209527,0x204771,0x204e8e,0x2087dc,0x202010,0x2059d9,0x20086d,0x200a8c}}, // PENC GODZILLA
    {0xc7fe23e5,0x0aea,{0x202b93,0x20a9ac,0x209b3a,0x204bca,0x206464,0x201de2,0x20575f,0x20048e,0x200607}}, // 8 CELESTIAL WALKER
    {0x279c4af9,0x0aea,{0x202b93,0x20a969,0x209444,0x20483c,0x206488,0x201de2,0x205783,0x20048e,0x200607}}, // 9 ASTRAL SENTINEL
    {DMC_FP_20TH,0x0c46,{0x23b6b7,0x239932,0x23af09,0x230491,0x21426f,0x23dc8b,0x20023f,0x2099dd,0x207d2a}}, // DIGIMON COLOR 20TH
};
static_assert(sizeof dispatch/sizeof *dispatch==sizeof editions/sizeof *editions);
static_assert(0x195c+4*(39+1)<=DMC_LAYOUT_OFFSET+DMC_LAYOUT_SIZE);

// Reference bodies only for the explicit dmc_modified() diagnostic.
struct Body { uint32_t prefix, body; };
constexpr Body bodies[] = {
    {0xc0f1c9a2,0xf24258dd},{0xe05f1c5c,0x37fb8591},{0x868e0002,0x38f7747e},{0xe42b880b,0xd1f24a91},
    {0xc2b6a9ab,0xd8436ff4},{0x2e3ac192,0xcaf6d920},{0x7ec74954,0xaa6c077a},{0x9cdb84c2,0xdd01e364},
    {0x2f8d8e2f,0xd1beda64},{0x9d67ab38,0x2c43e6d7},{0x7eb0e6e3,0x81ddfbff},{0xd6171aa0,0x3f8faced},
    {0x0588b694,0x3c50bbac},{0xd475afad,0x7d80caed},{0x004b3989,0xde03ff4e},{0x8b67f6fb,0x36f1f32b},
    {0x271af257,0xb46f3f68},{0xc7fe23e5,0x4cd3abad},{0x279c4af9,0xc425a35f},
};
uint32_t body_hash(uint32_t prefix) {
    for(const auto &b: bodies) if(b.prefix==prefix) return b.body;
    return 0;
}
// Keep old RIX and save identifiers. The separate legacy Ver.1 Bank
// still uses DMC_FP_MOD for cartridges with the known alternate artwork.
struct Alias { uint32_t fp, edition; const char *title; };
/* (TamaNest 2027-01-02) Rurounik's R104/R105: the 20th edition is its own edition (DMC_FP_20TH, found by its dispatch
 * layout), so the old "Ver. REVIVAL" alias to Ver.1 is gone; the legacy fan mod keeps TamaNest's name DMC VER.6. */
constexpr Alias aliases[] = { {DMC_FP_20TH_JP1,DMC_FP_20TH,nullptr}, {0x685e8449,0x868e0002,nullptr}, {DMC_FP_V6,0xc0f1c9a2,"DMC VER.6"} };
/* (TamaNest 2026-12-29) the native sprite drawing copies Bandai's routine (words blit-0x300 .. blit+0x100). A cartridge
 * that changed it (Ver. REVIVAL hooks two calls into it) draws the normal way; the English patches of Ver.1-6 leave it as is. */
struct BlitCode { uint32_t prefix, hash; };
constexpr BlitCode blit_code[] = {
    {0xc0f1c9a2,0x57a0d423},{0xe05f1c5c,0x9db73a8d},{0x868e0002,0x5c9835b7},{0xe42b880b,0x4389d8d5},{0xc2b6a9ab,0x96a67efb},
};
const Edition *lookup(uint32_t fp) {
    for(const auto &a: aliases) if(a.fp==fp) fp=a.edition;
    for(const auto &e: editions) if(e.prefix==fp) return &e;
    return nullptr;
}
uint32_t hash(const void *p, size_t n, uint32_t h=initial) {
    auto src=static_cast<const uint8_t *>(p);
    while(n--) h=(h ^ *src++) * 16777619u;
    return h;
}
// (TamaNest 2026-12-30, memory tour on the 2.16) the save lives in PSRAM; read or written in one go, the SD driver asked
// for an 8 KB internal copy buffer it could not get in games (failed requests, logged and reported). Now it goes through a
// small internal DMA buffer of our own, sized from the largest free block (up to 4 KB, 2 KB left over); none = as before.
#ifdef ESP_PLATFORM
static size_t io_piece() {
    const size_t big=heap_caps_get_largest_free_block(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    size_t want=4096;
    while(want>=512 && want+2048>big) want/=2;
    return want>=512 ? want : 0;
}
static bool dma_io(FILE *f, void *p, size_t n, bool wr) {
    const size_t cap=io_piece();
    uint8_t *buf=cap ? static_cast<uint8_t *>(heap_caps_malloc(cap,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL)) : nullptr;
    if(!buf) return wr ? std::fwrite(p,1,n,f)==n : std::fread(p,1,n,f)==n;
    std::setvbuf(f,nullptr,_IONBF,0);              // (no stdio copy in between)
    auto *q=static_cast<uint8_t *>(p);
    bool ok=true;
    while(ok && n) {
        const size_t k=n<cap ? n : cap;
        if(wr) { std::memcpy(buf,q,k); ok=std::fwrite(buf,1,k,f)==k; }
        else { ok=std::fread(buf,1,k,f)==k; if(ok) std::memcpy(q,buf,k); }
        q+=k; n-=k;
    }
    heap_caps_free(buf);
    return ok;
}
#else
static bool dma_io(FILE *f, void *p, size_t n, bool wr) {
    return wr ? std::fwrite(p,1,n,f)==n : std::fread(p,1,n,f)==n;
}
#endif
bool exact(FILE *f, void *dst, size_t size) {
    return dma_io(f,dst,size,false) && std::fgetc(f)==EOF && !std::ferror(f);
}
// Only fixed-size guest data. No host addresses, vtables, code or ROM pages.
struct Saved {
    uint32_t checksum, magic, version, length, image;
    uint64_t deadline, now, next[Gpce4::SRC_COUNT], spi_next;
    unsp_device::internal_unsp_state cpu;
    Gpce4State regs;
    uint32_t addr;
    int32_t state, step;
    uint8_t latch, status, config;
    uint16_t ram[4096];
    uint8_t nv[SparseRom::total-SparseRom::first];
    St7735 lcd;
    uint32_t digest() const {
        return hash(reinterpret_cast<const uint8_t*>(this)+4,sizeof(*this)-4);
    }
};
static_assert(std::is_trivially_copyable_v<Saved>);
struct Saved20 : Saved { uint8_t extra[SparseRom::extra_size]; };
static_assert(sizeof(Saved20)==sizeof(Saved)+SparseRom::extra_size);
constexpr uint32_t magic=0x434d4454, version=1;
}

struct Dmc {
    Gpce4 g;
    unsp_20_device c;
    SparseRom rom;
    const Edition *ed;
    uint8_t bank_edition, bank_slot;
    uint64_t bank_seen[3]; // UI progress since the last checkpoint. Never serialized into Saved.
    void (*release)(void *);
    uint8_t *bios;
    Saved *save;
    uint32_t pages;
    uint64_t deadline;
    uint64_t draw_at;
    uint32_t writes;
    uint32_t settings_us; // transient key pulse, never part of a checkpoint
    // UI metadata only. Never change the version 1 checkpoint layout.
    uint32_t pet_addr;
    uint32_t blit_hash=0;  // TamaNest 2026-12-29: hash of the sprite routine (blit_ok)
    // TamaNest 2026-12-30/31 (PINK POOP): where the poop pictures are, as the cartridge has them, and the pink copies
    uint32_t poop_at[4]{};
    uint8_t poop_n=0;
    bool poop_looked=false; int poop_pink=0;   /* (0 normal, 1 pink, 2 rainbow) */
    uint16_t poop_orig[4][576]{}, poop_new[4][576]{};
    uint16_t pet_species;
    bool pet_flip;

    bool color20() const { return ed->prefix==DMC_FP_20TH; }
    // Retail snapshots keep their exact ABI and checksum. The additional
    // pages follow the same snapshot for disk saves and network rollback.
    size_t save_size() const { return color20()?sizeof(Saved20):sizeof(Saved); }
    void init_save(void *buffer){
        if(color20()) save=new(buffer) Saved20{};
        else save=new(buffer) Saved{};
    }
    DmcResult load(const char *image, const char *mask, uint32_t hint, void *(*alloc)(size_t)) {
        // Reuse the first page for detection, even on a direct open or a stale
        // ROM index. dmc_close owns the file and scratch on every early return.
        rom.scratch=static_cast<uint8_t*>(alloc(block_size));
        if(!rom.scratch) return DMC_NOMEM;
        rom.file=std::fopen(image,"rb");
        if(!rom.file) return DMC_IO;
        auto buf=rom.scratch;
        if(std::fread(buf,1,block_size,rom.file)!=block_size) return DMC_IO;
        ed=lookup(dmc_identify(buf+DMC_LAYOUT_OFFSET,DMC_LAYOUT_SIZE));
        if(!ed) return DMC_IMAGE;
        const unsigned number=1+(ed-editions);
        const bool legacy=hint==DMC_FP_MOD && ed->prefix==DMC_FP_V1;
        bank_edition=color20() ? uint8_t(DB_20TH) : legacy ? uint8_t(DB_MOD) : uint8_t(number+(number>=DB_MOD));
        bios=static_cast<uint8_t*>(alloc(block_size));
        if(!bios) return DMC_NOMEM;
        FILE *f=std::fopen(mask,"rb");
        if(!f) return DMC_BIOS;
        bool ok=exact(f,bios,block_size);
        std::fclose(f);
        if(!ok || hash(bios,block_size)!=(ed->pendulum ? penc_bios_hash : bios_hash)) return DMC_BIOS;
        void *buffer=alloc(save_size());
        if(!buffer) return DMC_NOMEM;
        init_save(buffer);
        if(color20()){
            rom.extra=static_cast<uint8_t*>(alloc(SparseRom::extra_size));
            if(!rom.extra) return DMC_NOMEM;
        }
        f=rom.file;
        bool streaming=false;
        DmcResult r=DMC_OK;
        for(unsigned i=0;i<128;i++) {
            if(i && std::fread(buf,1,block_size,f)!=block_size) {r=DMC_IO; break;}
            if(rom.extra){
                if(i==126) std::memcpy(rom.extra,buf+0x3000,0x8000);
                if(i==127) std::memcpy(rom.extra+0x8000,buf+0x3000,0x9000);
            }
            const bool used=std::any_of(buf,buf+block_size,[](uint8_t x){return x!=0;});
            if(i==127) std::memcpy(rom.nv,buf+0xc000,sizeof rom.nv);
            if(used) {
                auto ptr=streaming?nullptr:static_cast<uint8_t*>(alloc(block_size));
                if(!ptr) {
                    streaming=true;
                    rom.backed[i]=true;
                } else {
                    std::memcpy(ptr,buf,block_size);
                    rom.blocks[i]=ptr;
                    ++pages;
                }
            }
        }
        if(r==DMC_OK && (std::fgetc(f)!=EOF || std::ferror(f))) r=DMC_IMAGE;
        if(!streaming) {
            std::fclose(f); rom.file=nullptr;
            release(rom.scratch); rom.scratch=nullptr;
        }
        return r;
    }
    // Xros Wars startup expects a six-word animation table at DS:0001.
    // The 221017A mask has no initializers for it. Restore only the empty
    // table, including in DMC1 states. The cartridge selects group 0/1
    // via RAM[0887] and supplies the base IDs at 201b18 and 201b1c.
    void egg_tables() {
        // PenC Godzilla also uses RAM[1+3*group+frame]. The two bases
        // are the sprite IDs in the cartridge's egg selection screen.
        if(ed->calls!=3 && ed->calls!=4) return;
        for(int i=1;i<=6;i++) if(g.ram[i]) return;
        for(unsigned k=0;k<2;k++){
            unsigned off=ed->calls==4 ? 0x41d7+0x17*k : 0x1b18+4*k;
            unsigned base=rom.read16(2*off);
            for(unsigned j=0;j<3;j++) g.ram[1+3*k+j]=uint16_t(base+j);
        }
    }
    bool blit_ok() {
        if(!ed->blit) return false;
        uint32_t want=0;
        for(const auto &b: blit_code) if(b.prefix==ed->prefix) want=b.hash;
        uint32_t h=initial;
        const uint32_t w0=(ed->blit&0x1fffffu)-0x300u;
        for(uint32_t w=w0; w<w0+0x400u; w++){
            const uint16_t v=rom.read16(2*w);
            h=(h^(v&0xff))*16777619u; h=(h^(v>>8))*16777619u;
        }
        blit_hash=h;
#ifdef DMC_HOSTLOG
        std::printf("blit routine %08x (want %08x)\n",(unsigned)h,(unsigned)want);
#endif
        return h==want;
    }
    void boot() {
        g.set_images(bios,block_size,&rom);
        g.set_cpu(&c);
        g.mask_irq0_timer=true;
        c.m_bus=&g;
        c.m_vectorbase=0x4010;
        auto &s=*c.m_core;
        s.m_r[7]=g.read16(0x4017);
        s.m_fir_move=1; s.m_pri=8; s.m_divq_bit=0xffffffffu;
        c.m_lcd_fill=[](void *p,uint16_t v,uint32_t n){return static_cast<Gpce4*>(p)->lcd_fill_pixels(v,n);};
        c.m_lcd_push=[](void *p,const uint16_t *v,uint32_t n){return static_cast<Gpce4*>(p)->lcd_push_pixels(v,n);};
        c.m_lcd_fill_opaque=c.m_lcd_push_opaque=&g;
        // IOB0/1 are unbridged on a normal 20th. JP1-On is selected
        // by the cartridge itself. Leave IOB3 (contact) and USB alone.
        if(color20()) g.m_port_in[1]&=~3u;
        c.color20=color20();
        // (TamaNest) a mod that changed the sprite routine draws the normal way (blit_ok); the 20th's own drawing is
        // handled natively by Rurounik's color20 path
        const uint32_t blit=(color20() || blit_ok()) ? ed->blit : 0;
        c.wait_pc=ed->wait; c.blit_pc=blit; c.band_pc=blit && !color20()?blit-0x26e:0;
        c.random_pc=0x200000u | c.read16(c.wait_pc+1);
        c.tick_addr=ed->tick; c.callset=ed->calls; c.pendulum=ed->pendulum;
        c.debug_idle=0x200000u+ed->debug_idle;
        c.debug_status=0x200000u+ed->debug_status;
        c.debug_jumper=ed->pendulum ? c.relocate_ram(0xcc9)
            : ed->calls==3 ? 0xd35 : ed->calls==2 ? 0xcc8 : ed->calls==1 ? 0xcbc : 0xcb3;
        c.debug_power=c.debug_jumper-(ed->pendulum || ed->calls==3 ? 27u : 26u);
        egg_tables();
        deadline=draw_at=writes=pet_addr=settings_us=0;
    }
    bool good() const {return !c.fault && !rom.fault;}
    void capture(Saved &s) const;
    bool restore(const Saved &s);
};

bool dmc_is_penc(uint32_t fp) {
    auto ed=lookup(fp);
    return ed && ed->pendulum;
}
bool dmc_motion_listening(const Dmc *d) {
    // IRQ2 is multiplexed. Mode 2 polls IOA1 at 1 kHz, mode 1 is link I/O.
    return d->ed->pendulum && (d->g.m_interrupt_ctrl&0x2000) &&
           d->g.ram[d->c.relocate_ram(0xca0)]==2 && dmc_screen_on(d);
}

DmcPendulumState dmc_pendulum_state(const Dmc *d) {
    if(!d->ed->pendulum)return {};
    const auto *r=d->g.ram;
    return {r[d->c.relocate_ram(0xd3e)],r[d->c.relocate_ram(0xcac)]};
}

// IOB3 is the two-contact data line. The firmware bit-bangs one complete
// record with the pin set to output. At input the controller decodes
// eight little-endian words. Its Timer C interrupt also serves the PenC
// pendulum. Never treat that activity as link traffic.
static unsigned contact_base(const Dmc *d) {
    const auto &e=*d->ed;
    if(e.pendulum) return d->c.relocate_ram(0xccc);
    switch(e.calls){
        case 1: return 0xcbf; // Monster Hunter
        case 2: return 0xccb; // DMC Godzilla
        case 3: return 0xd38; // Xros Wars
        default: return 0xcb6;
    }
}
static uint8_t word_port(const Dmc *d) {
    const auto r=d->g.ram;
    if(!d->color20() || r[0xc88]!=0x0b || r[0xed8]!=6) return 0;
    switch(r[0xf25]){
    case 0: return DMC_PORT_OTHER;
    case 1: return DMC_PORT_SINGLE;
    case 2: case 3: return DMC_PORT_COPY;
    case 4: return DMC_PORT_TAG;
    default:return 0;
    }
}
DmcPins dmc_pins(const Dmc *d) {
    const auto &g=d->g;
    const auto &w=d->c.cable;
    if(w.hold) return {0,true,false};
    if(uint8_t mode=word_port(d)){
        // SINGLE and TAG advertise their mode before the native intro
        // releases B. Freezing here would also freeze the 64 Hz countdown.
        // Only gate the initial contact. Later turns use the cable state.
        const bool intro=(mode==DMC_PORT_SINGLE || mode==DMC_PORT_TAG) && g.ram[0xec6];
        return {mode,false,!w.incoming && (w.seq ? w.waiting : !intro)};
    }
    DmcPins pins{0,(g.m_iob_direction&8)!=0,false};
    if(pins.driving || !(g.m_interrupt_ctrl&0x2000) || !dmc_screen_on(d)) return pins;
    const unsigned base=contact_base(d);
    if(!g.ram[base] || g.ram[base]>7) return pins;
    pins.service=DMC_PORT_COLOR;
    if(d->ed->pendulum) {
        const unsigned state=base-0x30;
        if(g.ram[state+4]!=1) return {};
        // Jogres shares its header with PenC Battle. Its native opcodes
        // and the number of turns differ, so never mix these peers.
        switch(g.ram[state]){
            case 0x0f: pins.service=DMC_PORT_PEN; break;
            case 0x10: break; // common Digimon battle
            case 0x13: pins.service=DMC_PORT_JOGRES; break;
            default: return {};
        }
    } else if(d->ed->calls==3 && g.ram[0xd08]!=0x11) pins.service=DMC_PORT_XROS;
    pins.ready=g.ram[base]==2;
    return pins;
}
// The guest still constructs all records, checks the opcode and checksum,
// and computes the outcome. Reject malformed frames before writing any RAM.
bool dmc_contact_read(const Dmc *d,uint8_t service,uint8_t *bytes) {
    if(dmc_word_port(service)){
        const auto &w=d->c.cable;
        if(!d->color20() || !w.seq) return false;
        uint16_t data[8]={0x4744,0x3032,uint16_t(0x30+w.seq-1),service,w.tx,w.role,0,0};
        data[7]=digi_contact::checksum(data);
        std::memcpy(bytes,data,sizeof data);
        return true;
    }
    return digi_contact::encode(d->g.ram+contact_base(d)+20,service,bytes);
}
bool dmc_contact_write(Dmc *d,uint8_t service,const uint8_t *bytes) {
    const auto pins=dmc_pins(d);
    if(!pins.ready || !service || pins.service!=service) return false;
    uint16_t words[8];
    if(dmc_word_port(service)){
        auto &w=d->c.cable;
        std::memcpy(words,bytes,sizeof words);
        if(words[0]!=0x4744 || words[1]!=0x3032 || words[2]!=0x30+w.seq || words[3]!=service ||
           words[5]!=(d->g.ram[0xf25]^(service==DMC_PORT_COPY)) || words[6] ||
           words[7]!=digi_contact::checksum(words)) return false;
        if(w.seq>=(service==DMC_PORT_OTHER?4:20)) return false;
        if(!w.seq) d->g.m_port_in[1]&=~8u;
        w.incoming=true; w.rx=words[4]; ++w.seq;
        return true;
    }
    if(!digi_contact::decode(bytes,service,words)) return false;
    auto *rx=d->g.ram+contact_base(d);
    std::memcpy(rx+2,words,sizeof words);
    rx[0]=6; // receiver has completed a full record, not the battle result
    return true;
}
bool dmc_header(uint32_t v0,size_t size) {
    return size==SparseRom::total && (v0==0x0b08da88u || v0==0x2042da88u || v0==0xda889a90u);
}
bool dmc_color20(const Dmc *d) { return d->color20(); }
// L/R on JP1 uses a real two-second C to keep the saved partners.
bool dmc_native_c(const Dmc *d) { return d->color20() && d->g.ram[0xc88]==0x27 && !d->g.ram[0xc8a]; }
uint32_t dmc_identify(const uint8_t *window,size_t size) {
    if(!window || size<DMC_LAYOUT_SIZE) return 0;
    uint32_t id=0;
    unsigned best=sizeof slots/2;
    for(const auto &entry:dispatch){
        unsigned matches=0;
        for(size_t i=0;i<sizeof slots;++i){
            // Several tables are only halfword aligned.
            const auto *p=window+(entry.offset-DMC_LAYOUT_OFFSET)+4*slots[i];
            const uint32_t addr=p[0] | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
            matches+=addr==entry.handler[i];
        }
        if(matches>best){best=matches;id=entry.id;}
        else if(matches==best) id=0; // never guess which save layout to write
    }
    return id;
}
bool dmc_modified(const Dmc *d) {
    if(!d || d->color20()) return false;
    // Diagnostic only. Preserve the public API without scanning the image
    // on boot or treating a played cartridge's save sectors as a patch.
    uint32_t digest=initial;
    for(uint32_t off=0;off<SparseRom::first;off+=4096){
        const auto *p=d->rom.ptr(off);
        if(p) digest=hash(p,4096,digest);
        else for(unsigned j=0;j<4096;++j) digest*=16777619u; // sparse zero page
    }
    return digest!=body_hash(d->ed->prefix);
}
const char *dmc_title(uint32_t fp) {
    for(const auto &a: aliases) if(a.fp==fp && a.title) return a.title;
    auto ed=lookup(fp);
    return ed ? ed->title : nullptr;
}
DmcResult dmc_open(Dmc **out,const char *image,const char *mask,uint32_t fp,
                   void *(*alloc)(size_t),void (*release)(void *)) {
    *out=nullptr;
    auto mem=alloc(sizeof(Dmc));
    if(!mem) return DMC_NOMEM;
    auto d=new(mem) Dmc{};
    d->release=release;
    auto r=d->load(image,mask,fp,alloc);
    if(r!=DMC_OK){dmc_close(d);return r;}
    d->boot(); *out=d;
    return DMC_OK;
}
void dmc_close(Dmc *d) {
    if(!d) return;
    auto release=d->release;
    for(auto p:d->rom.blocks) if(p) release(const_cast<uint8_t*>(p));
    if(d->rom.file) std::fclose(d->rom.file);
    if(d->rom.extra) release(d->rom.extra);
    if(d->rom.scratch) release(d->rom.scratch);
    if(d->bios) release(d->bios);
    if(d->save) {d->save->~Saved(); release(d->save);}
    d->~Dmc(); release(d);
}
void dmc_restart(Dmc *d) {
    d->c.~unsp_20_device();
    d->g.~Gpce4();
    new(&d->g) Gpce4();
    new(&d->c) unsp_20_device();
    d->boot();
}
// The verified Xros sequencer stores the cursor in bytes after each pair.
// The shared melodies (3..8, 10, 24, 25) and startup (2) use DMC.
// The short menu sounds and Xros-specific tracks use the PenC response.
// Classify at production time so a queued note never reads live game RAM.
static bool xros_penc(uint32_t pos) {
    return (pos>=0x200 && pos<0x214) || (pos>=0x6b0 && pos<0x838) ||
           (pos>=0x8b8 && pos<0xcf8) || (pos>=0xdcc && pos<0xf10);
}
uint32_t dmc_voice(const Dmc *d) {
    const auto hz=dmc_note(d);
    if(!hz) return 0;
    if(d->ed->pendulum)
        return hz | DMC_TONE_PENC | ((d->g.m_io_ctrl&8) ? 0u : uint32_t(DMC_TONE_SOFT));
    if(d->ed->calls!=3) return hz;
    const auto ram=d->g.ram;
    const uint32_t pos=ram[0xd15] | (uint32_t(ram[0xd16])<<16);
    return hz | (xros_penc(pos) ? uint32_t(DMC_TONE_PENC) : 0u);
}
static uint8_t settings_key(Dmc *d,uint8_t keys,uint32_t us);
bool dmc_step(Dmc *d,uint32_t us,uint8_t keys) {
    return dmc_step_audio(d,us,keys,0,nullptr);
}
bool dmc_step_audio(Dmc *d,uint32_t us,uint8_t keys,uint64_t origin_ns,DmcToneSink emit) {
    auto &g=d->g; auto &c=d->c;
    if(c.color20){
        auto &w=c.cable;
        const bool driving=w.hold!=0;
        w.hold=w.hold>us?w.hold-us:0;
        w.timeout=w.timeout>us?w.timeout-us:0;
        if(word_port(d)) keys&=~1u; // reserve A for the online shortcut
        else if(!driving && w.seq){w={}; g.m_port_in[1]|=8;}
    }
    if(d->settings_us || (keys&DMC_SETTINGS))keys=settings_key(d,keys,us);
    // The three keys are active low. IOA1 is active HIGH and stays
    // low at rest, or the original BIOS keeps counting phantom shakes.
    uint16_t ioa=uint16_t(~((keys&7u)<<3));
    if(c.pendulum && (!(keys&DMC_SHAKE) || !dmc_motion_listening(d)))ioa&=0xfffdu;
    g.set_port(0,ioa);
    const uint64_t start=d->deadline;
    uint32_t voice=emit ? dmc_voice(d) : 0;
    if(emit) emit(origin_ns,voice); // queue deduplicates, also resyncs after a pause
    d->deadline+=uint64_t(us)*96;
    while(g.now()<d->deadline && d->good()) {
        int cyc=g.cycles_to_next_event(std::min<uint64_t>(48000,d->deadline-g.now()));
        c.m_core->m_icount=cyc-1;
        c.execute_run();
        g.tick(cyc-1-c.m_core->m_icount);
        // Observe existing event boundaries (normally <=0.5 ms) without
        // splitting an instruction budget, running an extra tick or IRQ.
        if(emit) {
            const auto next=dmc_voice(d);
            if(next!=voice){
                const auto delta=std::min(g.now(),d->deadline)-start;
                emit(origin_ns+delta*1000u/96u,next);
                voice=next;
            }
        }
    }
    if (d->writes!=g.lcd.m_px_writes) {
        d->writes=g.lcd.m_px_writes;
        d->draw_at=g.now();
    }
    return d->good();
}
const uint16_t *dmc_screen(const Dmc *d) {return d->g.lcd.fb+DMC_LCD_TOP*DMC_PITCH;}
bool dmc_screen_on(const Dmc *d) {return d->g.lcd.display_on && !d->g.lcd.sleep;}
// The selected dispatch layout also determines the native pet addresses.
// The home state is followed by its previous state and the current page.
namespace {
struct PetLayout {
    unsigned home, pet, flag, food, power, status, cursor, debug_pending;
};
PetLayout layout(const Edition &e) {
    if(e.pendulum){
        if(e.calls==6) return {0xcfa,0x882,5,0xd53,0xd54,7,0xd51,0xd8a};
        if(e.calls==4) return {0xd04,0x882,6,0xd5d,0xd5e,7,0xd5b,0xd95};
        return {0xc9c,0x822,5,0xcf5,0xcf6,7,0xcf3,e.calls==5 ? 0xd27u : 0xd22u};
    }
    switch(e.calls){
        case 1: return {0xc91,0x822,5,0xce8,0xcea,6,0xce6,0xd0d};
        case 2: return {0xc9d,0x822,5,0xcf4,0xcf6,6,0xcf2,0xd1f};
        case 3: return {0xd08,0x882,6,0xd66,0xd67,7,0xd64,0xdb1};
        default:return {0xc88,0x822,5,0xcdf,0xce1,6,0xcdd,0xd04};
    }
}
// Slot 9 follows the background and the eight icons on the home screen.
// Keep the address, not a crop of the LCD. A menu or an opponent cannot
// replace this pose. Never hold a pointer to an evictable ROM page.
void bank20_observe(Dmc *d);
void remember_pet(Dmc *d) {
    const auto m=layout(*d->ed);
    auto r=d->g.ram, p=r+0x608+9*12;
    if(d->color20())bank20_observe(d);
    else if(r[m.home]==4 && r[m.home+1]==4 && r[m.pet]==0x9876 && !r[m.pet+m.flag] &&
       r[m.pet+4]<dmc_bank_count(d->bank_edition))
        d->bank_seen[0] |= uint64_t(1)<<r[m.pet+4];
    if(r[m.home]!=4 || r[m.home+1]!=4 || r[m.home+2] || r[m.pet]!=0x9876 ||
       r[m.pet+m.flag] || r[0x7b8]<10 || r[0x7b8]>36 ||
       p[8]!=1 || p[4]!=48 || p[5]!=48 || p[11]>1 || p[0]>=0xfffe ||
       int16_t(p[3])<12 || p[3]>36)return;
    uint32_t addr=p[6]|(uint32_t(p[7])<<16);
    const bool small=d->color20() && (addr&0x40000000u);
    if(small) addr&=~0x40000000u;
    if(d->ed->blit){
        if(addr<0x200000u || addr>=0x400000u)return;
        addr-=0x200000u;
    }
    if(d->ed->calls!=3 && !d->c.penc_byte_sprites()){
        if(addr>=SparseRom::total/2)return;
        addr*=2;
    }
    if(addr<(d->color20()?0x40000u:0x80000u) || addr>SparseRom::first-48*48*2 || (addr&1))return;
    d->pet_addr=addr|unsigned(small);
    d->pet_species=r[m.pet+4];
    d->pet_flip=p[11]!=0;
}
}
bool dmc_pet(Dmc *d,uint16_t *pixels,uint16_t key,uint8_t *w,uint8_t *h) {
    const auto m=layout(*d->ed);
    if(!d->good() || !pixels || !w || !h)return false;
    remember_pet(d);
    auto p=d->g.ram+m.pet;
    if(!d->pet_addr || p[0]!=0x9876 || p[4]!=d->pet_species || p[m.flag])return false;
    int l=48,t=48,r=0,b=0;
    for(int y=0;y<48;y++)for(int x=0;x<48;x++){
        int sx=d->pet_flip?47-x:x;
        unsigned at=d->pet_addr&1 ? 16*(y/3)+sx/3 : 48*y+sx;
        const uint16_t c=d->rom.read16((d->pet_addr&~1u)+2*at);
        uint16_t out=key;
        if(c!=0x07e0){ // transparent green used by the native compositor
            l=std::min(l,x); t=std::min(t,y);
            r=std::max(r,x+1); b=std::max(b,y+1);
            out=c==key ? uint16_t(c^0x20u) : c;
        }
        pixels[48*y+x]=out;
    }
    if(!d->good() || r<=l || b<=t)return false;
    *w=uint8_t(r-l); *h=uint8_t(b-t);
    for(int y=t;y<b;y++)std::memmove(pixels+(y-t)*(*w),pixels+48*y+l,(*w)*2);
    return true;
}
bool dmc_pet_flipped(const Dmc *d) { return d->pet_flip; }   // TamaNest 2026-12-22
// TamaNest 2026-12-30 (EZGROW): every Digimon Color / Pendulum Color cartridge keeps the minutes until the partner's next
// evolution (or hatching) in a timer counted down once a game minute (0xffff = no evolution waiting); setting it to 1 makes the
// cartridge run its own evolution check at the next minute. Next to it the life count = minutes of the current day of life (the
// cartridge adds one to the age when it passes 1439; it counts from the egg's countdown and keeps counting while the pet sleeps,
// minute for minute with the timer) and the age itself (the status page's years). Where they are (all 19 cartridges checked on the
// Mac by rolling the life count over, owner's question 2026-12-30): the age is always the word after the layout's flag word
// (pet+6, or pet+7 on Xros Wars and Pendulum Color Godzilla); timer +0x14 / life +0x15 everywhere except Celestial Walker and
// Astral Sentinel (calls 6): timer +0x13 / life +0x14 (+0x15 holds 0xffff there).
struct GrowAt { unsigned timer, life, age; };
static GrowAt grow_at(const Edition &e){
    const auto m=layout(e);
    if(e.pendulum && e.calls==6) return {0x13,0x14,m.flag+1};
    return {0x14,0x15,m.flag+1};
}
int32_t dmc_grow_minutes(const Dmc *d){
    const auto m=layout(*d->ed); const auto g=grow_at(*d->ed);
    const auto *p=d->g.ram+m.pet;
    if(!d->good() || p[0]!=0x9876 || p[m.flag])return -1;
    const uint16_t v=p[g.timer];
    return (v==0 || v==0xffff) ? -1 : v;
}
// GROW NOW skips the timer's minutes but one, so the same minutes are added to the life count: the pet is as old as it would
// have been if that time had really passed.
static uint32_t grow_life(const Dmc *d,int32_t left){
    const auto *p=d->g.ram+layout(*d->ed).pet;
    return (uint32_t)p[grow_at(*d->ed).life]+(uint32_t)(left>1 ? left-1 : 0);
}
int32_t dmc_grow_age_after(const Dmc *d){
    const int32_t v=dmc_grow_minutes(d);
    if(v<1)return -1;
    const uint32_t a=d->g.ram[layout(*d->ed).pet+grow_at(*d->ed).age]+grow_life(d,v)/1440;
    return a>0xffff ? 0xffff : (int32_t)a;
}
bool dmc_grow_now(Dmc *d){
    const int32_t v=dmc_grow_minutes(d);
    if(v<1)return false;
    const int32_t age=dmc_grow_age_after(d);
    const auto g=grow_at(*d->ed);
    auto *p=d->g.ram+layout(*d->ed).pet;
    p[g.life]=(uint16_t)(grow_life(d,v)%1440);
    p[g.age]=(uint16_t)age;
    p[g.timer]=1;
    return true;
}
// TamaNest 2026-12-30 (EZCARE / EZMISTAKE, Discord requests): where each cartridge keeps its care words, found on the Mac
// (hungry vs fed runs of the same pet, then the game's own medicine on a sick pet; every cartridge but Nightmare Soldiers,
// whose stored egg cannot hatch there - its code is Pendulum 0-5's). Offsets: mistakes from the pet block, the rest from the
// food meter. mist: care mistakes (+1 for every hunger / strength call that runs out; per growth stage). call: the two
// 10-minute call countdowns (0xffff = no call); filling the meters does not stop a running call, so EZCARE cancels them.
// sick: the 6-hour sickness countdown (0xffff = healthy); the medicine sets it to 0xffff and the state word (food-1) to 0,
// and on the V-type layout also food+3 to 0. The state word has other values when the pet is healthy (poop or evolution
// animations), so it is only touched while the sickness countdown runs.
struct CareAt { unsigned mist, call, sick; bool f3; };
static CareAt care_at(const Edition &e){
    if(e.pendulum) return {e.calls==4 ? 0xdu : 0xcu,8,0xc,false};
    if(e.calls==3) return {0xc,8,0xb,false};           // Xros Wars
    return {0xd,10,0xf,true};                           // Ver.1-5, Godzilla, Monster Hunter
}
static bool care_pet(const Dmc *d){
    const auto m=layout(*d->ed); const auto *r=d->g.ram;
    return d->good() && r[m.pet]==0x9876 && !r[m.pet+m.flag] && r[m.food]<=4 && r[m.power]<=4;
}
int32_t dmc_mistakes(const Dmc *d){
    if(!care_pet(d))return -1;
    return d->g.ram[layout(*d->ed).pet+care_at(*d->ed).mist];
}
bool dmc_set_mistakes(Dmc *d,unsigned v){
    if(!care_pet(d) || v>99)return false;
    d->g.ram[layout(*d->ed).pet+care_at(*d->ed).mist]=(uint16_t)v;
    return true;
}
int dmc_care(Dmc *d){
    if(!care_pet(d))return -1;
    const auto m=layout(*d->ed); const auto c=care_at(*d->ed); auto *r=d->g.ram;
    int done=0;
    if(r[m.food]<4 || r[m.power]<4) done|=1;
    r[m.food]=4; r[m.power]=4;
    r[m.food+c.call]=0xffff; r[m.food+c.call+1]=0xffff;
    if(r[m.food+c.sick]!=0xffff){
        r[m.food+c.sick]=0xffff; r[m.food-1]=0;
        if(c.f3) r[m.food+3]=0;
        done|=2;
    }
    return done;
}
// TamaNest 2026-12-30/31 (PINK POOP, Discord request): the two poop pictures (24 x 24, the two frames of its wobble).
// Every cartridge has the same two pictures except Monster Hunter (its own). They are recognised by their SHAPE: which pixels
// are see-through and how the colours rank by value (the English patches shift the browns slightly; the shape stays).
// Known places (found on the Mac: the sprite records drawn 8 times on a screen with 8 poops) are tried first; modded
// cartridges that moved them are searched once. The colours keep their brightness and become pink: nothing of the picture
// is stored here, only checksums and a few see-through pixel positions to search with.
namespace {
struct PoopAt { uint32_t prefix, off[2]; };
constexpr PoopAt poops[] = {
    {0xc0f1c9a2,{0x293acc,0x2b701c}}, {0xe05f1c5c,{0x293acc,0x2b791c}}, {0x868e0002,{0x2b6948,0x2d9598}},
    {0xe42b880b,{0x2a5b0c,0x2c875c}}, {0xc2b6a9ab,{0x2a5b0c,0x2c995c}}, {0x2e3ac192,{0x767fdc,0x78b9ac}},
    {0x7ec74954,{0x7a6e60,0x7cf4b0}}, {0x9cdb84c2,{0x4762c0,0x499c90}}, {0x2f8d8e2f,{0x728594,0x74a074}},
    {0x9d67ab38,{0x71ad64,0x73c844}}, {0x7eb0e6e3,{0x71ad64,0x73c844}}, {0xd6171aa0,{0x71ad64,0x73c844}},
    {0x0588b694,{0x71ad64,0x73c844}}, {0xd475afad,{0x71ad64,0x73c844}}, {0x004b3989,{0x775bfc,0x799adc}},
    {0x8b67f6fb,{0x76a9bc,0x78e89c}}, {0x271af257,{0x5d3aa0,0x5fe580}}, {0xc7fe23e5,{0x46c47c,0x49035c}},
    {0x279c4af9,{0x45c8c4,0x4807a4}},
    {DMC_FP_20TH,{0x293acc,0x2b701c}},   // (TamaNest 2027-01-02) the 20th keeps Ver.1's poop pictures (v1.28 and v1.30 EN checked)
};
// shape checksums: [set][frame], set 0 = the shared poop, 1 = Monster Hunter's
constexpr uint32_t SHAPE[2][2]={{0xde502760u,0xf0e423a7u},{0x27ac9f3du,0x8aee9945u}};
// pixels to test first when searching: (index << 1) | 1 for see-through, | 0 for drawn
constexpr uint16_t PROBE[2][2][16]={
    {{1,42,113,243,334,373,515,596,639,786,811,892,980,1068,1144,1151},
     {0,7,119,243,334,373,509,596,639,786,811,892,980,1068,1144,1151}},
    {{1,90,105,223,355,428,479,629,644,790,811,896,986,1068,1144,1151},
     {1,2,113,229,357,422,483,629,646,792,811,896,986,1068,1144,1151}}};
constexpr uint16_t KEY=0x07e0;
uint32_t shape_hash(const uint16_t *px){
    uint16_t cols[16]; int n=0;
    for(int i=0;i<576;i++){
        int j=0; while(j<n && cols[j]!=px[i]) j++;
        if(j==n){ if(n==16) return 0; cols[n++]=px[i]; }
    }
    std::sort(cols,cols+n);
    uint32_t h=2166136261u;
    for(int i=0;i<576;i++){ int j=0; while(cols[j]!=px[i]) j++; h=(h^uint32_t(j))*16777619u; }
    return h;
}
bool probe_ok(const uint8_t *p,const uint16_t *pr){
    for(int t=0;t<16;t++){ uint16_t c; std::memcpy(&c,p+(pr[t]>>1)*2,2); if((c==KEY)!=bool(pr[t]&1)) return false; }
    return true;
}
// copy n bytes of the cartridge image at off, from memory or from the file (streamed blocks); empty blocks read as 0
bool rom_copy(const Dmc *d,uint32_t off,uint8_t *dst,uint32_t n){
    while(n){
        const uint32_t b=off>>16, k=std::min<uint32_t>(n,0x10000u-(off&65535u));
        if(off+k>SparseRom::first) return false;
        if(d->rom.blocks[b]) std::memcpy(dst,d->rom.blocks[b]+(off&65535u),k);
        else if(d->rom.backed[b]){
            if(!d->rom.file || std::fseek(d->rom.file,long(off),SEEK_SET) || std::fread(dst,1,k,d->rom.file)!=k) return false;
            d->rom.drop_cache();
        } else std::memset(dst,0,k);
        off+=k; dst+=k; n-=k;
    }
    return true;
}
int which_frame(const uint16_t *px){
    const uint32_t h=shape_hash(px);
    for(int s=0;s<2;s++) for(int k=0;k<2;k++) if(h==SHAPE[s][k]) return s*2+k;
    return -1;
}
void poop_find(Dmc *d){
    d->poop_looked=true; d->poop_n=0;
    uint16_t px[576];
    for(const auto &p: poops) if(p.prefix==d->ed->prefix){
        bool ok=true;
        for(int k=0;k<2 && ok;k++) ok=rom_copy(d,p.off[k],reinterpret_cast<uint8_t*>(px),1152) && which_frame(px)>=0;
        if(ok){ d->poop_at[0]=p.off[0]; d->poop_at[1]=p.off[1]; d->poop_n=2; return; }
    }
    // not where this edition keeps them (a modded cartridge): search the whole image
    constexpr uint32_t CH=0x8000u;
    uint8_t *buf=static_cast<uint8_t*>(std::malloc(CH+1152));
    if(!buf) return;
    for(uint32_t base=0;base+1152<=SparseRom::first && d->poop_n<4;base+=CH){
        const uint32_t n=std::min<uint32_t>(CH+1152,SparseRom::first-base);
        bool empty=true;
        for(uint32_t b=base>>16;b<=(base+n-1)>>16;b++) if(d->rom.blocks[b] || d->rom.backed[b]) empty=false;
        if(empty) continue;
        if(!rom_copy(d,base,buf,n)) break;
#ifdef ESP_PLATFORM
        vTaskDelay(1);   // (TamaNest 2027-01-02: the search over a whole cartridge took the menu task for 5 s - task watchdog)
#endif
        for(uint32_t o=0;o+1152<=n && o<CH && d->poop_n<4;o+=2){
            const uint8_t *p=buf+o;
            for(int s=0;s<2;s++) for(int k=0;k<2;k++) if(probe_ok(p,PROBE[s][k])){
                std::memcpy(px,p,1152);
                if(shape_hash(px)==SHAPE[s][k]){ d->poop_at[d->poop_n++]=base+o; s=2; break; }
            }
        }
    }
    std::free(buf);
}
uint16_t pinkify(uint16_t c){
    if(c==KEY) return c;                               // the see-through key
    const int r=(c>>11)<<3, g=((c>>5)&63)<<2, b=(c&31)<<3, l=(r*299+g*587+b*114)/1000;
    // brightness -> pink: the shared poop's outline (~22) stays dark, its dark brown body (~35) becomes hot pink
    static const int P[6][4]={{0,60,10,40},{22,110,22,70},{35,232,90,156},{88,255,150,200},{212,255,226,240},{255,255,255,255}};
    int k=0; while(k<4 && l>P[k+1][0]) k++;
    const int t=P[k+1][0]-P[k][0] ? (l-P[k][0])*256/(P[k+1][0]-P[k][0]) : 0;
    auto mix=[&](int j){ int v=P[k][j]+(P[k+1][j]-P[k][j])*t/256; return v<0?0:v>255?255:v; };
    return uint16_t((mix(1)>>3)<<11 | (mix(2)>>2)<<5 | mix(3)>>3);
}
// (TamaNest 2026-12-31, Discord: rainbow poop) the colour by row: a rainbow from the top of the pile to its bottom, with the
// picture's own shading kept (dark outline darker, highlights towards white)
uint16_t rainbowify(uint16_t c,int y,int y0,int y1){
    if(c==KEY) return c;
    const int r=(c>>11)<<3, g=((c>>5)&63)<<2, b=(c&31)<<3, l=(r*299+g*587+b*114)/1000;
    static const int H[7][3]={{255,40,60},{255,140,0},{255,225,0},{60,215,60},{40,140,255},{150,70,255},{230,60,220}};
    const int span=y1>y0?y1-y0:1, pos=(y<y0?0:y>y1?span:y-y0)*6*256/span, k=pos>>8<6?pos>>8:5, t=pos&255;
    int T[3]; for(int j=0;j<3;j++) T[j]=H[k][j]+(H[k+1][j]-H[k][j])*t/256;
    // the same brightness steps as PINK: outline (~22) dark, the shared poop's dark body (~35) the full colour, light parts
    // towards white (value = percent of the colour, then percent of white mixed in)
    static const int P[6][3]={{0,15,0},{22,40,0},{35,100,0},{88,100,35},{212,100,85},{255,100,100}};
    int q=0; while(q<4 && l>P[q+1][0]) q++;
    const int u=P[q+1][0]-P[q][0] ? (l-P[q][0])*256/(P[q+1][0]-P[q][0]) : 0;
    const int pc=P[q][1]+(P[q+1][1]-P[q][1])*u/256, pw=P[q][2]+(P[q+1][2]-P[q][2])*u/256;
    int o[3];
    for(int j=0;j<3;j++){ int v=T[j]*pc/100; v=v+(255-v)*pw/100; o[j]=v<0?0:v>255?255:v; }
    return uint16_t((o[0]>>3)<<11 | (o[1]>>2)<<5 | o[2]>>3);
}
// put a picture's bytes in place: into the block in memory, or over the streamed sectors
void poop_put(Dmc *d,uint32_t off,const uint16_t *px){
    const uint8_t *src=reinterpret_cast<const uint8_t*>(px);
    uint32_t n=1152;
    while(n){
        const uint32_t b=off>>16, k=std::min<uint32_t>(n,0x10000u-(off&65535u));
        if(d->rom.blocks[b]) std::memcpy(const_cast<uint8_t*>(d->rom.blocks[b])+(off&65535u),src,k);
        else if(d->rom.backed[b] && d->rom.n_over<8) d->rom.over[d->rom.n_over++]={off,k,src};
        off+=k; src+=k; n-=k;
    }
}
}
int dmc_pink_poop(Dmc *d,int mode){
    const bool on=mode!=0;
    if(mode==d->poop_pink) return 1;
    if(!on){
        for(int k=0;k<d->poop_n;k++) poop_put(d,d->poop_at[k],d->poop_orig[k]);
        d->rom.n_over=0; d->rom.drop_cache();
        d->poop_pink=0;
        return 1;
    }
    if(!d->poop_looked) poop_find(d);
    if(!d->poop_n) return 0;
    if(d->poop_pink){                                  // (another colour already on: the originals back first)
        for(int k=0;k<d->poop_n;k++) poop_put(d,d->poop_at[k],d->poop_orig[k]);
        d->rom.drop_cache(); d->poop_pink=0;
    }
    d->rom.n_over=0;
    for(int k=0;k<d->poop_n;k++){
        if(!rom_copy(d,d->poop_at[k],reinterpret_cast<uint8_t*>(d->poop_orig[k]),1152)) return 0;
        // (the rows the pile uses, for the rainbow: the biggest connected part - the stink lines above it are apart)
        int y0=24,y1=-1;
        {
            uint8_t lab[576]={0}; int16_t st[576]; int best=0, bl=0;
            for(int i=0,id=1;i<576;i++){
                if(lab[i]||d->poop_orig[k][i]==KEY) continue;
                int n=0,sp=0; st[sp++]=(int16_t)i; lab[i]=(uint8_t)id;
                while(sp){ const int q=st[--sp]; n++; const int x=q%24, y=q/24;
                    const int nb[4]={x>0?q-1:-1, x<23?q+1:-1, y>0?q-24:-1, y<23?q+24:-1};
                    for(int j=0;j<4;j++) if(nb[j]>=0 && !lab[nb[j]] && d->poop_orig[k][nb[j]]!=KEY){ lab[nb[j]]=(uint8_t)id; st[sp++]=(int16_t)nb[j]; } }
                if(n>best){ best=n; bl=id; }
                if(++id>250) break;
            }
            for(int i=0;i<576;i++) if(bl && lab[i]==bl){ y0=std::min(y0,i/24); y1=std::max(y1,i/24); }
        }
        for(int i=0;i<576;i++) d->poop_new[k][i]=mode==2 ? rainbowify(d->poop_orig[k][i],i/24,y0,y1) : pinkify(d->poop_orig[k][i]);
    }
    for(int k=0;k<d->poop_n;k++) poop_put(d,d->poop_at[k],d->poop_new[k]);
    d->rom.drop_cache();
    d->poop_pink=mode;
    return 1;
}
int dmc_poop_where(const Dmc *d,uint32_t *at){ for(int k=0;k<d->poop_n;k++) at[k]=d->poop_at[k]; return d->poop_n; }
DmcMeters dmc_meters(const Dmc *d){
    const auto m=layout(*d->ed);
    auto r=d->g.ram;
    if(r[m.pet]!=0x9876 || r[m.pet+m.flag] || r[m.food]>4 || r[m.power]>4)return {};
    return {true,uint8_t(r[m.food]),uint8_t(r[m.power])};
}
DmcKeyMode dmc_key_mode(const Dmc *d){
    if(!dmc_screen_on(d))return DMC_KEYS_GAME;
    const auto m=layout(*d->ed);
    const auto r=d->g.ram, a=r+m.home;
    if(a[0]!=a[1])return DMC_KEYS_GAME;
    if(a[0]==4 && !a[2]){
        // Home remains state 4 while an icon is highlighted. After ABC the
        // cartridge itself owns the next BC, including across a key-up gap.
        if(!a[3] && !r[m.cursor] && !r[m.debug_pending])return DMC_KEYS_IDLE;
        return DMC_KEYS_DEBUG;
    }
    const bool age=a[0]==m.status && a[2]==(d->ed->calls==2 ? 1 : 0);
    return age ? DMC_KEYS_DEBUG : DMC_KEYS_GAME;
}
bool dmc_debug_screen(const Dmc *d){
    return dmc_key_mode(d)!=DMC_KEYS_GAME;
}
static uint8_t settings_key(Dmc *d,uint8_t keys,uint32_t us){
    // Every supported edition puts its C countdown 0x406 words before the
    // home state. Wait for the native key scanner to arm it (133 ticks at
    // 64 Hz), then leave the final tick and the transition to the game.
    // Never advance the clock or force a scene. Release C on leaving IDLE.
    const auto m=layout(*d->ed);
    auto &ticks=d->g.ram[m.home-0x406];
    if(dmc_key_mode(d)!=DMC_KEYS_IDLE){
        d->settings_us=0;
        return keys&7u;
    }
    if(keys==DMC_SETTINGS && !ticks)d->settings_us=180000;
    if(!d->settings_us)return keys&7u;
    if(ticks>1 && ticks<=133)ticks=1;
    d->settings_us=d->settings_us>us ? d->settings_us-us : 0;
    return 4;
}
static uint16_t *native_clock(Dmc *d){
    const uint16_t base=d->ed->pendulum?0xcc2:0xcad;
    return d->g.ram+(d->ed->calls?d->c.relocate_ram(base):base);
}
// Both BIOSes use a 2 Hz pulse. The native fast-clock flag moves
// independently of the clock on collaborations, including PenC Godzilla.
static bool native_rate(Dmc *d) {
    const auto &g=d->g;
    const auto &tick=g.m_timers[2];
    const auto *t=native_clock(d);
    const uint16_t fast=d->ed->pendulum?0xd21:0xd03;
    return !(g.m_interrupt_status&1) && tick.irq==0 && tick.period==48000000 &&
           tick.next>d->deadline && tick.next-d->deadline<=tick.period &&
           t[0]<60 && t[1]<60 && t[2]<24 && t[3]==1 && t[4]<=1 &&
           !g.ram[d->ed->calls?d->c.relocate_ram(fast):fast];
}
uint32_t dmc_next_minute_us(Dmc *d) {
    if(!d->g.asleep() || dmc_pc(d)!=(d->ed->pendulum?0x596du:0x5312u) ||
       !native_rate(d))return 0;
    const auto &tick=d->g.m_timers[2];
    const auto *t=native_clock(d);
    const uint64_t pulses=2u*(59u-t[0])+1u-t[4];
    return uint32_t((tick.next-d->deadline+pulses*tick.period)/96u);
}
bool dmc_clock_sample(Dmc *d,int64_t *local_us){
    if(!local_us || !native_rate(d) || dmc_pins(d).service ||
       dmc_motion_listening(d) || d->settings_us)return false;
    const auto m=layout(*d->ed);
    const auto *r=d->g.ram,*a=r+m.home;
    if(r[m.debug_pending])return false;
    if(dmc_screen_on(d)){
        if(r[m.pet]!=0x9876 || r[m.pet+m.flag])return false;
        // Page 2 is the read-only clock. Page 1 is its transition.
        if(a[0]!=4 || a[1]!=4 || a[2]!=a[3] || (a[2]!=0 && a[2]!=2))return false;
    }else if(!dmc_next_minute_us(d))return false;
    const auto *t=native_clock(d);
    const uint64_t left=d->g.m_timers[2].next-d->deadline;
    const int64_t sec=(t[2]*60u+t[1])*60u+t[0];
    *local_us=sec*1000000+t[4]*500000+(48000000-left)/96;
    return true;
}
bool dmc_sync_clock(Dmc *d,uint32_t seconds){
    int64_t ignored;
    if(seconds>=86400 || !dmc_clock_sample(d,&ignored))return false;
    // A sleeping ROM can still run its timer after a pet has died.
    // Measuring that timer is safe. Direct edits require an active pet.
    const auto m=layout(*d->ed);
    const auto *r=d->g.ram;
    if(r[m.pet]!=0x9876 || r[m.pet+m.flag])return false;
    auto t=native_clock(d);
    t[0]=seconds%60; t[1]=seconds/60%60; t[2]=seconds/3600;
    return true;
}
int32_t dmc_clock_seconds(const Dmc *d){   // TamaNest 2026-12-22: read the clock dmc_sync_clock writes
    const uint16_t base=d->ed->pendulum?0xcc2:0xcad;
    const auto t=d->g.ram+(d->ed->calls?d->c.relocate_ram(base):base);
    if(t[0]>59 || t[1]>59 || t[2]>23)return -1;
    return (int32_t)(t[2]*3600u+t[1]*60u+t[0]);
}
bool dmc_take_dirty(Dmc *d) { return dmc_take_rows(d)!=0; }
uint8_t dmc_take_rows(Dmc *d) {
    // RAM[07b9] is cleared by the cartridge after the requested bands.
    // A middle-only animation is a complete frame too. A cumulative
    // pixel count cannot distinguish one from half a full-screen draw.
    // Retain the short idle fallback for initial and direct LCD writes.
    if(d->g.ram[0x7b9] && d->g.now()-d->draw_at<768000) return false;
    auto &lcd=d->g.lcd;
    uint8_t rows=0;
    for(unsigned t=1;t<8;t++) if(lcd.m_dirty[t]) rows|=uint8_t(1u<<t);
    if(rows)remember_pet(d);
    if(rows || lcd.m_dirty[0])lcd.dirty_clear();
    return rows;
}
uint32_t dmc_note(const Dmc *d) {
    int hz=d->g.buzzer_hz();
    return (hz>=40 && hz<=12000) ? hz : 0;
}
uint32_t dmc_pc(const Dmc *d) {return d->c.pc();}
uint32_t dmc_pages(const Dmc *d) {return d->pages;}
// TamaNest 2026-12-22: read-only access to the cartridge blocks held in memory (status-bar icons)
const uint8_t *dmc_rom_block(const Dmc *d, unsigned i) {return d && i<128 ? d->rom.blocks[i] : nullptr;}

void Dmc::capture(Saved &s) const {
    s.magic=magic; s.version=version; s.length=save_size(); s.image=ed->image;
    s.deadline=deadline; s.now=g.now(); s.spi_next=g.m_spi_tx_next;
    for(int i=0;i<Gpce4::SRC_COUNT;i++) s.next[i]=g.m_timers[i].next;
    s.cpu=*c.m_core;
    g.save_state(s.regs);
    const auto &spi=g.m_spi;
    s.addr=spi.m_addr; s.state=spi.m_state; s.step=spi.m_state_step;
    s.latch=spi.m_latch; s.status=spi.m_statusreg; s.config=spi.m_configreg;
    std::memcpy(s.ram,g.ram,sizeof s.ram);
    std::memcpy(s.nv,rom.nv,sizeof s.nv);
    s.lcd=g.lcd; s.lcd.dirty_clear(); // UI invalidation flags are not guest state.
    s.checksum=s.digest();
    if(rom.extra){
        auto ext=static_cast<Saved20&>(s).extra;
        std::memcpy(ext,rom.extra,SparseRom::extra_size);
        s.checksum=hash(ext,SparseRom::extra_size,s.checksum);
    }
}
bool Dmc::restore(const Saved &s) {
    if(s.magic!=magic || s.version!=version || s.length!=save_size() || s.image!=ed->image) return false;
    auto ext=rom.extra ? static_cast<const Saved20&>(s).extra : nullptr;
    uint32_t digest=s.digest();
    if(rom.extra) digest=hash(ext,SparseRom::extra_size,digest);
    if(digest!=s.checksum || s.deadline>s.now ||
       s.now-s.deadline>96000000 || s.now>UINT64_MAX/2 ||
       s.state<0 || s.state>Gpce4SpiFlash::COMMAND_FF_CRMR || s.step<0 ||
       s.regs.tx_fifo_entries<0 || s.regs.tx_fifo_entries>8 ||
       s.regs.rx_fifo_entries<0 || s.regs.rx_fifo_entries>8 ||
       s.regs.spi2_tx_fill<0 || s.regs.spi2_tx_fill>12 ||
       (s.regs.spi_tx_armed && (s.spi_next<s.now || s.spi_next>s.now+96000000))) return false;
    for(auto t:s.next) if(t>s.now+96000000) return false;
    if(!g.restore_state(s.regs)) return false;
    c.cable={};
    if(color20()) g.m_port_in[1]=(g.m_port_in[1]&~3u)|8;
    g.m_now=s.now; deadline=s.deadline; g.m_spi_tx_next=s.spi_next;
    for(int i=0;i<Gpce4::SRC_COUNT;i++) g.m_timers[i].next=s.next[i];
    *c.m_core=s.cpu;
    c.m_win_base=0xffffffffu; c.m_win_ptr=nullptr;
    auto &spi=g.m_spi;
    spi.m_addr=s.addr; spi.m_state=s.state; spi.m_state_step=s.step;
    spi.m_latch=s.latch; spi.m_statusreg=s.status; spi.m_configreg=s.config;
    std::memcpy(g.ram,s.ram,sizeof s.ram);
    egg_tables();
    if(rom.extra) std::memcpy(rom.extra,ext,SparseRom::extra_size);
    std::memcpy(rom.nv,s.nv,sizeof s.nv);
    g.lcd=s.lcd; writes=g.lcd.m_px_writes; draw_at=g.now();
    g.lcd.dirty_all();
    return true;
}

bool dmc_online_checkpoint(Dmc *d,bool undo) {
    if (!d || !d->save) return false;
    if (undo) return d->restore(*d->save);
    if (!d->good() || !dmc_pins(d).ready) return false;
    d->capture(*d->save);
    return true;
}

static bool tmp_name(char (&tmp)[192],const char *path) {
    int n=std::snprintf(tmp,sizeof tmp,"%s.tmp",path);
    return n>0 && size_t(n)<sizeof tmp;
}
DmcResult dmc_resume(Dmc *d,const char *path) {
    // A completed, closed .tmp may be the only copy after a power cut
    // between FAT unlink and rename. Never overwrite a rejected state.
    char tmp[192];
    if(!tmp_name(tmp,path)) return DMC_IO;
    FILE *f=std::fopen(path,"rb");
    bool recovery=false;
    if(!f && errno==ENOENT) {
        f=std::fopen(tmp,"rb");
        recovery=true;
    }
    if(!f) return errno==ENOENT ? DMC_OK : DMC_IO;
    bool ok=exact(f,d->save,d->save_size());
    std::fclose(f);
    if(!ok || !d->restore(*d->save)) return DMC_BAD_SAVE;
    d->settings_us=0;
    d->pet_addr=0;
    remember_pet(d);
    if(recovery && std::rename(tmp,path)!=0) return DMC_IO;
    return DMC_OK;
}
DmcResult dmc_save(Dmc *d,const char *path) {
    if(!d->good()) return DMC_CORE;
    char tmp[192];
    if(!tmp_name(tmp,path)) return DMC_IO;
    d->capture(*d->save);
    FILE *f=std::fopen(tmp,"wb");
    if(!f) return DMC_IO;
    bool ok=dma_io(f,d->save,d->save_size(),true);
    if(std::fclose(f)!=0) ok=false;
    if(!ok) {std::remove(tmp);return DMC_IO;}
    // POSIX replaces atomically. FatFs returns EEXIST if the target exists.
    if(std::rename(tmp,path)==0) return DMC_OK;
    if(errno!=EEXIST || std::remove(path)!=0 || std::rename(tmp,path)!=0) return DMC_IO;
    return DMC_OK;
}

#include "dmc_bank.inc"
bool dmc_bank_supported(const Dmc *d){return d && d->bank_edition!=0;}   // (TamaNest 2026-12-29)

// The patcher's portable save is a pair of non-contiguous regions, not
// the CPU snapshot. Export only committed flash, never edit the source BIN.
bool dmc_export20(const Dmc *d,const char *path) {
    if(!d->color20() || !d->good() || d->g.m_spi_tx_armed || d->g.m_tx_fifo_entries) return false;
    bool valid=false;
    for(unsigned off:{0x1000u,0x2000u}){
        uint16_t record[45];
        std::memcpy(record,d->rom.nv+off,sizeof record);
        if(record[0]==0x9876 && bank_sum(record,44)==record[44]) valid=true;
    }
    if(!valid) return false;
    uint8_t header[16]="C20THSAVE1";
    uint32_t crc=~0u;
    for(unsigned i=0;i<0x14000;i++){
        crc^=i<SparseRom::extra_size ? d->rom.extra[i] : d->rom.nv[i-SparseRom::extra_size];
        for(int k=0;k<8;k++) crc=(crc>>1)^((crc&1) ? 0xedb88320u : 0u);
    }
    for(unsigned i=0;i<4;i++) header[12+i]=uint8_t(~crc>>(8*i));
    FILE *f=std::fopen(path,"wb");
    if(!f) return false;
    bool ok=std::fwrite(header,1,sizeof header,f)==sizeof header &&
            std::fwrite(d->rom.extra,1,SparseRom::extra_size,f)==SparseRom::extra_size &&
            std::fwrite(d->rom.nv,1,0x3000,f)==0x3000;
    if(std::fclose(f)!=0) ok=false;
    if(!ok) std::remove(path);
    return ok;
}

#ifdef DMC_TEST
extern "C" unsigned dmc_test_xros_frame(const Dmc *d) {
    auto p=d->g.ram+0x608+9*12;
    return d->g.ram[0x7b8]>9 && p[8]==1 && p[4]==48 && p[5]==48 ? p[0] : 0;
}
extern "C" unsigned dmc_test_clock(const Dmc *d) {
    const uint16_t base=d->ed->pendulum?0xcc2:0xcad;
    const uint16_t *t=d->g.ram+(d->ed->calls?d->c.relocate_ram(base):base);
    return (t[2]*60u+t[1])*60u+t[0];
}
#endif
