/* Friends V8 R2 portable model. CPU-owner snapshots only.
 * No writes to WRAM, EEPROM, saves or radio; native ROM owns all commits.
 * Not an integrated firmware or peer protocol implementation. */
#ifndef TN_FV8_MODEL_H
#define TN_FV8_MODEL_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "friends_v8_native.h"
#include "friends_v8_assets.h"
#define FV8_MAX 20
#define FV8_EE_START 0x100
#define FV8_EE_STRIDE 16
#define FV8_META_SIZE (8+10+FV8_MAX*10+4)
typedef struct {uint8_t id[2],name[8];} fv8_id;
typedef struct {fv8_id identity;uint8_t character,interaction;} fv8_record;
typedef struct {fv8_record row[FV8_MAX];uint8_t count;} fv8_list;
typedef struct {fv8_id profile,virtual_id[FV8_MAX];uint8_t count;} fv8_meta;
typedef struct {fv8_id identity;uint8_t character,gender,stage;} fv8_candidate;
_Static_assert(sizeof(fv8_id)==10,"metadata encoding");
static inline bool fv8_equal(const fv8_id *a,const fv8_id *b){
    return a->id[0]==b->id[0]&&a->id[1]==b->id[1]&&!memcmp(a->name,b->name,8);
}
static inline bool fv8_name_valid(const uint8_t name[8]){
    bool has=false;
    for(unsigned i=0;i<8;i++){if(name[i]>26)return false;if(name[i]<26)has=true;}
    return has;
}
static inline bool fv8_identity_valid(const fv8_id *p){
    return p->id[0]<64&&p->id[1]<64&&(p->id[0]||p->id[1])&&
        !(p->id[0]==1&&p->id[1]==2)&&fv8_name_valid(p->name);
}
static inline int fv8_find(const fv8_list *l,const fv8_id *id){
    if(!l||l->count>FV8_MAX)return -1;
    for(unsigned i=0;i<l->count;i++)if(fv8_equal(&l->row[i].identity,id))return (int)i;
    return -1;
}
static inline int fv8_meta_find(const fv8_meta *m,const fv8_id *id){
    if(!m||m->count>FV8_MAX)return -1;
    for(unsigned i=0;i<m->count;i++)if(fv8_equal(&m->virtual_id[i],id))return (int)i;
    return -1;
}
/* Reject an incoherent snapshot rather than assume absent peers are deleted.
 * Invoke on CPU owner outside native EEPROM mutation. Reads 20 records in
 * native order and cross-checks ID pairs in the native RAM index. */
static inline bool fv8_snapshot_records(fv8_list *out,const uint8_t *ee,size_t es,
                                 const uint8_t *ram,size_t rs){
    if(!out||!ee||!ram||es<FV8_MAX*FV8_EE_STRIDE||rs<=0x5cc)return false;
    unsigned n=ram[0x5cc];if(n>FV8_MAX)return false;
    fv8_list tmp={0};
    for(unsigned i=0;i<FV8_MAX;i++){
        const uint8_t *p=ee+i*FV8_EE_STRIDE;
        bool empty=(p[0]&63)==0&&(p[1]&63)==0;
        if(i>=n){if(!empty)return false;continue;}
        if(empty)return false;
        fv8_record *r=&tmp.row[tmp.count];
        r->identity.id[0]=p[0]&63;r->identity.id[1]=p[1]&63;
        memcpy(r->identity.name,p+3,8);
        r->character=p[2];r->interaction=p[11];
        if(!fv8_identity_valid(&r->identity)||!r->character||r->character>0x26||r->interaction>20||
           (ram[0x590+3*i]&63)!=r->identity.id[0]||
           (ram[0x591+3*i]&63)!=r->identity.id[1]||fv8_find(&tmp,&r->identity)>=0)return false;
        tmp.count++;
    }
    *out=tmp;return true;
}
static inline bool fv8_snapshot(fv8_list *out,const uint8_t *ee,size_t es,const uint8_t *ram,size_t rs){
    if(!ee||es<FV8_EE_START)return false;
    return fv8_snapshot_records(out,ee+FV8_EE_START,es-FV8_EE_START,ram,rs);
}
static inline unsigned fv8_reconcile(fv8_meta *m,const fv8_list *l){
    if(!m||!l||m->count>FV8_MAX||l->count>FV8_MAX)return 0;
    unsigned old=m->count,n=0;
    for(unsigned i=0;i<old;i++)
        if(fv8_find(l,&m->virtual_id[i])>=0)m->virtual_id[n++]=m->virtual_id[i];
    memset(m->virtual_id+n,0,(FV8_MAX-n)*sizeof(fv8_id));m->count=(uint8_t)n;
    return old-n;
}
static inline unsigned fv8_known(const fv8_meta *m,const fv8_list *l,
                                  const fv8_id *recipient,uint8_t indices[FV8_MAX]){
    if(!m||!l||!indices||m->count>FV8_MAX||l->count>FV8_MAX)return 0;
    unsigned n=0;
    for(unsigned i=0;i<l->count;i++)
        if(fv8_meta_find(m,&l->row[i].identity)>=0&&
           (!recipient||fv8_equal(recipient,&l->row[i].identity)))indices[n++]=(uint8_t)i;
    return n;
}
static inline bool fv8_pair_in_use(const fv8_list *l,const fv8_id *id){
    for(unsigned i=0;i<l->count;i++)
        if(l->row[i].identity.id[0]==id->id[0]&&l->row[i].identity.id[1]==id->id[1])return true;
    return false;
}
static inline bool fv8_name_in_use(const fv8_list *l,const fv8_id *id){
    for(unsigned i=0;i<l->count;i++)if(!memcmp(l->row[i].identity.name,id->name,8))return true;
    return false;
}
static inline uint32_t fv8_random(uint32_t *s){
    /* seed supplied by hardware RNG, nonzero xorshift state */
    uint32_t x=*s?*s:0x6d2b79f5u;x^=x<<13;x^=x>>17;x^=x<<5;*s=x;return x;
}
/* The game's own sample names (20 x 8 letters, A..Z = 0..25, 26 = space) are read from the player's ROM
 * when Friends starts (bank 3 CPU 0x49C6, ROM file offset 0x209C6 in E9B7AB38; Rurounik found them).
 * TamaNest does not ship them; if the ROM bytes do not look like names, these plain names are used. */
