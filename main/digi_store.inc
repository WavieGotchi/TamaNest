/* SPDX-License-Identifier: GPL-3.0-or-later
 * Digimon Bank storage. All calls are made by the UI with the guest paused.
 * The book never contains a complete save. A short-lived write-ahead journal
 * holds both post-images until FAT has installed and verified them.
 */
#include "dmc_bank.h"
#ifndef DB_ROOT
#define DB_ROOT "/sdcard/saves/"
#endif
#define DB_DIR DB_ROOT "digibank"
#define DB_BOOK DB_DIR "/bank.dat"
#define DB_TEMP DB_DIR "/move.new"
#define DB_MOVE DB_DIR "/move.txn"
#define DB_TAG_V1 0x314b4244u
#define DB_TAG_V2 0x324b4244u
#define DB_TAG 0x334b4244u
enum { DB_USERS=4, DB_SLOTS=120 };
typedef struct {
    uint64_t dex[DB_EDITIONS+2];
    DbPet slots[DB_SLOTS];
} DbUser;
typedef struct {
    uint32_t check, magic, player, revision;
    DbUser users[DB_USERS];
} DbBook;
typedef struct {
    uint32_t check, size;
    char save[160];
} DbHeader;
typedef struct {
    DbHeader head;
    DbBook book;
} DbJournal;
/* DBK1 (R04-R06) has 18 Dex masks and 120 slots per player. DBK2 appends
 * two masks. DBK3 adds three masks for the 147 Color20TH entries. Slot bytes, edition IDs and art paths are stable. */
enum { DB_OLD_DEX=18, DB_OLD_USER=5904, DB_OLD_BOOK=23632, DB_V2_BOOK=23696 };
_Static_assert(sizeof(DbPet)==48 && DB_OLD_USER==DB_OLD_DEX*8+DB_SLOTS*sizeof(DbPet) &&
               DB_OLD_BOOK==16+DB_USERS*DB_OLD_USER,"Bank legacy layout");
_Static_assert(sizeof(DbHeader)==168 && sizeof(DbBook)==23792 &&
               sizeof(DbJournal)==sizeof(DbHeader)+sizeof(DbBook),"Bank disk layout");
typedef struct {
    uint32_t check;
    DbArt art;
} DbPortrait;
typedef enum { DB_OK, DB_IO, DB_PENDING, DB_REFUSED } DbResult;
typedef enum { DB_PUT, DB_TAKE, DB_DELETE, DB_SWAP } DbAction;

static uint32_t db_continue(uint32_t h,const void *data,size_t size)
{
    const uint8_t *p=data;
    for(size_t i=0;i<size;i++)h=(h^p[i])*16777619u;
    return h;
}
static uint32_t db_hash(const void *data,size_t size)
{
    return db_continue(2166136261u,data,size);
}
static uint32_t db_checksum(const void *data,size_t size)
{
    return db_hash((const uint8_t *)data+4,size-4);
}
static void *db_alloc(size_t size)
{
    return heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
}
static bool db_path_ok(const char *path)
{
    size_t pre=sizeof(DB_ROOT)-1, n=strnlen(path,160);
    return n>pre+4 && n<160 && !strncmp(path,DB_ROOT,pre) &&
        !strcmp(path+n-4,".sav") && !strpbrk(path+pre,"/\\:");
}
/* Retain the original magic and checksum in memory until an actual commit.
 * A read-only visit never rewrites bank.dat. The card-change check still
 * compares the exact original file, even when the user edits a slot. */
