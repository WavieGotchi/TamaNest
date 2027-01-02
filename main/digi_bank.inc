/* SPDX-License-Identifier: GPL-3.0-or-later
 * Included after the DMC worker, touch helpers and save routines.
 */
#include "digi_store.inc"
#include "digi_screen.inc"

static unsigned db_ms(void){return (unsigned)(esp_timer_get_time()/1000);}
#include "digi_lcd.inc"
/* Navigation animates in the input loop. Only the committed transfer owns
 * both old portraits until the animation has landed. */
static void db_transfer_fx(DbUi *v)
{
    unsigned start=db_ms(),length=v->action==DB_SWAP?650:v->action==DB_DELETE?560:485;
    v->fx=v->action==DB_SWAP?DB_CROSS:v->action==DB_DELETE?DB_DISSOLVE:DB_FLIGHT;
    while(!s_low_exit && !s_power_req){
        unsigned t=db_ms(),elapsed=t-start;
        v->phase=elapsed>=length ? 100 : (int)(elapsed*100/length);
        db_present(v,t);
        if(elapsed>=length)break;
        db_lcd_wait(t);
    }
    v->fx=DB_IDLE;
}
static void db_index(DbUi *v,int incoming)
{
    const DbUser *u=&v->book.users[v->book.player];
    memset(v->by_edition,0,sizeof v->by_edition);
    v->n=v->found=v->used=0;
    v->empty=-1;
    for(int i=0;i<DB_SLOTS;i++){
        int ed=u->slots[i].edition;
        if(ed){v->used++;v->by_edition[ed]++;}
        else if(v->empty<0)v->empty=i;
        if(!v->dex && (i==incoming || (ed && (!v->tab || ed==v->tab)))){
            if(i==incoming){v->page=v->n/DB_CARDS;v->cell=v->n%DB_CARDS;}
            v->items[v->n++]=i;
        }
    }
    if(v->dex){
        v->n=(int)dmc_bank_count(v->tab);
        for(int i=0;i<v->n;i++){
            v->items[i]=i;
            if(db_found(u,v->tab,i))v->found++;
        }
    }
    v->pages=v->n ? (v->n+DB_CARDS-1)/DB_CARDS : 1;
    if(v->page>=v->pages)v->page=v->pages-1;
    if(v->focus<DB_CARDS && v->page*DB_CARDS+v->focus>=v->n)
        v->focus=v->n ? (v->n-1)%DB_CARDS : DB_HEAD;
}
static DbBounds db_bounds(const uint16_t *src)
{
    int l=DB_SIDE,t=DB_SIDE,r=-1,b=-1;
    for(int y=0;y<DB_SIDE;y++)for(int x=0;x<DB_SIDE;x++){
        if(src[DB_SIDE*y+x]==0x07e0)continue;
        if(x<l)l=x;
        if(x>r)r=x;
        if(y<t)t=y;
        if(y>b)b=y;
    }
    return r<0 ? (DbBounds){0} : (DbBounds){l,t,r-l+1,b-t+1};
}
static DbCached *db_cached(DbUi *v,Dmc *d,unsigned ed,unsigned id)
{
    DbCached *old=v->canvas->cache;
    for(int i=0;i<DB_CACHE;i++){
        DbCached *p=v->canvas->cache+i;
        if(p->ed==ed && p->id==id){p->age=++v->age;return p;}
        if(p->age<old->age)old=p;
    }
    old->ed=0;old->age=0;
    if(!db_picture(&old->image,d,v->info.backup.edition,ed,id,false))return NULL;
    for(int j=0;j<2;j++)old->bounds[j]=db_bounds(old->image.art.frame[j]);
    old->age=++v->age;old->ed=ed;old->id=id;
    return old;
}
static void db_pictures(DbUi *v,Dmc *d)
{
    const DbUser *u=&v->book.users[v->book.player];
    const DbPet *p=&v->info.backup;
    memset(v->pic,0,sizeof v->pic);
    if(!v->dex && v->info.readable && p->words[0]!=DB_EMPTY)
        v->pic[DB_HEAD]=db_cached(v,d,p->edition,p->words[0]);
    for(int i=0;i<DB_CARDS;i++){
        int idx=v->page*DB_CARDS+i;
        if(idx>=v->n)break;
        int k=v->items[idx];
        if(v->dex){
            if(db_found(u,v->tab,k))v->pic[i]=db_cached(v,d,v->tab,k);
        }else if(u->slots[k].edition)v->pic[i]=db_cached(v,d,u->slots[k].edition,u->slots[k].words[0]);
    }
}
static void db_refresh(DbUi *v,Dmc *d,int slide)
{
    v->mode=DB_BROWSE;
    v->notice=false;v->compare=false;
    v->info=dmc_bank_info(d);
    db_index(v,-1);
    v->marked=v->focus<DB_CARDS?v->focus:-1;
    db_pictures(v,d);
    v->fx=slide?DB_SLIDE:DB_IDLE;
    v->slide=slide;v->fx_start=db_ms();v->phase=0;
}
static void db_say(DbUi *v,const char *msg,const char *hint)
{
    v->mode=DB_MESSAGE;
    v->message=msg;v->hint=hint;
}
static int db_clamp(int x,int max){return x<0?0:x>max?max:x;}
static void db_reveal(DbUi *v,bool center)
{
    int y=(v->choice-(int)v->dex)*DB_ROW;
    if(center)v->target=y-DB_ROW;
    else if(y<v->target)v->target=y;
    else if(y>v->target+(DB_SHOWN-1)*DB_ROW)v->target=y-(DB_SHOWN-1)*DB_ROW;
    v->target=db_clamp(v->target,db_limit(v));
    if(center)v->scroll=v->target;
}
/* A Dex bit proves discovery, not an age or a win record. Resolve each
 * matching copy separately. Never read another player's slots or the active
 * pet. DB_SLOTS denotes the open cartridge's backup and -1 means album only. */
