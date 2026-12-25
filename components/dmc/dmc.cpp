// SPDX-License-Identifier: GPL-3.0-or-later
// TamaNest AMOLED 2.16, Digimon Color and Pendulum Color adapter. 2026-12-21
#include "dmc.h"
#include "gpce4.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>

namespace {
struct Edition {
    uint32_t prefix, image;
    const char *title;
    uint32_t wait, blit;
    uint16_t tick, calls;
    uint16_t debug_idle, debug_status; // cartridge word indices for the two ABC handlers
    bool pendulum=false;
    uint32_t clean=0; // alternate full-image hash with uninitialized save sectors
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
    {0x7eb0e6e3,0xc6e8da50,"2 DEEP SAVERS",    0x23037f,0,0x85e,0,0x6e16,0x9a0a,true,0x81cdba7c},
    {0xd6171aa0,0x3a05a8b6,"3 NIGHTMARE SOLDIERS",0x23037f,0,0x85e,0,0x6e19,0x9a0d,true,0x8c6f458a},
    {0x0588b694,0x9c4300c7,"4 WIND GUARDIANS", 0x23037f,0,0x85e,0,0x706f,0x9552,true},
    {0xd475afad,0x9bac563d,"5 METAL EMPIRE",   0x23037f,0,0x85e,0,0x7075,0x9558,true},
    {0x004b3989,0x7271b666,"6 SAIYU WARRIORS", 0x230384,0,0x85e,5,0x6c30,0x9c96,true},
    {0x8b67f6fb,0xb7801737,"7 TOHO BRAVES",    0x230384,0,0x85e,5,0x6bf8,0x9c4e,true},
    {0x271af257,0xc805e278,"PENC GODZILLA",    0x2303ab,0,0x8c6,4,0x7173,0x9687,true},
    {0xc7fe23e5,0x41e06d33,"8 CELESTIAL WALKER",0x230384,0,0x8bc,6,0x7813,0xab2a,true},
    {0x279c4af9,0x9e1d8ca0,"9 ASTRAL SENTINEL", 0x230384,0,0x8bc,6,0x7837,0xaae7,true},
};
constexpr uint32_t penc_bios_hash=0xec200594u;
constexpr uint32_t initial=2166136261u, bios_hash=0x49cacad7u;
constexpr size_t block_size=65536;
/* (TamaNest 2026-12-22) players' cartridge dumps keep their own saved pet in the last 16 KiB (SparseRom::first..total),
 * so their whole-file hash never matched a clean dump ("CHECK 8 MB FILE"). Hash of everything BEFORE that save area,
 * per edition, from the clean dumps; a file whose code and pictures match loads with its own save area. */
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
/* (TamaNest 2026-12-22) English patches: V3's patch also changes 8 bytes in the first block (0x8836, a table well away
 * from the ABC handlers), so its start fingerprint differs; tested on the Mac core like the other patched versions. */
/* The fan-made Ver.6 is built on Ver.1 and keeps its start, so TamaNest tells it apart by its block 0x1a
 * (main.c rom_identify) and passes DMC_FP_V6; it runs with Ver.1's addresses under its own name. */
struct Alias { uint32_t fp, edition; const char *title; };
constexpr Alias aliases[] = { {0x685e8449,0x868e0002,nullptr}, {DMC_FP_V6,0xc0f1c9a2,"DMC VER.6"} };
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
bool exact(FILE *f, void *dst, size_t size) {
    return std::fread(dst,1,size,f)==size && std::fgetc(f)==EOF && !std::ferror(f);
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
constexpr uint32_t magic=0x434d4454, version=1;
}

struct Dmc {
    Gpce4 g;
    unsp_20_device c;
    SparseRom rom;
    const Edition *ed;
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
    bool modified=false;   // TamaNest 2026-12-22: the file is a patched cartridge (not a clean or played dump)
    uint16_t pet_species;
    bool pet_flip;