static size_t db_disk_size(uint32_t magic)
{
    return magic==DB_TAG_V1?DB_OLD_BOOK:magic==DB_TAG_V2?DB_V2_BOOK:sizeof(DbBook);
}
static unsigned db_parts(unsigned ed){return ed==DB_20TH?3:1;}
static bool db_found(const DbUser *u,unsigned ed,unsigned id)
{
    return (u->dex[ed-1+id/64]&(UINT64_C(1)<<(id%64)))!=0;
}
static void db_mark(DbUser *u,const DbPet *pet)
{
    unsigned id=pet->words[0];
    u->dex[pet->edition-1+id/64]|=UINT64_C(1)<<(id%64);
}
static uint32_t db_digest(const DbBook *b)
{
    if(b->magic==DB_TAG)return db_checksum(b,sizeof *b);
    uint32_t h=db_checksum(b,16);
    for(unsigned u=0;u<DB_USERS;u++){
        const DbUser *p=&b->users[u];
        h=db_continue(h,p->dex,(b->magic==DB_TAG_V1?DB_OLD_DEX:DB_PENC9)*sizeof(uint64_t));
        h=db_continue(h,p->slots,sizeof p->slots);
    }
    return h;
}
static bool db_valid(const DbBook *b)
{
    if((b->magic!=DB_TAG && b->magic!=DB_TAG_V2 && b->magic!=DB_TAG_V1) || b->player>=DB_USERS ||
       b->check!=db_digest(b))return false;
    for(unsigned u=0;u<DB_USERS;u++){
        const DbUser *p=&b->users[u];
        if(p->dex[DB_20TH+1]>>(DB_20_COUNT-128))return false;
        if(b->magic!=DB_TAG && (p->dex[DB_20TH-1] || p->dex[DB_20TH] || p->dex[DB_20TH+1]))return false;
        for(unsigned e=0;e<DB_PENC9;e++)
            if((b->magic==DB_TAG_V1 && e>=DB_OLD_DEX && p->dex[e]) ||
               (p->dex[e]>>dmc_bank_count(e+1)))return false;
        for(unsigned i=0;i<DB_SLOTS;i++){
            const DbPet *v=&p->slots[i];
            if(v->edition && (!dmc_bank_valid(v) ||
               !db_found(p,v->edition,v->words[0])))return false;
        }
    }
    return true;
}
static bool db_decode(DbBook *b,size_t bytes)
{
    if((bytes==DB_OLD_BOOK && b->magic==DB_TAG_V1) || (bytes==DB_V2_BOOK && b->magic==DB_TAG_V2)){
        /* Expand backwards in the original allocation. Move slots first:
         * for player 1 their source overlaps the new masks. */
        const unsigned count=b->magic==DB_TAG_V1?DB_OLD_DEX:DB_PENC9;
        const size_t masks=count*sizeof(uint64_t);
        for(int u=DB_USERS-1;u>=0;u--){
            DbUser *p=&b->users[u];
            uint8_t *old=(uint8_t *)b+16+(size_t)u*(masks+sizeof p->slots);
            memmove(p->slots,old+masks,sizeof p->slots);
            memmove(p->dex,old,masks);
            memset(p->dex+count,0,sizeof p->dex-masks);
        }
    }else if(bytes!=sizeof *b || b->magic!=DB_TAG)return false;
    return db_valid(b);
}
static bool db_read(const char *path,void *out,size_t size)
{
    FILE *f=fopen(path,"rb");
    if(!f)return false;
    bool ok=sd_rw(f,out,size,false) && fgetc(f)==EOF && !ferror(f);   /* (TamaNest 2026-12-30: sd_rw, no 8 KB copy request) */
    return fclose(f)==0 && ok;
}
static bool db_compare(FILE *f,const void *data,size_t size)
{
    uint8_t part[512];
    const uint8_t *p=data;
    bool ok=true;
    while(size && ok){
        size_t n=size>sizeof part ? sizeof part : size;
        ok=fread(part,1,n,f)==n && !memcmp(part,p,n);
        size-=n;p+=n;
    }
    return ok;
}
static bool db_matches(const char *path,const void *data,size_t size)
{
    FILE *f=fopen(path,"rb");
    if(!f)return false;
    bool ok=db_compare(f,data,size) && fgetc(f)==EOF && !ferror(f);
    return fclose(f)==0 && ok;
}
static bool db_write(const char *path,const void *data,size_t size)
{
    FILE *f=fopen(path,"wb");
    if(!f)return false;
    bool ok=sd_rw(f,(void *)data,size,true) && !fflush(f);   /* (TamaNest 2026-12-30: sd_rw) */
    if(fclose(f)!=0)ok=false;
    return ok && db_matches(path,data,size);
}
static bool db_stage(char *tmp,size_t cap,const char *path,const void *data,size_t size)
{
    int len=snprintf(tmp,cap,"%s.dbn",path);
    return len>0 && (size_t)len<cap &&
        (db_matches(tmp,data,size) || db_write(tmp,data,size));
}
static bool db_install(const char *path,const char *tmp,const void *data,size_t size)
{
    if(rename(tmp,path)!=0){
        if(errno!=EEXIST || remove(path)!=0 || rename(tmp,path)!=0)return false;
    }
    return db_matches(path,data,size);
}
static bool db_replace(const char *path,const void *data,size_t size)
{
    char tmp[176];
    if(db_matches(path,data,size))return true;
    return db_stage(tmp,sizeof tmp,path,data,size) && db_install(path,tmp,data,size);
}
/* Keep one verified pre-upgrade book on the SD card. A replay already
 * contains the exact post-transaction legacy bytes, before expansion. */