static void db_example(DbUi *v,int direction)
{
    const DbUser *u=v->book.users+v->book.player;
    int id=v->items[v->page*DB_CARDS+v->cell];
    int wanted=direction && v->examples ? (v->example+direction+v->examples)%v->examples : 0;
    v->example=wanted;v->examples=0;v->source=-1;
    if(!(db_found(u,v->tab,id)))return;
    for(int i=0;i<=DB_SLOTS;i++){
        if(i==DB_SLOTS && !v->info.readable)continue;
        const DbPet *p=i==DB_SLOTS?&v->info.backup:u->slots+i;
        if(p->edition!=v->tab || p->words[0]!=id)continue;
        if(v->examples==wanted)v->source=i;
        v->examples++;
    }
    v->opened=db_ms();
}
static void db_next(DbUi *v)
{
    v->notice=false;
    if(v->mode==DB_DETAIL && v->examples>1)db_example(v,1);
    else if(v->mode==DB_PICK){
        if(db_swap_ok(v,v->cell))v->choice=v->empty<0?(v->choice==0?2:0):(v->choice+1)%3;
        else v->choice^=1;
    }else if(v->mode==DB_PROFILES)v->choice=(v->choice+1)%DB_USERS;
    else if(v->mode==DB_VERSIONS){
        v->choice=v->choice>=DB_LAST_TAB ? (int)v->dex : v->choice+1;
        db_reveal(v,false);
    }else if(v->mode==DB_BROWSE){
        v->fx=DB_IDLE;
        if(v->focus==DB_HEAD)v->focus=v->n?0:DB_TABS;
        else if(v->focus<DB_CARDS){
            v->focus++;
            if(v->focus==DB_CARDS || v->page*DB_CARDS+v->focus>=v->n)
                v->focus=v->pages>1?DB_PAGE:DB_TABS;
        }
        else if(v->focus==DB_PAGE)v->focus=DB_TABS;
        else if(v->focus==DB_TABS)v->focus=DB_MODE;
        else if(v->focus==DB_MODE)v->focus=DB_PLAYER;
        else v->focus=DB_HEAD;
        if(v->focus<DB_CARDS)v->marked=v->focus;
    }
}
static void db_flip(DbUi *v,Dmc *d,int dir,bool tabs)
{
    if(tabs){
        v->tab=db_neighbor(v,dir);
        v->page=0;v->focus=DB_TABS;
    }else{
        if(v->pages==1)return;
        v->page=(v->page+dir+v->pages)%v->pages;
        v->focus=DB_PAGE;
    }
    db_refresh(v,d,dir*185);
}
static void db_open_card(DbUi *v)
{
    int index=v->page*DB_CARDS+v->focus;
    if(index>=v->n)return;
    v->cell=v->focus;v->choice=0;v->compare=false;
    if(v->dex){
        v->mode=DB_DETAIL;
        db_example(v,0);
    }else{v->marked=v->cell;v->mode=DB_PICK;}
}
/* Tapping a card inspects it. Dropping a partner on it, or depositing
 * with it selected, preserves the two-portrait comparison from R05. */
