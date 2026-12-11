/* Friends V8 local selector, no BLE, no guest mutation.
 * Experimental host-tested component. UI owner uses immutable native snapshots.
 * Native CPU owner must revalidate chosen identity before releasing the gate. */
#ifndef TN_FRIENDS_V8_SELECTOR_H
#define TN_FRIENDS_V8_SELECTOR_H
#include "friends_v8_model.h"
typedef enum {FS_ROOT,FS_CANDIDATE,FS_KNOWN,FS_KIOSK,FS_FULL,FS_EMPTY,FS_CHECK,FS_ABORT} fs_state;
typedef struct {
    fv8_list list;fv8_meta meta;fv8_id profile,recipient,previous;
    fv8_candidate candidate;
    unsigned op,focus,page;
    uint32_t rng;
    fs_state state;
    bool has_recipient,has_previous,new_peer;
    uint8_t known[20],known_count;
} fs_selector;
typedef struct {char title[20],row[5][22],footer[22];unsigned rows,focus;uint8_t title_character,character[5],friend_bar[5];} fs_view;
static inline bool fs_text(unsigned op){return op==0x10||op==0x11;}
static inline bool fs_kiosk(unsigned op){return op==0x30;}
static inline bool fs_valid_op(unsigned op){return (op>=2&&op<=7)||fs_text(op)||fs_kiosk(op);}
static inline void fs_name(char out[9],const fv8_id *id){
    for(unsigned i=0;i<8;i++)out[i]=(char)(id->name[i]<26?'A'+id->name[i]:' ');
    out[8]=0;
}
static inline bool fs_begin(fs_selector *s,const fv8_list *list,const fv8_meta *meta,
    const fv8_id *profile,const fv8_id *recipient,unsigned op,uint32_t seed){
    if(!s||!list||!profile||!meta||!fv8_identity_valid(profile)||!fs_valid_op(op)||
       list->count>20||meta->count>20||!fv8_equal(profile,&meta->profile)||
       (recipient&&(!fs_text(op)||fv8_find(list,recipient)<0)))return false;
    memset(s,0,sizeof *s);s->list=*list;s->meta=*meta;s->profile=*profile;s->op=op;s->rng=seed;
    if(recipient){s->has_recipient=true;s->recipient=*recipient;}
    fv8_reconcile(&s->meta,list);
    s->known_count=(uint8_t)fv8_known(&s->meta,list,recipient,s->known);
    /* FIX08: Text is addressed by the native ROM; it is not a new friend
     * discovery. A restored native roster can precede the virtual journal.
     * Do not classify such entries as virtual in persistent metadata. */
    if(op==0x11&&recipient){
        int i=fv8_find(list,recipient);
        if(i<0)return false;
        s->known[0]=(uint8_t)i;s->known_count=1;
    }else if(op==0x10&&!s->known_count){
        for(unsigned i=0;i<list->count;i++)s->known[s->known_count++]=(uint8_t)i;
    }
    return true;
}
static inline void fs_root(fs_selector *s){s->state=FS_ROOT;s->focus=s->page=0;}
static inline void fs_scan(fs_selector *s){
    s->focus=0;
    if(s->list.count>=20){s->state=FS_FULL;return;}
    if(!fv8_discover(&s->candidate,&s->list,&s->profile,s->has_previous?&s->previous:NULL,&s->rng)){
        s->state=FS_EMPTY;return;
    }
    s->previous=s->candidate.identity;s->has_previous=true;s->new_peer=true;s->state=FS_CANDIDATE;
}
static inline void fs_known(fs_selector *s){s->page=s->focus=0;s->state=s->known_count?FS_KNOWN:FS_EMPTY;}
static inline unsigned fs_rows(const fs_selector *s){
    switch(s->state){
    case FS_ROOT:return fs_text(s->op)||fs_kiosk(s->op)?2:3;
    case FS_CANDIDATE:return 3;
    case FS_KNOWN:{unsigned n=s->known_count-s->page*3;return (n>3?3:n)+2;}
    case FS_KIOSK:return 2;
    case FS_FULL:case FS_EMPTY:return 1;
    default:return 0;
    }
}
/* Receive is a native CONNECT touch, with a random registered virtual peer.
 * Never create a friend or redirect an addressed native Text send. */