static bool db_archive(const DbBook *b,const void *raw)
{
    if(b->magic==DB_TAG)return true;
    const char *name=b->magic==DB_TAG_V1?DB_DIR "/bank-v1.bak":DB_DIR "/bank-v2.bak";
    const size_t bytes=db_disk_size(b->magic);
    struct stat st;
    if(stat(name,&st)==0)return (size_t)st.st_size==bytes;
    if(errno!=ENOENT)return false;
    if(raw)return db_replace(name,raw,bytes);
    void *disk=db_alloc(bytes);
    if(!disk)return false;
    bool ok=db_read(DB_BOOK,disk,bytes) && db_checksum(disk,bytes)==b->check &&
            db_replace(name,disk,bytes);
    heap_caps_free(disk);
    return ok;
}
static bool db_apply_files(const DbJournal *j)
{
    if(j->head.size && !db_replace(j->head.save,j+1,j->head.size))return false;
    if(!db_replace(DB_BOOK,&j->book,sizeof j->book))return false;
    return remove(DB_MOVE)==0;
}
/* Idempotent replay before dmc_resume and before opening any book. Do not
 * start or autosave a game over a pending transaction if replay cannot finish. */
static bool db_recover(void)
{
    struct stat st;
    if(stat(DB_MOVE,&st)!=0)return errno==ENOENT;
    const size_t size=(size_t)st.st_size;
    size_t prefix=sizeof(DbJournal);
    const size_t old=sizeof(DbHeader)+DB_OLD_BOOK,v2=sizeof(DbHeader)+DB_V2_BOOK;
    if(size==old || size==old+dmc_bank_size())prefix=old;
    else if(size==v2 || size==v2+dmc_bank_size())prefix=v2;
    else if(size!=prefix && size!=prefix+dmc_bank_size() && size!=prefix+dmc_bank_size20())return false;
    const bool legacy=prefix!=sizeof(DbJournal);
    DbJournal *j=db_alloc(sizeof *j+(size-prefix));
    if(!j)return false;
    bool ok=db_read(DB_MOVE,j,size) && j->head.check==db_checksum(j,size) &&
        j->head.size==size-prefix && (!j->head.size || db_path_ok(j->head.save));
    if(ok){
        if(legacy && j->head.size)memmove(j+1,(uint8_t *)j+prefix,j->head.size);
        if(legacy){
            uint32_t magic=prefix==old?DB_TAG_V1:DB_TAG_V2;
            ok=j->book.magic==magic && j->book.check==db_checksum(&j->book,db_disk_size(magic)) &&
               db_archive(&j->book,&j->book);
        }
        if(ok)ok=db_decode(&j->book,prefix-sizeof(DbHeader));
        if(ok && legacy){
            j->book.magic=DB_TAG;
            j->book.check=db_checksum(&j->book,sizeof j->book);
        }
        if(ok)ok=db_apply_files(j);
    }
    heap_caps_free(j);
    return ok;
}
static bool db_load(DbBook *b)
{
    if(!db_recover())return false;
    struct stat st;
    if(stat(DB_BOOK,&st)==0){
        size_t bytes=(size_t)st.st_size;
        return (bytes==DB_OLD_BOOK || bytes==DB_V2_BOOK || bytes==sizeof *b) &&
            db_read(DB_BOOK,b,bytes) && db_decode(b,bytes);
    }
    if(errno!=ENOENT || (mkdir(DB_DIR,0777)!=0 && errno!=EEXIST))return false;
    memset(b,0,sizeof *b);
    b->magic=DB_TAG;b->check=db_checksum(b,sizeof *b);
    return true;
}
static bool db_unchanged(const DbBook *b)
{
    /* The player may have removed or changed the card while viewing the grid. */
    struct stat st;
    if(stat(DB_BOOK,&st)!=0)return errno==ENOENT && !b->revision;
    FILE *f=fopen(DB_BOOK,"rb");
    if(!f)return false;
    uint8_t buf[512];
    uint32_t hdr[4];
    bool ok=fread(hdr,1,sizeof hdr,f)==sizeof hdr && hdr[0]==b->check &&
            hdr[1]==b->magic && hdr[3]==b->revision;
    uint32_t h=ok ? db_checksum(hdr,sizeof hdr) : 0;
    const size_t bytes=db_disk_size(b->magic);
    for(size_t left=bytes-sizeof hdr;ok && left;){
        size_t n=left<sizeof buf ? left : sizeof buf;
        ok=fread(buf,1,n,f)==n;
        if(ok)h=db_continue(h,buf,n);
        left-=n;
    }
    ok=ok && h==b->check && fgetc(f)==EOF && !ferror(f);
    return fclose(f)==0 && ok;
}
static bool db_journal_io(const char *path,bool write,const DbHeader *h,
                          const DbBook *book,const void *image)
{
    FILE *f=fopen(path,write?"wb":"rb");
    if(!f)return false;
    bool ok;
    if(write){
        ok=fwrite(h,1,sizeof *h,f)==sizeof *h && sd_rw(f,(void *)book,sizeof *book,true) &&
           (!h->size || sd_rw(f,(void *)image,h->size,true)) && !fflush(f);   /* (TamaNest 2026-12-30: sd_rw) */
    }else{
        ok=db_compare(f,h,sizeof *h) && db_compare(f,book,sizeof *book) &&
           (!h->size || db_compare(f,image,h->size)) && fgetc(f)==EOF && !ferror(f);
    }
    return fclose(f)==0 && ok;
}
/* A failed call invalidates the caller's edited copy. Reload before using
 * any slots again. DB_PENDING means the verified journal is authoritative. */