static void db_offer(DbUi *v,int cell)
{
    v->focus=cell;
    db_open_card(v);
    v->compare=true;v->opened=db_ms();v->fx=DB_IDLE;
}
static void db_open_head(DbUi *v,Dmc *d,bool fresh)
{
    const DbPet *p=&v->info.backup;
    if(v->dex){
        if(v->tab!=p->edition){db_say(v,"OPEN THIS VERSION","IMPORT FROM THE MATCHING ROM");return;}
        if(!v->info.has_album){db_say(v,"NO NATIVE ALBUM","DIGIDEX TRACKS PARTNERS YOU RAISE");return;}
        if(!v->info.readable){db_say(v,"SAVE NOT READY","RETURN TO THE HOME SCREEN");return;}
        v->mode=DB_IMPORT;
        v->message="IMPORT ROM ALBUM?";
        v->hint="ADD FOUND SPECIES TO THIS PLAYER";
        return;
    }
    if(!v->info.ready){db_say(v,"BACKUP NOT READY","RETURN TO IDLE WITH NO ICON");return;}
    if(p->words[0]==DB_EMPTY){db_say(v,"ROM BACKUP EMPTY","USE THE GAME'S CHANGE OPTION FIRST");return;}
    if(!fresh && db_swap_ok(v,v->marked)){
        db_offer(v,v->marked);
        return;
    }
    if(v->empty<0){db_say(v,"BANK FULL","WITHDRAW OR DELETE A SLOT FIRST");return;}
    v->previous_tab=v->tab;v->previous_page=v->page;
    v->marked=-1;
    if(v->tab && v->tab!=p->edition)v->tab=p->edition;
    db_index(v,v->empty);
    db_pictures(v,d);
    v->mode=DB_CONFIRM;v->action=DB_PUT;
}
static void db_pick(DbUi *v,Dmc *d)
{
    int index=v->items[v->page*DB_CARDS+v->cell];
    const DbPet *s=&v->book.users[v->book.player].slots[index];
    if(db_swap_ok(v,v->cell)){
        if(v->choice==1){db_open_head(v,d,true);return;}
        v->action=v->choice==2?DB_DELETE:DB_SWAP;
    }else if(v->choice==1)v->action=DB_DELETE;
    else{
        if(s->edition!=v->info.backup.edition){db_say(v,"VERSION MISMATCH",dmc_bank_name(s->edition));return;}
        if(!v->info.ready){db_say(v,"BACKUP NOT READY","RETURN TO IDLE WITH NO ICON");return;}
        if(v->info.backup.words[0]!=DB_EMPTY){db_say(v,"BACKUP OCCUPIED","DEPOSIT THE ROM BACKUP FIRST");return;}
        v->action=DB_TAKE;
    }
    v->mode=DB_CONFIRM;
}
static DbResult db_select(DbUi *v,Dmc *d,const char *save)
{
    DbResult r=DB_OK;
    v->notice=false;v->fx=DB_IDLE;v->opened=db_ms();
    if(v->mode==DB_BROWSE){
        if(v->focus==DB_TABS){
            v->choice=0;
            while(v->choice<DB_LAST_TAB && db_order[v->choice]!=v->tab)v->choice++;
            if(db_order[v->choice]!=v->tab)v->choice=(int)v->dex;
            v->mode=DB_VERSIONS;
            db_reveal(v,true);
        }else if(v->focus==DB_MODE){
            /* Return to the same bank page, including the All Versions filter. */
            if(v->dex){
                v->dex_tab=v->tab;v->dex_page=v->page;
                v->tab=v->bank_tab;v->page=v->bank_page;
            }else{
                v->bank_tab=v->tab;v->bank_page=v->page;
                if(!v->tab)v->tab=v->dex_tab?v->dex_tab:v->info.backup.edition;
                v->page=v->dex_tab==v->tab?v->dex_page:0;
            }
            v->dex=!v->dex;
            v->focus=DB_HEAD;
            db_refresh(v,d,186);
        }else if(v->focus==DB_PLAYER){
            v->mode=DB_PROFILES;v->choice=(int)v->book.player;
        }else if(v->focus==DB_PAGE)db_flip(v,d,1,false);
        else if(v->focus==DB_HEAD)db_open_head(v,d,false);
        else db_open_card(v);
    }else if(v->mode==DB_VERSIONS){
        v->tab=db_order[v->choice];
        v->page=0;v->focus=DB_HEAD;
        db_refresh(v,d,185);
    }else if(v->mode==DB_PROFILES){
        if((unsigned)v->choice!=v->book.player){
            v->book.player=(uint32_t)v->choice;
            r=db_commit(&v->book,NULL,NULL);
            if(r!=DB_OK)return r;
            db_update_known(&v->book.users[v->book.player],v->info.backup.edition);
        }
        v->bank_tab=v->bank_page=v->dex_tab=v->dex_page=0;
        v->focus=DB_HEAD;v->tab=v->dex?v->info.backup.edition:0;v->page=0;
        db_refresh(v,d,-185);
    }else if(v->mode==DB_IMPORT){
        r=db_track(d,&v->book,&v->canvas->temp,v->info,true);
        if(r==DB_OK)db_refresh(v,d,185);
    }else if(v->mode==DB_BACKUP)db_open_head(v,d,false);
    else if(v->mode==DB_PICK)db_pick(v,d);
    else if(v->mode==DB_CONFIRM){
        int index=v->items[v->page*DB_CARDS+v->cell];
        const DbPet selected=v->action==DB_PUT ? v->info.backup :
                             v->book.users[v->book.player].slots[index];
        r=db_move(&v->book,d,save,(unsigned)index,v->action,&selected,&v->info.backup,&v->canvas->temp);
        if(r==DB_OK){
            v->mode=DB_BROWSE;
            v->moving=selected.edition;v->moving_id=selected.words[0];
            v->focus=v->cell;
            db_transfer_fx(v);
            db_refresh(v,d,0);
            v->landed=db_ms();v->notice=true;
        }
    }else v->mode=DB_BROWSE;
    return r;
}
static void db_cancel(DbUi *v,Dmc *d)
{
    if(v->mode==DB_CONFIRM && v->action==DB_PUT){
        v->tab=v->previous_tab;v->page=v->previous_page;
        v->focus=DB_HEAD;
        db_refresh(v,d,0);
    }else v->mode=DB_BROWSE;
}
static int db_card_at(int x,int y)
{
    if(x<5 || x>=235 || y<108 || y>=210)return -1;
    if((x-5)%78>=DB_TILE_W || (y-108)%52>=DB_TILE_H)return -1;
    return (y-108)/52*3+(x-5)/78;
}
static int db_list_at(DbUi *v,int y)
{
    return (int)v->dex+(v->scroll+y-DB_LIST_TOP)/DB_ROW;
}
static int db_touch_profile(DbUi *v,int x,int y)
{
    if(x>=190 && y<39)return 4;
    if(y<DB_ACTION_Y || y>=DB_ACTION_END)return 0;
    if(v->mode==DB_DETAIL){
        if(v->examples<=1)return 4;
        if(x<80 || x>=160)db_example(v,x<80?-1:1);
        return 0;
    }
    if(v->mode==DB_BACKUP)return x<114?4:2;
    if(db_swap_ok(v,v->cell)){
        v->choice=x<78?0:x<163?1:2;
        if(v->choice==1 && v->empty<0){v->choice=0;return 0;}
    }else v->choice=x>=132;
    return 2;
}
/* A tap produces at most one key. A move can open a prompt but never commits. */
static int db_touch(DbUi *v,Dmc *d,int x,int y,int dx)
{
    if((unsigned)x>=DB_W || (unsigned)y>=DB_W)return 0;
    if(v->mode==DB_BROWSE && abs(dx)>30){
        db_flip(v,d,dx<0?1:-1,y<DB_FILTER || v->pages==1);
        return 0;
    }
    if(abs(dx)>8)return 0;
    if(v->mode!=DB_BROWSE && y>=220){
        if((v->mode==DB_CONFIRM || v->mode==DB_IMPORT) && x<160)return 0;
        return x<80?1:x<160?2:4;
    }
    if(v->mode==DB_VERSIONS){
        if(y<DB_LIST_TOP)return x>=187?4:0;
        if(y>=DB_BOTTOM || x>=225 || x<7)return 0;
        int k=db_list_at(v,y);
        if(k<(int)v->dex || k>DB_LAST_TAB)return 0;
        v->choice=k;return 2;
    }
    if(v->mode==DB_PICK || v->mode==DB_DETAIL || v->mode==DB_BACKUP)
        return db_touch_profile(v,x,y);
    if(v->mode!=DB_BROWSE){
        if(x>=188 && y>=17 && y<56)return 4;
        if(v->mode==DB_PROFILES && x>=14 && x<226 && y>=57 && y<189){
            v->choice=(y-57)/33;return 2;
        }
        if(y>=151 && y<191){
            if(v->mode==DB_MESSAGE && x>=43 && x<197)return 4;
            if(v->mode==DB_CONFIRM || v->mode==DB_IMPORT){
                bool del=v->mode==DB_CONFIRM && v->action==DB_DELETE;
                if(x>=15 && x<118)return del?2:4;
                if(x>=122 && x<225)return del?4:2;
            }
        }
        return 0;
    }
    if(y<DB_NAV){
        if(x>=DB_DEX_X)v->focus=DB_PLAYER;
        else{
            if((x>=DB_BANK_X)==v->dex)return 0;
            v->focus=DB_MODE;
        }
    }else if(y<DB_FILTER){
        if(x<44 || x>=196){db_flip(v,d,x<44?-1:1,true);return 0;}
        v->focus=DB_TABS;
    }else if(y<DB_GRID){
        v->focus=DB_HEAD;
        if(!v->dex && x<DB_ACTION_X && v->info.readable && v->info.backup.words[0]!=DB_EMPTY){
            v->mode=DB_BACKUP;v->opened=db_ms();v->fx=DB_IDLE;
            return 0;
        }
    }else if(y>=DB_FOOT){
        if(x>=188)return 4;
        if(x>=77 && v->pages>1)db_flip(v,d,x<132?-1:1,false);
        return 0;
    }else{
        int i=db_card_at(x,y);
        if(i<0)return 0;
        if(v->page*DB_CARDS+i>=v->n){
            if(v->dex || v->info.backup.words[0]==DB_EMPTY)return 0;
            v->marked=-1;v->focus=DB_HEAD;
        }else v->focus=i;
    }
    return 2;
}
static void db_begin_touch(DbUi *v,int x,int y,unsigned now)
{
    v->tx=v->down_x=x;v->ty=v->down_y=y;
    v->notice=false;
    v->held=true;v->slid=v->track=v->scrolling=false;
    v->drag=v->pressed=-1;
    if(v->mode==DB_VERSIONS && y>=DB_LIST_TOP && y<DB_BOTTOM){
        v->scrolling=true;v->grab_y=v->scroll;v->previous_y=y;
        v->speed=0;v->move_at=now;v->target=v->scroll;
        v->track=x>=225;
        if(v->track)v->slid=true;
    }else if(v->mode==DB_BROWSE){
        v->fx=DB_IDLE;
        int i=db_card_at(x,y);
        if(i>=0 && v->page*DB_CARDS+i<v->n)v->pressed=i;
        else if(y>=DB_FILTER && y<DB_GRID)v->pressed=DB_HEAD;
    }
}
static void db_move_touch(DbUi *v,int x,int y,unsigned now)
{
    v->tx=x;v->ty=y;
    int dx=x-v->down_x,dy=y-v->down_y;
    if(abs(dx)>7 || abs(dy)>7 || v->track)v->slid=true;
    if(!v->slid)return;
    if(v->scrolling){
        int limit=db_limit(v);
        if(v->track)v->scroll=db_clamp((y-DB_LIST_TOP-16)*limit/(DB_ROW*DB_SHOWN-32),limit);
        else{
            v->scroll=db_clamp(v->grab_y-dy,limit);
            unsigned elapsed=now-v->move_at;
            if(elapsed>=8 && v->previous_y!=y){
                int speed=elapsed>150?0:(v->previous_y-y)*90/(int)elapsed;
                v->speed=(v->speed+2*speed)/3;
                v->previous_y=y;v->move_at=now;
            }
        }
        v->target=v->scroll;
    }else if(v->mode==DB_BROWSE && !v->dex && v->pressed>=0 &&
             (v->drag>=0 || abs(dy)>=10) &&
             (v->pressed!=DB_HEAD || (v->info.ready && v->info.backup.words[0]!=DB_EMPTY))){
        v->drag=v->pressed;v->drag_x=x;v->drag_y=y;
    }
}
static int db_end_touch(DbUi *v,Dmc *d,unsigned now)
{
    int who=v->drag,x=v->tx,y=v->ty;
    int dx=x-v->down_x,dy=y-v->down_y;
    v->drag=v->pressed=-1;
    v->held=false;v->scrolling=false;
    if(!v->slid)return db_touch(v,d,v->down_x,v->down_y,0);
    if(v->mode==DB_VERSIONS){
        int fling=(now-v->move_at<85 && !v->track)?v->speed:0;
        int offset=db_clamp(fling+3*DB_ROW,6*DB_ROW)-3*DB_ROW;
        v->target=(db_clamp(v->scroll+offset,db_limit(v))+DB_ROW/2)/DB_ROW*DB_ROW;
        int first=(int)v->dex+v->target/DB_ROW;
        if(v->choice<first)v->choice=first;
        if(v->choice>=first+DB_SHOWN)v->choice=first+DB_SHOWN-1;
    }else if(v->mode==DB_DETAIL && v->examples>1 && abs(dx)>30 && abs(dx)>abs(dy)*2){
        db_example(v,dx<0?1:-1);
    }else if(v->mode==DB_BROWSE){
        int dest=db_card_at(x,y);
        if(who==DB_HEAD && dest>=0){
            if(db_swap_ok(v,dest)){db_offer(v,dest);return 0;}
            if(v->page*DB_CARDS+dest<v->n)v->focus=dest;
            else{v->marked=-1;v->focus=DB_HEAD;}
            return 2;
        }
        if(who>=0 && who<DB_CARDS && y>=DB_FILTER && y<DB_GRID){
            if(db_swap_ok(v,who)){db_offer(v,who);return 0;}
            v->focus=who;return 2;
        }
        if(abs(dx)>30 && abs(dx)>abs(dy)*2)
            return db_touch(v,d,v->down_x,v->down_y,dx);
    }
    return 0;
}
static bool db_step(DbUi *v,unsigned now)
{
    if(v->mode==DB_VERSIONS){
        if(v->scrolling || v->target==v->scroll)return false;
        int dist=v->target-v->scroll,step=(abs(dist)+3)/4;
        v->scroll+=dist<0?-step:step;
        return true;
    }
    if(v->fx==DB_SLIDE){
        unsigned elapsed=now-v->fx_start;
        if(elapsed>=180)v->fx=DB_IDLE;
        else v->phase=(int)(elapsed*100/180);
        return true;
    }
    if(v->notice){
        if(now-v->landed>=1450){v->notice=false;return true;}
        if(now-v->landed<340)return true;
    }
    return v->mode!=DB_BROWSE && now-v->opened<=265;
}
/* Return true to close the guest without another write. The journal must
 * finish first. Otherwise the ordinary game/Quick Menu path stays intact. */