static uint8_t fv8_bandai_names[20][8];
static inline void fv8_names_load(const uint8_t *rom,size_t size){
    static const char *const own[20]={"ALEX","BELLA","CODY","DAISY","ELI","FAYE","GUS","HOPE","IVY","JUNO",
        "KAI","LILY","MILO","NINA","OTIS","PIPER","QUINN","ROSE","SAM","TESS"};
    bool ok=rom&&size>=0x209C6+160;
    for(unsigned k=0;ok&&k<20;k++){if(!fv8_name_valid(rom+0x209C6+k*8))ok=false;}
    for(unsigned k=0;k<20;k++){
        if(ok)memcpy(fv8_bandai_names[k],rom+0x209C6+k*8,8);
        else{memset(fv8_bandai_names[k],26,8);for(unsigned i=0;i<8&&own[k][i];i++)fv8_bandai_names[k][i]=(uint8_t)(own[k][i]-'A');}
    }
}
static inline bool fv8_discover(fv8_candidate *out,const fv8_list *l,const fv8_id *local,
                                  const fv8_id *previous,uint32_t *seed){
    if(!out||!l||!local||!seed||!fv8_identity_valid(local)||l->count>=FV8_MAX)return false;
    /* Never duplicate a registered friend's name. Prefer names different
     * from the last scan and local player, when the finite pool permits. */
    uint8_t eligible[20];unsigned count=0,best=3;
    for(unsigned k=0;k<20;k++){
        fv8_id id={0};memcpy(id.name,fv8_bandai_names[k],8);
        if(fv8_name_in_use(l,&id))continue;
        unsigned rank=(!memcmp(local->name,id.name,8)?1u:0u)
                     +(previous&&!memcmp(previous->name,id.name,8)?2u:0u);
        if(rank<best){best=rank;count=0;}
        if(rank==best)eligible[count++]=(uint8_t)k;
    }
    if(!count)return false;
    for(unsigned i=0;i<256;i++){
        fv8_candidate c={0};unsigned pair=fv8_random(seed)&4095;
        c.identity.id[0]=pair>>6;c.identity.id[1]=pair&63;
        if(!pair||pair==66||
           !memcmp(c.identity.id,local->id,2)||fv8_pair_in_use(l,&c.identity)||
           (previous&&!memcmp(previous->id,c.identity.id,2)))continue;
        memcpy(c.identity.name,fv8_bandai_names[eligible[fv8_random(seed)%count]],8);
        c.character=(uint8_t)(1+fv8_random(seed)%36);
        c.gender=fv8_characters[c.character].gender;
        c.stage=fv8_characters[c.character].stage;
        if(!fv8_identity_valid(&c.identity)||!c.stage)continue;
        *out=c;return true;
    }
    return false;
}
/* Called after a confirmed native success and a coherent fresh snapshot.
 * The candidate must not exist in the pre-session native list; never
 * mark an unrelated real peer as virtual. */