static DbResult db_commit(DbBook *b,const char *save,const void *image)
{
    if(image && (!save || !db_path_ok(save)))return DB_REFUSED;
    if(!db_unchanged(b) || !db_archive(b,NULL))return DB_IO;
    b->magic=DB_TAG;
    b->revision++;
    b->check=db_checksum(b,sizeof *b);
    DbHeader head={0};
    if(image){
        memcpy(head.save,save,strlen(save)+1);
        head.size=(uint32_t)dmc_bank_image_size(image);
        if(head.size!=dmc_bank_size() && head.size!=dmc_bank_size20())return DB_REFUSED;
    }
    head.check=db_continue(db_checksum(&head,sizeof head),b,sizeof *b);
    if(image)head.check=db_continue(head.check,image,head.size);
    struct stat st;
    char stage[176];
    DbResult result=DB_IO;
    if(stat(DB_MOVE,&st)==0 || errno!=ENOENT)result=DB_PENDING;
    /* Allocate the space for both files before committing. A full card
     * must not strand a transaction that would need more space to replay. */
    else if(db_valid(b) && db_stage(stage,sizeof stage,DB_BOOK,b,sizeof *b) &&
            (!image || db_stage(stage,sizeof stage,save,image,head.size)) &&
            db_journal_io(DB_TEMP,true,&head,b,image) && db_journal_io(DB_TEMP,false,&head,b,image)){
        if(rename(DB_TEMP,DB_MOVE)==0){
            result=DB_PENDING;
            if(db_journal_io(DB_MOVE,false,&head,b,image)){
                /* The daily backup moves the old save. Only do this after the
                 * complete replacement and bank are recoverable together. */
                if(image)save_daily_backup(s_game_file,save);
                if((!image || db_install(save,stage,image,head.size)) &&
                   db_install(DB_BOOK,DB_BOOK ".dbn",b,sizeof *b) && !remove(DB_MOVE))result=DB_OK;
            }
        } else if(stat(DB_MOVE,&st)==0 || errno!=ENOENT)result=DB_PENDING;
    }
    if(result==DB_IO){
        remove(DB_TEMP);
        remove(DB_BOOK ".dbn");
        if(image){snprintf(stage,sizeof stage,"%s.dbn",save);remove(stage);}
    }
    return result;
}
static bool db_picture(DbPortrait *pic,Dmc *d,unsigned current,unsigned ed,unsigned id,bool cache)
{
    if(id>=dmc_bank_count(ed))return false;
    char path[96];
    snprintf(path,sizeof path,DB_DIR "/e%02u_%02u.pic",ed,id);
    if(db_read(path,pic,sizeof *pic) && pic->check==db_hash(&pic->art,sizeof pic->art))return true;
    if(ed!=current || !dmc_bank_art(d,id,&pic->art))return false;
    pic->check=db_hash(&pic->art,sizeof pic->art);
    return !cache || db_replace(path,pic,sizeof *pic);
}
static DbResult db_move(DbBook *book,Dmc *d,const char *save,unsigned index,
                        DbAction action,const DbPet *shown,const DbPet *backup,DbPortrait *scratch)
{
    if(index>=DB_SLOTS || !db_valid(book) || !dmc_bank_valid(shown))return DB_REFUSED;
    DbUser *u=book->users+book->player;
    DbPet *slot=u->slots+index;
    if(action==DB_PUT ? slot->edition!=0 : memcmp(slot,shown,sizeof *shown)!=0)return DB_REFUSED;
    if(action==DB_DELETE){
        memset(slot,0,sizeof *slot);
        return db_commit(book,NULL,NULL);
    }
    if(action!=DB_PUT && action!=DB_TAKE && action!=DB_SWAP)return DB_REFUSED;
    const void *image=action==DB_SWAP ? dmc_bank_prepare_swap(d,backup,shown) :
                                       dmc_bank_prepare(d,shown,action==DB_TAKE);
    if(!image)return DB_REFUSED;
    if(!db_picture(scratch,d,shown->edition,shown->edition,shown->words[0],true))return DB_IO;
    if(action==DB_SWAP && !db_picture(scratch,d,backup->edition,backup->edition,backup->words[0],true))return DB_IO;
    db_mark(u,shown);
    if(action==DB_SWAP){
        db_mark(u,backup);
        *slot=*backup;
    }else if(action==DB_PUT)*slot=*shown;
    else memset(slot,0,sizeof *slot);
    DbResult r=db_commit(book,save,image);
    if(r==DB_OK && !dmc_bank_apply(d,image))return DB_PENDING;
    return r;
}