static bool db_run(Dmc *d,const char *save)
{
    if(!s_vlcd_direct || !s_fb || !s_strip){show_error("BANK UNAVAILABLE","CHECK DISPLAY");return false;}
    DbUi *v=db_alloc(sizeof *v);
    if(!v){show_error("BANK LOW MEMORY","CLOSE AND RETRY");return false;}
    memset(v,0,sizeof *v);
    if(!db_load(&v->book)){
        heap_caps_free(v);
        show_error("BANK UNAVAILABLE","CHECK SD CARD");
        return false;
    }
    v->canvas=(DbCanvas *)(void *)s_fb;
    v->screen=v->canvas->screen;
    v->drag=v->pressed=v->marked=-1;
    memset(v->canvas->cache,0,sizeof v->canvas->cache);
    v->info=dmc_bank_info(d);
    DbResult result=DB_OK;
    if(v->info.readable)
        result=db_track(d,&v->book,&v->canvas->temp,v->info,false);
    dc_release_keys();
#if CONFIG_TAMANEST_BOARD_LCD154
    /* The LCD gates both touch_enable and touch_panel on s_touch_game.
     * Keep this permission scoped to the Bank, including its Digidex. */
    const bool own_touch=!s_touch_game;
    if(own_touch)s_touch_game=true;
#else
    db_amoled_single=dc_extra==NULL;
    const bool own_touch=!dc_sb_on;
#endif
    if(own_touch)touch_enable(true);
    v->focus=DB_HEAD;
    if(result==DB_OK)db_refresh(v,d,170);
    unsigned last=db_ms(),draw=0,repeat=0;
    bool dirty=true;
    int px=0,py=0;
    bool wait_release=touch_panel(&px,&py);
    while(result==DB_OK && !s_low_exit && !s_power_req){
        unsigned now=db_ms();
        unsigned frame_start=now;
        if(db_lcd_state()<0)v->painted=false;
        int key=keys_poll();
        if(key==1)repeat=now+480;
        if(s_keys!=1)repeat=0;
        if(repeat && (int32_t)(now-repeat)>=0){key=1;repeat=now+155;}
        if(touch_panel(&px,&py)){
            key=0;repeat=0;last=now;
            if(!wait_release){
                int x=db_clamp(px/2,239),y=db_clamp(py/2,239);
                if(!v->held){db_begin_touch(v,x,y,now);dirty=true;}
                if(x!=v->tx || y!=v->ty || (v->track && v->move_at==now)){
                    db_move_touch(v,x,y,now);
                    dirty=true;
                }
            }
        }else if(v->held){
            key=db_end_touch(v,d,now);
            dirty=true;last=now;
        }else wait_release=false;
        if(key){
            last=now;dirty=true;
            if(key==4){
                if(v->mode==DB_BROWSE)break;
                db_cancel(v,d);
            }else if(key==1)db_next(v);
            else if(key==2)result=db_select(v,d,save);
        }
        if(result!=DB_OK)break;
        now=db_ms();
        if(now-last>MENU_SLEEP_S*1000u)break;
        dirty|=db_step(v,now);
        unsigned period=((v->mode==DB_CONFIRM && v->action==DB_SWAP) ||
                         (v->mode==DB_PICK && v->compare))?90:180;
        if(dirty || !v->painted || (v->mode!=DB_VERSIONS && now/period!=draw/period)){
            db_present(v,now);
            dirty=false;draw=now;
            db_lcd_wait(frame_start);
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(6)+1);
    }
    /* Return both buffers before the launcher or guest can reuse them. */
    db_lcd_finish();
    if(own_touch)touch_enable(false);
#if CONFIG_TAMANEST_BOARD_LCD154
    if(own_touch)s_touch_game=false;
#endif
    dc_release_keys();
    memset(s_fb,0,sizeof(DbCanvas));
    heap_caps_free(v);
    if(result==DB_PENDING)show_error("BANK RECOVERY","REOPEN AFTER SD CHECK");
    else if(result!=DB_OK)show_error(result==DB_REFUSED?"TRANSFER REFUSED":"BANK WRITE FAILED",
                                      result==DB_REFUSED?"CHECK ROM BACKUP":"CHECK SD CARD");
    return result==DB_PENDING;
}
