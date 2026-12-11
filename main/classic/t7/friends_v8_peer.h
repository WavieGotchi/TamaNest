/* Friends V8 local peer state. Synthetic peers, NOT a second full ROM.
 * Inventory slots 0..59 = native global food ID, 60..119 = jewel ID.
 * No local guest mutation, no network, no automatic stock refill. */
#ifndef TN_FV8_PEER_H
#define TN_FV8_PEER_H
#include "friends_v8_journal.h"
#define FP_ITEMS 120u
#define FP_MESSAGES 5u
#define FP_MESSAGE_LEN 24u
typedef struct {
    fv8_id profile,peer;
    uint32_t seq,delivered;
    uint8_t stock[FP_ITEMS],messages[FP_MESSAGES][FP_MESSAGE_LEN];
    uint8_t message_count,married;
} fp_state;
typedef struct {uint8_t op,item,before;uint32_t expected_seq;} fp_exchange;
static inline unsigned fp_cap(unsigned item){return item<60?3:item<120?2:0;}
static inline bool fp_item(unsigned cat,unsigned native,unsigned *item){
    if(!item||native>=60||cat>2)return false;
    *item=native+(cat==2?60:0);return true;
}
static inline unsigned fp_addr(unsigned item){
    return item<30?0x340+item:item<60?0x360+item-30:item<120?0x3a0+item-60:0;
}
static inline bool fp_valid(const fp_state *s){
    if(!s||!s->seq||!fv8_identity_valid(&s->profile)||!fv8_identity_valid(&s->peer)||
       !memcmp(s->profile.id,s->peer.id,2)||s->message_count>FP_MESSAGES||s->married>1||
       s->delivered<s->message_count)return false;
    for(unsigned i=0;i<FP_ITEMS;i++)if(s->stock[i]>fp_cap(i))return false;
    return true;
}
static inline bool fp_init(fp_state *s,const fv8_id *profile,const fv8_id *peer){
    if(!s||!profile||!peer)return false;
    fp_state t={.profile=*profile,.peer=*peer,.seq=1};
    if(!fp_valid(&t))return false;
    /* Deterministic small starter stock by identity; not an official inventory.
     * Six foods and six jewels, selected without replacement within each pool.
     * No RNG reroll on load, and a transferred gift is never replenished. */
    uint32_t rng=fv8_crc((const uint8_t *)peer,sizeof *peer);
    for(unsigned group=0;group<3;group++){
        unsigned base=group==0?0:group==1?30:60,span=group<2?30:60,want=group<2?3:6;
        for(unsigned j=0;j<want;j++){
            unsigned k=fv8_random(&rng)%span;
            for(unsigned i=0;i<span;i++)if(!t.stock[base+(k+i)%span]){
                t.stock[base+(k+i)%span]=1;break;
            }
        }
    }
    *s=t;return true;
}
/* Native recipient inventory from the CPU owner snapshot (not WRAM writes). */
static inline bool fp_plan_receive(const fp_state *s,const uint8_t local[FP_ITEMS],
                                     uint32_t seed,fp_exchange *plan,uint8_t payload[2]){
    if(!fp_valid(s)||!local||!plan||!payload||s->seq==UINT32_MAX)return false;
    unsigned k=seed%FP_ITEMS;
    for(unsigned i=0;i<FP_ITEMS;i++){
        unsigned id=(k+i)%FP_ITEMS;
        if(s->stock[id]&&local[id]<fp_cap(id)){
            *plan=(fp_exchange){.op=2,.item=(uint8_t)id,.before=local[id],.expected_seq=s->seq};
            payload[0]=id>=60?2:0;payload[1]=(uint8_t)(id%60);return true;
        }
    }
    return false;
}
static inline bool fp_plan_give(const fp_state *s,const uint8_t local[FP_ITEMS],
                                 unsigned cat,unsigned native,fp_exchange *plan){
    unsigned item;
    if(!fp_valid(s)||!local||!plan||!fp_item(cat,native,&item)||s->seq==UINT32_MAX||
       !local[item]||local[item]>fp_cap(item)||s->stock[item]>=fp_cap(item))return false;
    *plan=(fp_exchange){.op=3,.item=(uint8_t)item,.before=local[item],.expected_seq=s->seq};
    return true;
}
/* Call only AFTER the native checkpoint is durable. The item delta must
 * actually be observed, not inferred from a displayed success or TX ack.
 * Sequence makes an already applied plan unusable on the same state. */
