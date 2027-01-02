// SPDX-License-Identifier: GPL-3.0-or-later
// Map the immutable SD image in 64 KiB blocks. Only high save sectors
// are guest-writable. Never program the ROM or the firmware's flash.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
struct SparseRom {
    static constexpr uint32_t total=0x800000u, first=total-0x4000;
    const uint8_t *blocks[128]{};
    uint8_t nv[total-first]{};
    mutable bool fault=false;
    // In small/fragmented PSRAM, keep decoded code pages pinned. A missing
    // non-empty art page is read into the same 64 KiB used for file loading.
    // No evictable pointer is ever handed to the instruction fetch window.
    FILE *file=nullptr;
    uint8_t *scratch=nullptr;
    bool backed[128]{};
    mutable uint16_t cache_tag[16]{};
    // TamaNest 2026-12-31 (PINK POOP): replacement bytes for parts of streamed blocks, laid over each sector as it is read
    struct Over { uint32_t off, len; const uint8_t *src; };
    Over over[8]{};
    uint8_t n_over=0;
    void drop_cache() const { for(auto &t: cache_tag) t=0; }
    // Color 20th adds eight backup sectors per copy, two album sectors
    // and the second partner. The last sector (7ff000) is not a save.
    static constexpr uint32_t extra_size=0x11000;
    uint8_t *extra=nullptr;
    uint8_t *extension(uint32_t off) const {
        if(off-0x7e3000u<0x8000u) return extra+(off-0x7e3000u);
        if(off-0x7f3000u<0x9000u) return extra+0x8000+(off-0x7f3000u);
        return nullptr;
    }
    const uint8_t *uncached(uint32_t off) const {
        if(!backed[off>>16] || fault) return nullptr;
        unsigned sector=off>>12, slot=sector%16;
        auto buf=scratch+4096*slot;
        if(cache_tag[slot]!=sector+1){
            if(!file || std::fseek(file,long(sector*4096),SEEK_SET) ||
               std::fread(buf,1,4096,file)!=4096){fault=true;return nullptr;}
            cache_tag[slot]=sector+1;
            const uint32_t s0=sector*4096u, s1=s0+4096u;
            for(unsigned k=0;k<n_over;k++){
                const uint32_t a=over[k].off>s0?over[k].off:s0, b=over[k].off+over[k].len<s1?over[k].off+over[k].len:s1;
                if(a<b) std::memcpy(buf+(a-s0),over[k].src+(a-over[k].off),b-a);
            }
        }
        return buf+(off&4095u);
    }
    uint32_t size() const { return total; }
    const uint8_t *ptr(uint32_t off) const {
        if (off>=total) return nullptr;
        if (off>=first) return nv+(off-first);
        if(extra && off>=0x7e3000u) if(auto p=extension(off)) return p;
        auto p=blocks[off>>16];
        return p ? p+(off&65535u) : uncached(off);
    }
    uint16_t read16(uint32_t off) const {
        const uint8_t *p=ptr(off&~1u);
        uint16_t x=0;
        if(p) std::memcpy(&x,p,2);
        return x;
    }
    uint8_t read8(uint32_t off) const {
        auto p=ptr(off);
        return p ? *p : 0;
    }
    const uint16_t *page_window(uint32_t off) const {
        if(off>=total || backed[off>>16]) return nullptr;
        return reinterpret_cast<const uint16_t*>(ptr(off&~4095u));
    }
    uint8_t *writable(uint32_t off) {
        if(off>=first && off<total-(extra ? 0x1000u : 0u)) return nv+(off-first);
        if(extra) if(auto p=extension(off)) return p;
        fault=true;
        return nullptr;
    }
    void program_byte(uint32_t off, uint8_t v){
        if(auto p=writable(off)) *p&=v;
    }
    void erase_sector(uint32_t off){
        if(auto p=writable(off&~4095u)) std::memset(p,255,4096);
    }
};
