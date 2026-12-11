/* Local Friends metadata, two durable slots. UI task only. Never writes
 * a native save. The newest valid slot is not overwritten. */
#ifndef TN_FV8_DISK_H
#define TN_FV8_DISK_H
#include "friends_v8_journal.h"
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#define FS_PATH_CAP 160
/* Serialized UI-only filesystem helpers: keep nested disk transaction
 * workspaces off the ESP task stack. No layout or on-disk change. */
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define FV8_DISK_TMP static EXT_RAM_BSS_ATTR
#else
#define FV8_DISK_TMP static
#endif
typedef struct {fs_journal journal;int slot;} fs_disk;
static inline bool fs_disk_path(char out[FS_PATH_CAP],const char *dir,const fv8_id *id,int slot){
    if(!dir||!id||!fv8_identity_valid(id)||(slot!=0&&slot!=1))return false;
    char key[21];static const char hex[]="0123456789abcdef";
    const uint8_t *p=(const uint8_t *)id;
    for(unsigned i=0;i<10;i++){key[2*i]=hex[p[i]>>4];key[2*i+1]=hex[p[i]&15];}key[20]=0;
    int n=snprintf(out,FS_PATH_CAP,"%s/friends-v8-%s.%c",dir,key,'a'+slot);
    return n>0&&n<FS_PATH_CAP;
}
/* 0 absent, 1 valid, -1 corrupted or I/O error. */
static inline int fs_disk_read(const char *dir,const fv8_id *id,int slot,fs_journal *out){
    char p[FS_PATH_CAP];if(!fs_disk_path(p,dir,id,slot))return -1;
    FILE *f=fopen(p,"rb");if(!f)return errno==ENOENT?0:-1;
    FV8_DISK_TMP uint8_t b[FS_JOURNAL_SIZE];
    bool ok=fread(b,1,sizeof b,f)==sizeof b&&fgetc(f)==EOF&&!ferror(f);
    if(fclose(f)!=0)ok=false;
    return ok&&fs_journal_decode(out,b,sizeof b,id)?1:-1;
}
static inline bool fs_disk_same(const fs_journal *a,const fs_journal *b){
    FV8_DISK_TMP uint8_t x[FS_JOURNAL_SIZE],y[FS_JOURNAL_SIZE];
    return fs_journal_encode(x,a)&&fs_journal_encode(y,b)&&!memcmp(x,y,sizeof x);
}
static inline bool fs_disk_open(fs_disk *d,const char *dir,const fv8_id *id){
    if(!d||!id||!fv8_identity_valid(id))return false;
    FV8_DISK_TMP fs_journal a,b;
    memset(&a,0,sizeof a);memset(&b,0,sizeof b);
    int x=fs_disk_read(dir,id,0,&a),y=fs_disk_read(dir,id,1,&b);
    if(x!=1&&y!=1){
        if(x!=0||y!=0)return false;
        *d=(fs_disk){.journal={.meta={.profile=*id},.sequence=1},.slot=-1};
        return true;
    }
    if(x==1&&y==1&&a.sequence==b.sequence&&!fs_disk_same(&a,&b))return false;
    if(y==1&&(x!=1||b.sequence>a.sequence))*d=(fs_disk){b,1};
    else *d=(fs_disk){a,0};
    return true;
}
static inline bool fs_disk_commit(fs_disk *d,const char *dir,const fs_journal *next){
    if(!d||!next||!fv8_equal(&d->journal.meta.profile,&next->meta.profile))return false;
    if(d->journal.sequence==next->sequence)return fs_disk_same(&d->journal,next);
    if(d->journal.sequence==UINT32_MAX||next->sequence!=d->journal.sequence+1)return false;
    /* Reject stale handles: a previous commit may have succeeded even if
     * the final read-back failed. Reload before another write. */
    FV8_DISK_TMP fs_disk live;
    if(!fs_disk_open(&live,dir,&next->meta.profile)||live.slot!=d->slot||
       !fs_disk_same(&live.journal,&d->journal))return false;
    int slot=d->slot==0?1:0;char p[FS_PATH_CAP];FV8_DISK_TMP uint8_t bytes[FS_JOURNAL_SIZE];
    if(!fs_disk_path(p,dir,&next->meta.profile,slot)||!fs_journal_encode(bytes,next))return false;
    FILE *f=fopen(p,"wb");if(!f)return false;
    bool ok=fwrite(bytes,1,sizeof bytes,f)==sizeof bytes&&fflush(f)==0&&fsync(fileno(f))==0;
    if(fclose(f)!=0)ok=false;
    FV8_DISK_TMP fs_journal checked;
    if(!ok||fs_disk_read(dir,&next->meta.profile,slot,&checked)!=1||!fs_disk_same(next,&checked))return false;
    d->journal=checked;d->slot=slot;return true;
}
#endif
