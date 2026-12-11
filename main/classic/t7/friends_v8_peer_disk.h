/* Friends V8 virtual peer A/B state and one pending native checkpoint.
 * UI task only. Stage the proposed peer state BEFORE the guest save;
 * resolve it only against the exact persisted native sequence + CRC.
 * No backup, formatting, guest save mutation, or autonomous transactions. */
#ifndef TN_FV8_PEER_DISK_H
#define TN_FV8_PEER_DISK_H
#include "friends_v8_peer.h"
#include "friends_v8_disk.h"
#define FP_TX_BYTES (12u+FP_PACKED+4u)
typedef struct {fp_state state;int slot;} fp_disk;
static inline void fp_hex(char out[21],const fv8_id *id){
    const uint8_t *p=(const uint8_t *)id;static const char h[]="0123456789abcdef";
    for(unsigned i=0;i<10;i++){out[i*2]=h[p[i]>>4];out[i*2+1]=h[p[i]&15];}
    out[20]=0;
}
static inline bool fp_path(char out[FS_PATH_CAP],const char *dir,const fv8_id *profile,const fv8_id *peer,int slot){
    if(!out||!dir||!fv8_identity_valid(profile))return false;
    char a[21],b[21];fp_hex(a,profile);int n;
    if(!peer)n=snprintf(out,FS_PATH_CAP,"%s/fv8-peer-%s.pending",dir,a);
    else{
        if(!fv8_identity_valid(peer)||(slot!=0&&slot!=1))return false;
        fp_hex(b,peer);n=snprintf(out,FS_PATH_CAP,"%s/fv8-peer-%s-%s.%c",dir,a,b,'a'+slot);
    }
    return n>0&&n<FS_PATH_CAP;
}
static inline int fp_read_bytes(const char *path,uint8_t *b,size_t n){
    FILE *f=fopen(path,"rb");if(!f)return errno==ENOENT?0:-1;
    bool ok=fread(b,1,n,f)==n&&fgetc(f)==EOF&&!ferror(f);
    if(fclose(f))ok=false;
    return ok?1:-1;
}
static inline bool fp_write_bytes(const char *path,const uint8_t *b,size_t n){
    /* Maximum is a small per-peer transaction, not a full roster. */
    if(n>FP_TX_BYTES)return false;
    FILE *f=fopen(path,"wb");if(!f)return false;
    bool ok=fwrite(b,1,n,f)==n&&fflush(f)==0&&fsync(fileno(f))==0;
    if(fclose(f))ok=false;
    FV8_DISK_TMP uint8_t verify[FP_TX_BYTES];
    return ok&&fp_read_bytes(path,verify,n)==1&&!memcmp(b,verify,n);
}
static inline bool fp_same(const fp_state *a,const fp_state *b){
    FV8_DISK_TMP uint8_t x[FP_PACKED],y[FP_PACKED];return fp_pack(x,a)&&fp_pack(y,b)&&!memcmp(x,y,sizeof x);
}
static inline int fp_disk_read(const char *dir,const fv8_id *profile,const fv8_id *peer,int slot,fp_state *out){
    char path[FS_PATH_CAP];FV8_DISK_TMP uint8_t b[FP_PACKED];
    if(!fp_path(path,dir,profile,peer,slot))return -1;
    int r=fp_read_bytes(path,b,sizeof b);
    return r==1?(fp_unpack(out,b,sizeof b,profile,peer)?1:-1):r;
}
static inline bool fp_disk_open(fp_disk *d,const char *dir,const fv8_id *profile,const fv8_id *peer){
    if(!d||!profile||!peer)return false;
    FV8_DISK_TMP fp_state a,b;int x=fp_disk_read(dir,profile,peer,0,&a),y=fp_disk_read(dir,profile,peer,1,&b);
    if(x!=1&&y!=1){
        if(x||y||!fp_init(&d->state,profile,peer))return false;
        d->slot=-1;return true;
    }
    if(x==1&&y==1&&a.seq==b.seq&&!fp_same(&a,&b))return false;
    if(y==1&&(x!=1||b.seq>a.seq))*d=(fp_disk){b,1};
    else *d=(fp_disk){a,0};
    return true;
}
static inline bool fp_disk_commit(const char *dir,const fp_state *next){
    FV8_DISK_TMP fp_disk live;
    if(!fp_valid(next)||!fp_disk_open(&live,dir,&next->profile,&next->peer))return false;
    if(live.state.seq==next->seq)return fp_same(&live.state,next);
    if(live.state.seq==UINT32_MAX||next->seq!=live.state.seq+1)return false;
    char path[FS_PATH_CAP];FV8_DISK_TMP uint8_t b[FP_PACKED];int slot=live.slot==0?1:0;
    return fp_path(path,dir,&next->profile,&next->peer,slot)&&fp_pack(b,next)&&fp_write_bytes(path,b,sizeof b);
}
/* Exactly one pending transaction per native profile. Guest seq is the
 * impending save's sequence; crc is CRC32 of its complete native payload.
 * This file is fully verified before cx_write is allowed to begin. */
