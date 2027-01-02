#pragma once
/* M!X pet layout checked by the local six-image regression. Offsets for
 * seconds and sleep are distinct even across games with the same Param base.
 * Only known vector pages get write access. Never put emulator pointers in
 * a snapshot or search arbitrary RAM for something resembling a pet. */
typedef struct {
    uint32_t reset, vectors;
    uint16_t param, seconds, sleep;
} MixPet;
static const MixPet *mix_identify(const Emu *e)
{
    static const MixPet known[] = {
        {0x02119334,0x0de0e8f4,0x1760,0x1b9e,0x2dfc}, /* 20th */
        {0x0211c794,0x7531f711,0x1504,0x1946,0x2ba4}, /* Dream */
        {0x0211dc7c,0x114a6fc3,0x1504,0x1946,0x2ba4}, /* Dream, later firmware (2026-12-25: same RAM addresses) */
        {0x02131190,0x48ee0824,0x175c,0x1ba2,0x2e00}, /* Gift */
        {0x02112d94,0x30a899f1,0x1504,0x193e,0x2b9c}, /* Melody */
        {0x0211d2d8,0x8b2d6ed9,0x150c,0x195a,0x2bc0}, /* Sanrio */
        {0x02112d78,0xc271ee9a,0x1504,0x193e,0x2b9c}  /* Spacy */
    };
    if (!e || !tc_is_mix(e) || !e->rom_src[0]) return NULL;
    uint32_t rv;
    memcpy(&rv,e->rom_src[0],4);
    uint32_t sum=rs_fnv(e->rom_src[0],512);
    for (unsigned i=0;i<sizeof known/sizeof known[0];i++)
        if (known[i].reset==rv && known[i].vectors==sum) return known+i;
    return NULL;
}
static const MixPet *mix_pet;
static int mix_read_param(const Emu *e,const MixPet *m,unsigned off,unsigned n)
{
    if (!e || !m || !tc_is_mix(e) || off>0x44e || !n || n>4) return -1;
    const uint8_t *a=e->a0ram+m->param+off;
    uint32_t v=0;
    for (unsigned i=0;i<n;i++) v|=(uint32_t)a[i]<<(8*i);
    return (int)v;
}
static void mix_write_param(Emu *e,const MixPet *m,unsigned off,uint32_t v,unsigned n)
{
    if (!e || !m || !tc_is_mix(e)) return;
    if (!((off==0x1c && n==4) || (off==0x20 && n==4 && v<=99999) ||
          (off==0x36 && n==2 && v<100) ||   /* (TamaNest 2026-12-22: EZGROW's age in years, as the game sums it at midnight) */
          (off==0x14 && n==1 && v<100) ||   /* (TamaNest 2026-12-31: EZMISTAKE's care mistakes - it was refused here, so
                                             * EZMISTAKE always said it failed on the M!X) */
          (off==(unsigned)(m->seconds-m->param) && n==1 && v<60))) return;
    for (unsigned i=0;i<n;i++) e->a0ram[m->param+off+i]=(uint8_t)(v>>(8*i));
}
static bool mix_pet_valid(const Emu *e,const MixPet *m)
{
    if (!e || !m || !tc_is_mix(e)) return false;
    const uint8_t *p=e->a0ram+m->param;
    return p[0x52]>=1 && p[0x52]<=4 && !(p[0x16]&16) && p[5]<=6 &&
           p[0x11]<=100 && e->a0ram[m->seconds]<60;
}
/* The room sprite flag can stay clear after leaving a menu. The game
 * sets bit 5 here for menus, connections and blocking scenes. */
static bool mix_room(const Emu *e,const MixPet *m)
{
    return e && m && !(e->a0ram[m->seconds-3]&0x20);
}
static bool mix_at_home(const Emu *e,const MixPet *m)
{
    return mix_pet_valid(e,m) && e->lcd.disp_on && e->lcd.sleep_out &&
           !tc_mix_ir_enabled(e) && mix_room(e,m);
}
static bool mix_care(Emu *e,const MixPet *m)
{
    if (!mix_at_home(e,m)) return false;
    uint8_t *p=e->a0ram+m->param;
    const uint8_t cap=p[0x52]>=4?100:30;
    if (p[5]<6) { p[5]=6; p[6]=p[7]=0; }
    if (p[0x11]<cap) p[0x11]=cap;
    /* Acknowledge hunger and mood only. Keep illness and story flags. */
    p[0x0c]&=(uint8_t)~3u;
    return true;
}