static inline bool fv8_register(fv8_meta *m,const fv8_list *before,const fv8_list *after,
                                  const fv8_candidate *candidate,bool native_success){
    if(!m||!before||!after||!candidate||!native_success||
       m->count>=FV8_MAX||before->count>=FV8_MAX||after->count!=before->count+1||after->count>FV8_MAX||
       !fv8_identity_valid(&candidate->identity)||fv8_find(before,&candidate->identity)>=0||
       fv8_pair_in_use(before,&candidate->identity)||fv8_find(after,&candidate->identity)<0||
       fv8_meta_find(m,&candidate->identity)>=0)return false;
    m->virtual_id[m->count++]=candidate->identity;return true;
}
static inline uint32_t fv8_crc(const uint8_t *p,size_t n){
    uint32_t c=0xffffffffu;
    while(n--){c^=*p++;for(unsigned i=0;i<8;i++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}
    return ~c;
}
static inline bool fv8_encode(uint8_t out[FV8_META_SIZE],const fv8_meta *m){
    if(!out||!m||m->count>FV8_MAX||!fv8_identity_valid(&m->profile))return false;
    for(unsigned i=0;i<m->count;i++){
        if(!fv8_identity_valid(&m->virtual_id[i])||fv8_equal(&m->virtual_id[i],&m->profile))return false;
        for(unsigned j=0;j<i;j++)if(fv8_equal(&m->virtual_id[i],&m->virtual_id[j]))return false;
    }
    memset(out,0,FV8_META_SIZE);memcpy(out,"FV8M",4);out[4]=1;out[5]=m->count;
    memcpy(out+8,&m->profile,10);memcpy(out+18,m->virtual_id,(size_t)m->count*10);
    uint32_t c=fv8_crc(out,FV8_META_SIZE-4);
    for(unsigned i=0;i<4;i++)out[FV8_META_SIZE-4+i]=(uint8_t)(c>>(8*i));
    return true;
}
static inline bool fv8_decode(fv8_meta *m,const uint8_t *in,size_t n,const fv8_id *local){
    if(!m||!in||!local||n!=FV8_META_SIZE||memcmp(in,"FV8M",4)||in[4]!=1||in[5]>FV8_MAX)return false;
    uint32_t c=0;for(unsigned i=0;i<4;i++)c|=(uint32_t)in[n-4+i]<<(8*i);
    if(c!=fv8_crc(in,n-4))return false;
    fv8_meta tmp={0};tmp.count=in[5];memcpy(&tmp.profile,in+8,10);
    if(!fv8_equal(&tmp.profile,local))return false;
    memcpy(tmp.virtual_id,in+18,(size_t)tmp.count*10);
    uint8_t canon[FV8_META_SIZE];
    if(!fv8_encode(canon,&tmp)||memcmp(canon,in,n))return false;
    *m=tmp;return true;
}
/* Pure UI decision model; native entry/abort and radio must be wired separately. */
typedef enum {FV8_BFF,FV8_EXCHANGE,FV8_VISIT,FV8_TEXT,FV8_SPECIAL} fv8_intent;
typedef enum {FV8_NEW,FV8_KNOWN,FV8_BLE,FV8_KIOSK,FV8_CANCEL} fv8_choice;
static inline unsigned fv8_choices(fv8_intent intent,fv8_choice out[4]){
    if(!out)return 0;
    switch(intent){
    case FV8_BFF:case FV8_EXCHANGE:case FV8_VISIT:
        out[0]=FV8_NEW;out[1]=FV8_KNOWN;out[2]=FV8_BLE;out[3]=FV8_CANCEL;return 4;
    case FV8_TEXT:out[0]=FV8_KNOWN;out[1]=FV8_BLE;out[2]=FV8_CANCEL;return 3;
    case FV8_SPECIAL:out[0]=FV8_KIOSK;out[1]=FV8_CANCEL;return 2;
    default:return 0;
    }
}
static inline const char *fv8_title(fv8_intent intent){
    switch(intent){case FV8_BFF:return "BFF BUMP";case FV8_EXCHANGE:return "EXCHANGE";
    case FV8_VISIT:return "VISIT BUMP";case FV8_TEXT:return "TEXT";case FV8_SPECIAL:return "SPECIAL";default:return "";}
}
static inline const char *fv8_label(fv8_choice choice){
    switch(choice){case FV8_NEW:return "SCAN NEW FRIEND";case FV8_KNOWN:return "CONNECT TO FRIEND";
    case FV8_BLE:return "BLUETOOTH BUMP";case FV8_KIOSK:return "VIRTUAL KIOSK";case FV8_CANCEL:return "CANCEL";default:return "";}
}
#endif
