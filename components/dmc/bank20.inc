// SPDX-License-Identifier: GPL-3.0-or-later
// Color20TH EN 1.30. The 9876 record caches ONE of eight backups.
// Its old page can be stale. Never treat the paired partner as a backup.
namespace {
unsigned bank20_id(const Dmc *d,unsigned egg,unsigned species) {
    // Every native version field is zero-based (0=Ver.1, 14=Raguel).
    // In particular, JP1 can advance to the next egg during the picker.
    // Match the live album table, not the number of button presses.
    if(egg>=15 || species>=25)return DB_EMPTY;
    unsigned id=d->rom.read16(0x23600+64*egg+2*species);
    return id<DB_20_COUNT?id:unsigned(DB_EMPTY);
}
void bank20_observe(Dmc *d) {
    auto r=d->g.ram, p=r+0x822;
    if(r[0xc88]!=4 || r[0xc89]!=4 || p[0]!=0x9876)return;
    auto seen=[&](unsigned egg,const uint16_t *partner){
        if(partner[1]&1)return;
        unsigned id=bank20_id(d,egg,partner[0]);
        if(id<DB_20_COUNT)d->bank_seen[id/64]|=uint64_t(1)<<(id%64);
    };
    seen((p[1]>>4)&15,p+4);
    // On a C switch the ROM swaps the partners and their version nibbles.
    if(r[0xdcb])seen((r[0xdcc]>>4)&15,r+0xda4);
}
bool bank20_art(Dmc *d,unsigned id,DbArt *art) {
    if(!art || id>=DB_20_COUNT || !d->good())return false;
    unsigned v=d->rom.read16(0x60680+2*id), egg=v>>8, local=v&255;
    if(bank20_id(d,egg,local)!=id)return false;
    unsigned table=d->rom.read16(0x23e02+4*egg);
    unsigned sprite=d->rom.read16(0x20000+2*table+34*local);
    if(sprite>=1023)return false;
    for(unsigned f=0;f<2;f++){
        uint32_t address=bank_index(d,0x3a0000+4096*egg,sprite+f)+0x80000u;
        unsigned scale=address>>31 ? 3 : 1, side=DB_SIDE/scale;
        address&=0x7fffffffu;
        if((address&1) || address<0x40000 || address>0x7e3000-2*side*side)return false;
        unsigned solid=0;
        for(unsigned y=0;y<DB_SIDE;y++)for(unsigned x=0;x<DB_SIDE;x++){
            auto c=d->rom.read16(address+2*((y/scale)*side+x/scale));
            art->frame[f][y*DB_SIDE+x]=c;
            solid+=c!=0x07e0;
        }
        if(!solid || solid==DB_PIXELS)return false;
    }
    return d->good();
}
bool bank20_blank(const uint16_t *w) {
    if(w[0] && w[0]!=0xffff)return false;
    for(unsigned i=1;i<20;i++)if(w[i]!=w[0])return false;
    return true;
}
uint16_t bank20_sum(const uint16_t *w){return uint16_t(0x1357+bank_sum(w,19));}
bool bank20_album(Dmc *d,uint16_t *w) {
    if(std::memcmp(d->rom.extra+0x10000,d->rom.nv,40))return false;
    std::memcpy(w,d->rom.nv,40);
    if(bank20_blank(w)){
        std::memset(w,0,40);
        w[0]=0x20d1;
        return true;
    }
    return w[0]==0x20d1 && w[19]==bank20_sum(w);
}
bool bank20_cached(const uint16_t *p,unsigned slot){return ((p[1]>>12)&7)==slot;}
bool bank20_read(Dmc *d,const uint16_t *p,DbPet &pet) {
    uint16_t w[20];
    unsigned egg=(p[1]>>8)&15;
    if(bank20_cached(p,d->bank_slot)){
        std::memcpy(w,p+22,36);
    }else{
        auto page=d->rom.extra+4096*d->bank_slot;
        if(std::memcmp(page,page+0x8000,sizeof w))return false;
        std::memcpy(w,page,sizeof w);
        if(bank20_blank(w))return true;
        if((w[18]&0xfff0)!=0x5c00 || w[19]!=bank20_sum(w))return false;
        egg=w[18]&15;
    }
    if(w[0]==DB_EMPTY)return true;
    // Keep the native identity as well as the shared album number.
    std::memcpy(pet.words,w,36);
    pet.words[18]=egg;
    pet.words[19]=w[0];
    pet.words[0]=bank20_id(d,egg,w[0]);
    return dmc_bank_valid(&pet);
}
DbInfo bank20_info(Dmc *d) {
    DbInfo info{};
    info.slot=d->bank_slot;
    auto &pet=info.backup;
    pet.edition=DB_20TH;
    pet.count=20;
    pet.words[0]=DB_EMPTY;
    auto r=d->g.ram,p=r+0x822,h=r+0xc88;
    if(!d->good() || p[0]!=0x9876 || p[43]!=0xfedc || !d->rom.extra)return info;
    info.readable=bank20_read(d,p,pet);
    bank20_observe(d);
    std::memcpy(info.observed,d->bank_seen,sizeof info.observed);
    uint16_t w[45];
    info.has_album=bank20_album(d,w);
    if(info.has_album)for(unsigned i=0;i<10;i++)
        info.album[i/4]|=uint64_t(i==9?w[i+9]&7:w[i+9])<<(16*(i%4));
    bool home=h[0]==4 && h[1]==4 && !h[2] && !h[3] && !r[0xcdd];
    bool egg=h[0]==3 && h[1]==3 && !h[2] && (p[5]&1);
    if(!info.readable || !(home || egg) || r[0xd04] || d->settings_us ||
       d->g.m_spi_tx_armed || d->g.m_tx_fifo_entries || dmc_pins(d).service)return info;
    for(unsigned off:{0x1000u,0x2000u}){
        std::memcpy(w,d->rom.nv+off,sizeof w);
        if(w[0]!=0x9876 || w[43]!=0xfedc || w[44]!=bank_sum(w,44) ||
           ((w[1]^p[1])&0x7f00) || std::memcmp(w+22,p+22,36))return info;
    }
    info.ready=d->good() && info.has_album;
    return info;
}
const void *bank20_prepare(Dmc *d,const DbPet *incoming) {
    uint16_t w[20]={DB_EMPTY,1,0,5},album[20];
    w[16]=10;
    unsigned egg=0;
    if(incoming){
        auto t=incoming->words;
        egg=t[18];
        if(bank20_id(d,egg,t[19])!=t[0] || !bank20_album(d,album) || !d->good())return nullptr;
        std::memcpy(w,t,36);
        w[0]=t[19];
        album[9+t[0]/16]|=uint16_t(1u<<(t[0]%16));
        album[19]=bank20_sum(album);
    }
    auto &s=static_cast<Saved20&>(*d->save);
    d->capture(s);
    if(bank20_cached(s.ram+0x822,d->bank_slot)){
        auto change=[&](uint16_t *r){
            r[1]=(r[1]&0xf0ff)|(egg<<8);
            std::memcpy(r+22,w,36);
            r[44]=bank_sum(r,44);
        };
        change(s.ram+0x822);
        for(unsigned off:{0x1000u,0x2000u}){
            uint16_t mirror[45];
            std::memcpy(mirror,s.nv+off,sizeof mirror);
            change(mirror);
            std::memcpy(s.nv+off,mirror,sizeof mirror);
        }
    }else{
        w[18]=0x5c00|egg;
        w[19]=bank20_sum(w);
        auto page=s.extra+4096*d->bank_slot;
        std::memcpy(page,w,sizeof w);
        std::memcpy(page+0x8000,w,sizeof w);
    }
    if(incoming){
        std::memcpy(s.extra+0x10000,album,sizeof album);
        std::memcpy(s.nv,album,sizeof album);
    }
    s.checksum=hash(s.extra,sizeof s.extra,s.digest());
    return &s;
}
}
bool dmc_bank_select20(Dmc *d,unsigned slot){
    if(!d || !d->color20() || slot>=8)return false;
    d->bank_slot=uint8_t(slot);
    return true;
}