static inline bool fp_commit_exchange(fp_state *s,const fp_exchange *p,unsigned after){
    if(!fp_valid(s)||!p||p->expected_seq!=s->seq||s->seq==UINT32_MAX||p->item>=FP_ITEMS||
       after>fp_cap(p->item)||p->before>fp_cap(p->item))return false;
    if(p->op==2&&s->stock[p->item]&&after==(unsigned)p->before+1)s->stock[p->item]--;
    else if(p->op==3&&p->before&&after+1u==p->before&&s->stock[p->item]<fp_cap(p->item))s->stock[p->item]++;
    else return false;
    s->seq++;return true;
}
/* Send receipt comes from the ROM's completed opcode 10, never fake editor text. */
static inline bool fp_receive_message(fp_state *s,const uint8_t msg[24],uint32_t expected){
    if(!fp_valid(s)||!msg||s->seq!=expected||s->seq==UINT32_MAX||s->delivered==UINT32_MAX)return false;
    if(s->message_count==FP_MESSAGES)memmove(s->messages,s->messages+1,(FP_MESSAGES-1)*24);
    else s->message_count++;
    memcpy(s->messages[s->message_count-1],msg,24);s->delivered++;s->seq++;return true;
}
static inline bool fp_marriage_complete(fp_state *s,uint32_t expected,bool native_birth){
    if(!fp_valid(s)||!native_birth||s->married||s->seq!=expected||s->seq==UINT32_MAX)return false;
    s->married=1;s->seq++;return true;
}
/* Versioned canonical binary: no struct padding; exact identity and CRC.
 * Fixed-size per-peer state avoids allocating 20 large journals on the UI stack. */
#define FP_ENCODED (12u+20u+FP_ITEMS+FP_MESSAGES*FP_MESSAGE_LEN+4u)
static inline bool fp_encode(uint8_t out[FP_ENCODED],const fp_state *s){
    if(!out||!fp_valid(s))return false;
    memset(out,0,FP_ENCODED);memcpy(out,"FV8P",4);out[4]=1;out[5]=s->married;out[6]=s->message_count;
    fs_wr32(out+8,s->seq);memcpy(out+12,&s->profile,10);memcpy(out+22,&s->peer,10);
    memcpy(out+32,s->stock,FP_ITEMS);memcpy(out+32+FP_ITEMS,s->messages,(size_t)s->message_count*24);
    fs_wr32(out+FP_ENCODED-4,s->delivered);
    /* CRC follows outside this base encoding; see fp_pack. */
    return true;
}
#define FP_PACKED (FP_ENCODED+4u)
static inline bool fp_pack(uint8_t out[FP_PACKED],const fp_state *s){
    if(!fp_encode(out,s))return false;
    fs_wr32(out+FP_ENCODED,fv8_crc(out,FP_ENCODED));return true;
}
static inline bool fp_unpack(fp_state *s,const uint8_t *in,size_t n,const fv8_id *profile,const fv8_id *peer){
    if(!s||!in||!profile||!peer||n!=FP_PACKED||memcmp(in,"FV8P",4)||in[4]!=1||
       fs_rd32(in+FP_ENCODED)!=fv8_crc(in,FP_ENCODED))return false;
    fp_state t={0};t.married=in[5];t.message_count=in[6];t.seq=fs_rd32(in+8);
    memcpy(&t.profile,in+12,10);memcpy(&t.peer,in+22,10);memcpy(t.stock,in+32,FP_ITEMS);
    memcpy(t.messages,in+32+FP_ITEMS,FP_MESSAGES*24);t.delivered=fs_rd32(in+FP_ENCODED-4);
    uint8_t check[FP_PACKED];
    if(!fv8_equal(&t.profile,profile)||!fv8_equal(&t.peer,peer)||!fp_pack(check,&t)||memcmp(check,in,n))return false;
    *s=t;return true;
}
#endif