/* Harvest stable home poses at existing checkpoint boundaries. No timers, SD
 * access or artwork decoding on the emulation worker. Album import is explicit
 * so switching players cannot copy another player's history. */
static uint64_t db_known[3];
static void db_update_known(const DbUser *user,unsigned ed)
{
    memset(db_known,0,sizeof db_known);
    if(ed)memcpy(db_known,user->dex+ed-1,db_parts(ed)*sizeof(uint64_t));
}
static DbResult db_track(Dmc *d,DbBook *book,DbPortrait *tmp,DbInfo info,bool import_album)
{
    unsigned ed=info.backup.edition;
    if(!ed || ed>DB_EDITIONS)return DB_REFUSED;
    DbUser *u=&book->users[book->player];
    bool changed=false;
    for(unsigned part=0;part<db_parts(ed);part++){
        uint64_t *mask=&u->dex[ed-1+part];
        uint64_t added=(info.observed[part] | (import_album?info.album[part]:0)) & ~*mask;
        if(!added)continue;
        for(unsigned i=part*64;i<(part+1)*64 && i<dmc_bank_count(ed);i++){
            if((added&(UINT64_C(1)<<(i%64))) && !db_picture(tmp,d,ed,ed,i,true))return DB_IO;
        }
        *mask|=added;
        changed=true;
    }
    if(changed){
        DbResult r=db_commit(book,NULL,NULL);
        if(r!=DB_OK)return r;
    }
    db_update_known(u,ed);
    dmc_bank_ack(d);
    return DB_OK;
}
static void db_checkpoint(Dmc *d)
{
    bool pending=false;
    for(unsigned i=0;i<3;i++)pending|=(dmc_bank_seen(d,i)&~db_known[i])!=0;
    if(!pending)return;
    DbBook *book=db_alloc(sizeof *book);
    DbPortrait *tmp=db_alloc(sizeof *tmp);
    if(book && tmp && db_load(book)){
        DbInfo info=dmc_bank_info(d);
        if(info.readable && db_track(d,book,tmp,info,false)!=DB_OK)
            ESP_LOGW(TAG,"Digidex update deferred");
    }
    heap_caps_free(tmp);
    heap_caps_free(book);
}