static inline bool fp_stage(const char *dir,const fp_state *next,uint32_t native_seq,uint32_t native_crc){
    char path[FS_PATH_CAP];FV8_DISK_TMP uint8_t b[FP_TX_BYTES],previous[FP_TX_BYTES];
    memset(b,0,sizeof b);
    FV8_DISK_TMP fp_disk live;
    if(!native_seq||!fp_valid(next)||!fp_disk_open(&live,dir,&next->profile,&next->peer)||
       live.state.seq==UINT32_MAX||next->seq!=live.state.seq+1||
       !fp_path(path,dir,&next->profile,NULL,0)||fp_read_bytes(path,previous,sizeof previous)!=0)return false;
    memcpy(b,"FVP1",4);fs_wr32(b+4,native_seq);fs_wr32(b+8,native_crc);
    if(!fp_pack(b+12,next))return false;
    fs_wr32(b+FP_TX_BYTES-4,fv8_crc(b,FP_TX_BYTES-4));
    char tmp[FS_PATH_CAP];int n=snprintf(tmp,sizeof tmp,"%s.tmp",path);
    if(n<=0||n>=FS_PATH_CAP||!fp_write_bytes(tmp,b,sizeof b))return false;
    if(rename(tmp,path)!=0)return false;
    return fp_read_bytes(path,previous,sizeof previous)==1&&!memcmp(b,previous,sizeof b);
}
/* Run at boot BEFORE any new native checkpoint, and immediately after a
 * verified native save.  Never infer success from animation or reboot.
 * If the exact checkpoint is absent, roll back the proposal. If sequence
 * has advanced with a different payload, refuse rather than replay. */
static inline bool fp_recover(const char *dir,const fv8_id *profile,uint32_t native_seq,uint32_t native_crc){
    char path[FS_PATH_CAP];FV8_DISK_TMP uint8_t b[FP_TX_BYTES];
    if(!fp_path(path,dir,profile,NULL,0))return false;
    int rr=fp_read_bytes(path,b,sizeof b);if(!rr)return true;if(rr!=1)return false;
    if(memcmp(b,"FVP1",4)||!fs_rd32(b+4)||
       fs_rd32(b+FP_TX_BYTES-4)!=fv8_crc(b,FP_TX_BYTES-4))return false;
    fv8_id peer;memcpy(&peer,b+12+22,10);FV8_DISK_TMP fp_state proposed;
    if(!fp_unpack(&proposed,b+12,FP_PACKED,profile,&peer))return false;
    uint32_t target=fs_rd32(b+4);
    if(native_seq==target){
        if(native_crc!=fs_rd32(b+8)||!fp_disk_commit(dir,&proposed))return false;
    }else if(native_seq>target)return false;
    return unlink(path)==0;
}
#endif