static inline bool fs_random_sender(fs_selector *s,uint32_t seed){
    if(!s||s->op!=0x10||s->state!=FS_ROOT||!s->known_count)return false;
    unsigned first=seed%s->known_count;
    for(unsigned j=0;j<s->known_count;j++){
        const fv8_record *r=&s->list.row[s->known[(first+j)%s->known_count]];
        if(!r->character||r->character>36)continue;
        s->candidate=(fv8_candidate){.identity=r->identity,.character=r->character};
        s->new_peer=false;s->state=FS_CHECK;return true;
    }
    return false;
}
static inline void fs_back(fs_selector *s){
    if(s->state==FS_ROOT)s->state=FS_ABORT;
    else if(s->state!=FS_CHECK&&s->state!=FS_ABORT)fs_root(s);
}
static inline bool fs_choose(fs_selector *s,unsigned row){
    if(!s||row>=fs_rows(s))return false;
    switch(s->state){
    case FS_ROOT:
        if(fs_kiosk(s->op)){if(row==0){s->state=FS_KIOSK;s->focus=0;}else fs_back(s);}
        else if(fs_text(s->op)){if(row==0)fs_known(s);else fs_back(s);}
        else if(row==0)fs_scan(s);else if(row==1)fs_known(s);else fs_back(s);
        return true;
    case FS_CANDIDATE:
        if(row==0)s->state=FS_CHECK;else if(row==1)fs_scan(s);else fs_root(s);
        return true;
    case FS_KNOWN:{
        unsigned n=s->known_count-s->page*3;if(n>3)n=3;
        if(row<n){
            const fv8_record *r=&s->list.row[s->known[s->page*3+row]];
            s->candidate=(fv8_candidate){.identity=r->identity,.character=r->character};
            s->new_peer=false;s->state=FS_CHECK;
        }else if(row==n){s->page=(s->page+1)%((s->known_count+2)/3);s->focus=0;}
        else fs_root(s);
        return true;
    }
    case FS_KIOSK:
        if(row==0){s->new_peer=false;s->state=FS_CHECK;}else fs_root(s);
        return true;
    case FS_FULL:case FS_EMPTY:fs_root(s);return true;
    default:return false;
    }
}
static inline bool fs_keys(fs_selector *s,unsigned key){
    if(!s||!fs_rows(s))return false;
    if(key==4){fs_back(s);return true;}
    if(key==1){s->focus=(s->focus+1)%fs_rows(s);return true;}
    if(key==2)return fs_choose(s,s->focus);
    return false;
}
static inline bool fs_touch(fs_selector *s,int x,int y){
    if(!s||x<8||x>=232||y<40||y>=210)return false;
    unsigned offset=(unsigned)(y-40);
    if(offset%34>=32)return false;
    return fs_choose(s,offset/34);
}
/* Recheck on the CPU owner immediately before native RF release. */
static inline bool fs_revalidate(const fs_selector *s,const fv8_list *live,const fv8_id *profile,
                                 const fv8_id *recipient,unsigned op){
    if(!s||!live||!profile||s->state!=FS_CHECK||op!=s->op||live->count>20||
       !fv8_equal(profile,&s->profile)||(s->has_recipient!=!!recipient)||
       (recipient&&!fv8_equal(recipient,&s->recipient)))return false;
    if(fs_kiosk(op))return true;
    if(s->new_peer)return !fs_text(op)&&live->count<20&&fv8_identity_valid(&s->candidate.identity)&&
       !fv8_pair_in_use(live,&s->candidate.identity)&&!fv8_name_in_use(live,&s->candidate.identity)&&
       memcmp(profile->id,s->candidate.identity.id,2)!=0;
    int i=fv8_find(live,&s->candidate.identity);
    return i>=0&&(fs_text(op)||fv8_meta_find(&s->meta,&s->candidate.identity)>=0)&&
       live->row[i].character==s->candidate.character&&
       (!recipient||fv8_equal(recipient,&s->candidate.identity));
}
static inline void fs_view_make(const fs_selector *s,fs_view *v){
    memset(v,0,sizeof *v);
    const char *title=s->op<=3?"EXCHANGE":s->op<=5?"VISIT BUMP":s->op<=7?"BFF BUMP":s->op==0x10?"RECEIVE TEXT":s->op==0x11?"SEND TEXT":"SPECIAL";
    strcpy(v->title,title);v->rows=fs_rows(s);v->focus=s->focus;
    strcpy(v->footer,"FRIENDS 00 OF 20");v->footer[8]=(char)('0'+s->list.count/10);v->footer[9]=(char)('0'+s->list.count%10);
    switch(s->state){
    case FS_ROOT:
        if(fs_kiosk(s->op)){strcpy(v->row[0],"VIRTUAL KIOSK");strcpy(v->row[1],"CANCEL");}
        else if(fs_text(s->op)){strcpy(v->row[0],s->op==0x10?"CHOOSE SENDER":"CONNECT TO FRIEND");strcpy(v->row[1],"CANCEL");}
        else{strcpy(v->row[0],"SCAN NEW FRIEND");strcpy(v->row[1],"CONNECT TO FRIEND");strcpy(v->row[2],"CANCEL");}
        break;
    case FS_CANDIDATE:
        v->title_character=s->candidate.character;fs_name(v->title,&s->candidate.identity);strcpy(v->row[0],"CONNECT");strcpy(v->row[1],"SCAN AGAIN");strcpy(v->row[2],"CANCEL");break;
    case FS_KNOWN:{
        strcpy(v->title,s->op==0x10?"CHOOSE SENDER":"KNOWN FRIENDS");
        unsigned n=s->known_count-s->page*3;if(n>3)n=3;
        for(unsigned j=0;j<n;j++){
            const fv8_record *r=&s->list.row[s->known[s->page*3+j]];
            v->character[j]=r->character;v->friend_bar[j]=r->interaction;fs_name(v->row[j],&r->identity);v->row[j][8]=' ';v->row[j][9]=(char)('0'+r->interaction/10);v->row[j][10]=(char)('0'+r->interaction%10);v->row[j][11]=0;
        }
        strcpy(v->row[n],"NEXT PAGE");strcpy(v->row[n+1],"BACK");break;
    }
    case FS_KIOSK:strcpy(v->title,"VIRTUAL KIOSK");strcpy(v->row[0],"CONNECT");strcpy(v->row[1],"CANCEL");break;
    case FS_FULL:strcpy(v->title,"LIST FULL");strcpy(v->row[0],"BACK");break;
    case FS_EMPTY:strcpy(v->title,"NO FRIEND");strcpy(v->row[0],"BACK");break;
    default:break;
    }
}
#endif