    DmcResult load(const char *image, const char *mask, void *(*alloc)(size_t)) {
        bios=static_cast<uint8_t*>(alloc(block_size));
        if(!bios) return DMC_NOMEM;
        FILE *f=std::fopen(mask,"rb");
        if(!f) return DMC_BIOS;
        bool ok=exact(f,bios,block_size);
        std::fclose(f);
        if(!ok || hash(bios,block_size)!=(ed->pendulum ? penc_bios_hash : bios_hash)) return DMC_BIOS;
        save=static_cast<Saved*>(alloc(sizeof(Saved)));
        if(!save) return DMC_NOMEM;
        new(save) Saved{};
        rom.scratch=static_cast<uint8_t*>(alloc(block_size));
        if(!rom.scratch) return DMC_NOMEM;
        f=std::fopen(image,"rb");
        if(!f) return DMC_IO;
        auto buf=rom.scratch;
        bool streaming=false;
        uint32_t digest=initial, body=0;
        DmcResult r=DMC_OK;
        for(unsigned i=0;i<128;i++) {
            if(std::fread(buf,1,block_size,f)!=block_size) {r=DMC_IO; break;}
            uint8_t used=0;
            for(size_t j=0;j<block_size;++j) {
                if(i==127 && j==SparseRom::first-127u*block_size) body=digest;   // (TamaNest) hash so far = before the save area
                digest=(digest ^ buf[j])*16777619u;
                used|=buf[j];
            }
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
        const bool same_body=body && body==body_hash(ed->prefix);   // (TamaNest) a played cartridge: only its save area differs
        /* (TamaNest 2026-12-22) a translation patch rewrites text and pictures (V1-V6 English patches: blocks 0x08-0x2c), so
         * neither hash matches; the version is known from the start of the file, so it runs as a modified cartridge.
         * A short or longer file is still refused. */
        modified=digest!=ed->image && (!ed->clean || digest!=ed->clean) && !same_body;
        if(r==DMC_OK && (std::fgetc(f)!=EOF || std::ferror(f))) r=DMC_IMAGE;
        if(streaming) rom.file=f;
        else {std::fclose(f);release(rom.scratch);rom.scratch=nullptr;}
        if(r!=DMC_OK) return r;
        return DMC_OK;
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
        c.wait_pc=ed->wait; c.blit_pc=ed->blit; c.band_pc=ed->blit?ed->blit-0x26e:0;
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
DmcPins dmc_pins(const Dmc *d) {
    const auto &g=d->g;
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
static bool contact_valid(const uint16_t *words,uint8_t service) {
    unsigned first, magic;
    switch(service){
        case DMC_PORT_COLOR:  magic=0x4c43; first=0; break;
        case DMC_PORT_PEN:    magic=0x4470; first=0x10; break;
        case DMC_PORT_JOGRES: magic=0x4470; first=0x14; break;
        case DMC_PORT_XROS:   magic=0x5758; first=0x20; break;
        default: return false;
    }
    if(words[0]!=0x4744 || words[1]!=magic) return false;
    // Some pairs stop after 14/15, others require 16/17 as well.
    // Keep the native failure/cancel records available to the guest.
    if(unsigned(words[2])-first>=4 && words[2]!=0xf0 && words[2]!=0xf1) return false;
    unsigned sum=0;
    for(unsigned i=0;i<7;i++) sum+=words[i];
    return uint16_t(sum)==words[7];
}
bool dmc_contact_read(const Dmc *d,uint8_t service,uint8_t *bytes) {
    const auto *words=d->g.ram+contact_base(d)+20;
    if(!contact_valid(words,service)) return false;
    for(unsigned i=0;i<8;i++){
        bytes[2*i]=uint8_t(words[i]);
        bytes[2*i+1]=uint8_t(words[i]>>8);
    }
    return true;
}
bool dmc_contact_write(Dmc *d,uint8_t service,const uint8_t *bytes) {
    const auto pins=dmc_pins(d);
    if(!pins.ready || !service || pins.service!=service) return false;
    uint16_t words[8];
    for(unsigned i=0;i<8;i++) words[i]=bytes[2*i] | (uint16_t(bytes[2*i+1])<<8);
    if(!contact_valid(words,service)) return false;
    auto *rx=d->g.ram+contact_base(d);
    std::memcpy(rx+2,words,sizeof words);
    rx[0]=6; // receiver has completed a full record, not the battle result
    return true;
}
bool dmc_header(uint32_t v0,size_t size) {
    return size==SparseRom::total && (v0==0x0b08da88u || v0==0x2042da88u || v0==0xda889a90u);
}
bool dmc_modified(const Dmc *d) { return d && d->modified; }
const char *dmc_title(uint32_t fp) {
    for(const auto &a: aliases) if(a.fp==fp && a.title) return a.title;
    auto ed=lookup(fp);
    return ed ? ed->title : nullptr;
}
DmcResult dmc_open(Dmc **out,const char *image,const char *mask,uint32_t fp,
                   void *(*alloc)(size_t),void (*release)(void *)) {
    *out=nullptr;
    auto ed=lookup(fp);
    if(!ed) return DMC_IMAGE;
    auto mem=alloc(sizeof(Dmc));
    if(!mem) return DMC_NOMEM;
    auto d=new(mem) Dmc{};
    d->release=release; d->ed=ed;
    auto r=d->load(image,mask,alloc);
    if(r!=DMC_OK){dmc_close(d);return r;}
    d->boot(); *out=d;
    return DMC_OK;
}
void dmc_close(Dmc *d) {
    if(!d) return;
    auto release=d->release;
    for(auto p:d->rom.blocks) if(p) release(const_cast<uint8_t*>(p));
    if(d->rom.file) std::fclose(d->rom.file);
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
// Only the full-image-verified editions in editions[] reach this API.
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
void remember_pet(Dmc *d) {
    const auto m=layout(*d->ed);
    auto r=d->g.ram, p=r+0x608+9*12;
    if(r[m.home]!=4 || r[m.home+1]!=4 || r[m.home+2] || r[m.pet]!=0x9876 ||
       r[m.pet+m.flag] || r[0x7b8]<10 || r[0x7b8]>36 ||
       p[8]!=1 || p[4]!=48 || p[5]!=48 || p[11]>1 || p[0]>=0xfffe ||
       int16_t(p[3])<12 || p[3]>36)return;
    uint32_t addr=p[6]|(uint32_t(p[7])<<16);
    if(d->ed->blit){
        if(addr<0x200000u || addr>=0x400000u)return;
        addr-=0x200000u;
    }
    if(d->ed->calls!=3 && !d->c.penc_byte_sprites()){
        if(addr>=SparseRom::total/2)return;
        addr*=2;
    }
    if(addr<0x80000u || addr>SparseRom::first-48*48*2 || (addr&1))return;
    d->pet_addr=addr;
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
        const uint16_t c=d->rom.read16(d->pet_addr+2*(48*y+(d->pet_flip?47-x:x)));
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
    s.magic=magic; s.version=version; s.length=sizeof s; s.image=ed->image;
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
}
bool Dmc::restore(const Saved &s) {
    if(s.magic!=magic || s.version!=version || s.length!=sizeof s ||
       s.image!=ed->image || s.digest()!=s.checksum || s.deadline>s.now ||
       s.now-s.deadline>96000000 || s.now>UINT64_MAX/2 ||
       s.state<0 || s.state>Gpce4SpiFlash::COMMAND_FF_CRMR || s.step<0 ||
       s.regs.tx_fifo_entries<0 || s.regs.tx_fifo_entries>8 ||
       s.regs.rx_fifo_entries<0 || s.regs.rx_fifo_entries>8 ||
       s.regs.spi2_tx_fill<0 || s.regs.spi2_tx_fill>12 ||
       (s.regs.spi_tx_armed && (s.spi_next<s.now || s.spi_next>s.now+96000000))) return false;
    for(auto t:s.next) if(t>s.now+96000000) return false;
    if(!g.restore_state(s.regs)) return false;
    g.m_now=s.now; deadline=s.deadline; g.m_spi_tx_next=s.spi_next;
    for(int i=0;i<Gpce4::SRC_COUNT;i++) g.m_timers[i].next=s.next[i];
    *c.m_core=s.cpu;
    c.m_win_base=0xffffffffu; c.m_win_ptr=nullptr;
    auto &spi=g.m_spi;
    spi.m_addr=s.addr; spi.m_state=s.state; spi.m_state_step=s.step;
    spi.m_latch=s.latch; spi.m_statusreg=s.status; spi.m_configreg=s.config;
    std::memcpy(g.ram,s.ram,sizeof s.ram);
    egg_tables();
    std::memcpy(rom.nv,s.nv,sizeof s.nv);
    g.lcd=s.lcd; writes=g.lcd.m_px_writes; draw_at=g.now();
    g.lcd.dirty_all();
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
    bool ok=exact(f,d->save,sizeof(Saved));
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
    bool ok=std::fwrite(d->save,1,sizeof(Saved),f)==sizeof(Saved);
    if(std::fclose(f)!=0) ok=false;
    if(!ok) {std::remove(tmp);return DMC_IO;}
    // POSIX replaces atomically. FatFs returns EEXIST if the target exists.
    if(std::rename(tmp,path)==0) return DMC_OK;
    if(errno!=EEXIST || std::remove(path)!=0 || std::rename(tmp,path)!=0) return DMC_IO;
    return DMC_OK;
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
