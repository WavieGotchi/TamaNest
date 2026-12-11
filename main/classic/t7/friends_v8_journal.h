/* Local Friends metadata journal; not a ROM/save editor.
 * Persist a pending virtual candidate before starting RF. Only reconcile it
 * against a valid, committed native roster. External UI handles A/B file I/O. */
#ifndef TN_FRIENDS_V8_JOURNAL_H
#define TN_FRIENDS_V8_JOURNAL_H
#include "friends_v8_model.h"
#define FS_JOURNAL_SIZE (12+FV8_META_SIZE+10+4)
typedef struct {fv8_meta meta;fv8_id pending;uint32_t sequence;bool has_pending;} fs_journal;
static inline uint32_t fs_rd32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static inline void fs_wr32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static inline bool fs_journal_encode(uint8_t out[FS_JOURNAL_SIZE],const fs_journal *j){
    if(!out||!j||!j->sequence||(j->has_pending&&(!fv8_identity_valid(&j->pending)||
       fv8_meta_find(&j->meta,&j->pending)>=0||j->meta.count>=20||
       !memcmp(j->pending.id,j->meta.profile.id,2))))return false;
    memset(out,0,FS_JOURNAL_SIZE);memcpy(out,"FV8J",4);out[4]=1;out[5]=j->has_pending;
    fs_wr32(out+8,j->sequence);if(!fv8_encode(out+12,&j->meta))return false;
    if(j->has_pending)memcpy(out+12+FV8_META_SIZE,&j->pending,10);
    fs_wr32(out+FS_JOURNAL_SIZE-4,fv8_crc(out,FS_JOURNAL_SIZE-4));return true;
}
static inline bool fs_journal_decode(fs_journal *j,const uint8_t *in,size_t n,const fv8_id *profile){
    if(!j||!in||!profile||n!=FS_JOURNAL_SIZE||memcmp(in,"FV8J",4)||in[4]!=1||in[5]>1||
       fs_rd32(in+n-4)!=fv8_crc(in,n-4))return false;
    fs_journal t={0};t.sequence=fs_rd32(in+8);t.has_pending=in[5]!=0;
    if(!fv8_decode(&t.meta,in+12,FV8_META_SIZE,profile))return false;
    memcpy(&t.pending,in+12+FV8_META_SIZE,10);
    uint8_t canon[FS_JOURNAL_SIZE];if(!fs_journal_encode(canon,&t)||memcmp(canon,in,n))return false;
    *j=t;return true;
}
static inline bool fs_journal_prepare(fs_journal *out,const fs_journal *j,const fv8_list *native,const fv8_candidate *c){
    if(!out||!j||!native||!c||!j->sequence||j->sequence==UINT32_MAX||j->has_pending||
       native->count>=20||j->meta.count>=20||!fv8_identity_valid(&c->identity)||
       fv8_pair_in_use(native,&c->identity)||fv8_name_in_use(native,&c->identity)||
       fv8_meta_find(&j->meta,&c->identity)>=0||
       !memcmp(j->meta.profile.id,c->identity.id,2))return false;
    *out=*j;out->sequence++;out->pending=c->identity;out->has_pending=true;return true;
}
/* The native save must have been durably written before calling this to
 * finalize a live session. At reboot, pass the restored native roster.
 * Candidate is never recorded if the original ROM did not add its identity. */
static inline bool fs_journal_reconcile(fs_journal *out,const fs_journal *j,const fv8_list *native){
    if(!out||!j||!native||native->count>20||j->sequence==UINT32_MAX)return false;
    fs_journal t=*j;bool changed=fv8_reconcile(&t.meta,native)>0;
    if(t.has_pending){
        if(fv8_find(native,&t.pending)>=0&&fv8_meta_find(&t.meta,&t.pending)<0){
            if(t.meta.count>=20)return false;
            t.meta.virtual_id[t.meta.count++]=t.pending;
        }
        t.has_pending=false;memset(&t.pending,0,sizeof t.pending);changed=true;
    }
    if(!changed){*out=t;return true;}
    t.sequence++;*out=t;return true;
}
#endif
