/* SPDX-License-Identifier: GPL-3.0-or-later
 * 240x240 artwork, doubled on the 480x480 panel. No ROM graphics in firmware.
 * All six cards and the backup have two independent native animation frames.
 */
#include "digi_catalog.inc"
enum { DB_W=240, DB_CARDS=6, DB_HEAD=6, DB_TABS=7, DB_MODE=8, DB_PLAYER=9, DB_PAGE=10 };
enum { DB_BROWSE, DB_PICK, DB_CONFIRM, DB_PROFILES, DB_IMPORT, DB_DETAIL, DB_MESSAGE, DB_VERSIONS, DB_BACKUP };
enum { DB_IDLE, DB_SLIDE, DB_FLIGHT, DB_DISSOLVE, DB_CROSS };
enum { DB_CACHE=14, DB_LIST_TOP=35, DB_ROW=43, DB_SHOWN=4, DB_BOTTOM=207 };
/* Coordinates are 240 logical pixels. Drawing and hit testing use the same
 * bands. Split large tab targets all the way to the edge of the panel. */
enum { DB_NAV=37, DB_FILTER=67, DB_GRID=107, DB_FOOT=212, DB_TILE_W=74, DB_TILE_H=50,
       DB_BANK_X=94, DB_DEX_X=187, DB_ACTION_X=156, DB_ACTION_Y=176, DB_ACTION_END=218 };
typedef struct { uint8_t x,y,w,h; } DbBounds;
typedef struct {
    DbPortrait image;
    DbBounds bounds[2];
    unsigned age;
    uint8_t ed,id;
} DbCached;
/* Both displays use half-open, logical 240x240 rectangles. */
#if CONFIG_TAMANEST_BOARD_LCD154
typedef bsp_lcd_rect_t DbLcdRect;
#else
typedef struct { uint8_t x0,y0,x1,y1; } DbLcdRect;
#endif
enum { DB_BLOCK=8, DB_BAND=12, DB_AREAS=80, DB_WINDOW_COST=160 };
typedef struct {
    DbLcdRect areas[2][DB_AREAS];
    uint32_t mask[DB_W],cost[DB_W+1];
    uint8_t rows[DB_W];
} DbLcdPlan;
/* The regular launcher framebuffer is unused during direct DMC drawing.
 * Borrow it for pixels only. No guest state, saves or journal data go here. */
typedef struct {
    uint16_t screen[DB_W*DB_W],sent[DB_W*DB_W];
    DbCached cache[DB_CACHE];
    DbPortrait temp;
#if !CONFIG_TAMANEST_BOARD_LCD154
    /* The AMOLED uses both DMA strips for pixels. Its region lists and
     * planner fit in unused space in the existing launcher framebuffer. */
    DbLcdPlan plan;
#endif
} DbCanvas;
_Static_assert(SCR_W==DB_W*2 && SCR_H==DB_W*2 && sizeof(DbCanvas)<=SCR_W*SCR_H*sizeof(uint16_t),
               "Bank bitmap budget");
/* (TamaNest 2026-12-29) the colours are set at run time: Rurounik's ORIGINAL look, or made from the menu THEME
 * (db_theme_apply, digi_theme.inc). Same names and roles as before. */
enum { DBC_INK, DBC_NIGHT, DBC_FACE, DBC_EDGE, DBC_DARK, DBC_LABEL, DBC_ICE, DBC_MINT,
       DBC_GOLD, DBC_ROSE, DBC_BLUE, DBC_TEAL, DBC_VIOLET, DBC_N };
static const uint16_t db_original[DBC_N]={
    0x08c5, 0x10e8, 0x192b, 0x29ee,
    0x0884, 0x9d59, 0xe79f, 0x4fd8,
    0xff29, 0xfb8f, 0x6ddf, 0x12ce,
    0xad3f
};
static uint16_t db_pal[DBC_N]={
    0x08c5, 0x10e8, 0x192b, 0x29ee, 0x0884, 0x9d59, 0xe79f, 0x4fd8, 0xff29, 0xfb8f, 0x6ddf, 0x12ce, 0xad3f
};
#define DB_INK    db_pal[DBC_INK]
#define DB_NIGHT  db_pal[DBC_NIGHT]
#define DB_FACE   db_pal[DBC_FACE]
#define DB_EDGE   db_pal[DBC_EDGE]
#define DB_DARK   db_pal[DBC_DARK]
#define DB_LABEL  db_pal[DBC_LABEL]
#define DB_ICE    db_pal[DBC_ICE]
#define DB_MINT   db_pal[DBC_MINT]
#define DB_GOLD   db_pal[DBC_GOLD]
#define DB_ROSE   db_pal[DBC_ROSE]
#define DB_BLUE   db_pal[DBC_BLUE]
#define DB_TEAL   db_pal[DBC_TEAL]
#define DB_VIOLET db_pal[DBC_VIOLET]
typedef struct {
    DbBook book;
    DbInfo info;
    DbCanvas *canvas;
    uint16_t *screen;
    DbCached *pic[DB_CARDS+1];
    unsigned age,fx_start,opened,landed;
    bool painted,notice,compare;
    int scroll,target,rise,pressed,drag,drag_x,drag_y;
    int marked,previous_tab,previous_page,grab_y,previous_y,speed;
    unsigned move_at;
    int tx,ty,down_x,down_y;
    bool held,scrolling,track,slid;
    int by_edition[DB_EDITIONS+1];
    int items[DB_20_COUNT];
    int used,n,page,pages,tab,focus,mode,choice,cell,empty,found;
    DbAction action;
    bool dex;
    int fx,slide,phase,moving,moving_id;
    int example,examples,source;
    int bank_tab,bank_page,dex_tab,dex_page;
    const char *message,*hint;
} DbUi;
_Static_assert(sizeof(DbUi)<=25u*1024u,"Bank state budget");
static const char *const db_short[]={
    "ALL","DM 1","DM 2","DM 3","DM 4","DM 5","DM GZ","MH","XROS",
    "PEN 0","PEN 1","PEN 2","PEN 3","PEN 4","PEN 5","PEN 6","PEN 7","PEN GZ","MOD","PEN 8","PEN 9","20TH"
};
/* The old Ver.1 mod stays isolated and accessible under All Versions.
 * Keep retail PenC versions together regardless of their IDs on disk. */
static const int db_order[]={0,1,2,3,4,5,6,7,8,DB_20TH,9,10,11,12,13,14,15,16,DB_PENC8,DB_PENC9,17};
enum { DB_LAST_TAB=sizeof db_order/sizeof *db_order-1 };
_Static_assert(sizeof db_short/sizeof *db_short==DB_EDITIONS+1,"Edition captions");
static bool db_is_pen(unsigned ed){return (ed>=9 && ed<=17) || ed==DB_PENC8 || ed==DB_PENC9;}
static int db_neighbor(const DbUi *v,int dir)
{
    int i=0;
    while(i<=DB_LAST_TAB && db_order[i]!=v->tab)i++;
    int first=v->dex?1:0;
    if(i>DB_LAST_TAB)return db_order[dir>0?first:DB_LAST_TAB];
    i+=dir;
    return db_order[i>DB_LAST_TAB ? first : i<first ? DB_LAST_TAB : i];
}
static int db_col(int cell){return 5+78*(cell%3);}
static int db_row(int cell){return 108+52*(cell/3);}
typedef uint32_t DbWord __attribute__((__may_alias__));
static void db_fill(DbUi *v,int x,int y,int w,int h,uint16_t color)
{
    y+=v->rise;
    if(x<0){w+=x;x=0;}
    if(y<0){h+=y;y=0;}
    if(x+w>DB_W)w=DB_W-x;
    if(y+h>DB_W)h=DB_W-y;
    if(w<=0 || h<=0)return;
    for(int j=0;j<h;j++){
        uint16_t *p=v->screen+DB_W*(y+j)+x;
        if(w>=8){
            int n=w;
            if((uintptr_t)p&2u){*p++=color;n--;}
            uint32_t pair=(uint32_t)color*0x10001u;
            DbWord *dst=(DbWord *)(void *)p;
            for(int i=0;i<n/2;i++)dst[i]=pair;
            if(n&1)p[n-1]=color;
            continue;
        }
        for(int i=0;i<w;i++)p[i]=color;
    }
}
static void db_box(DbUi *v,int x,int y,int w,int h,uint16_t ink)
{
    if(w>=7 && h>=7){
        db_fill(v,x+3,y,w-6,1,ink);
        db_fill(v,x+1,y+1,w-2,2,ink);
        db_fill(v,x,y+3,w,h-6,ink);
        db_fill(v,x+1,y+h-3,w-2,2,ink);
        db_fill(v,x+3,y+h-1,w-6,1,ink);
        return;
    }
    db_fill(v,x+3,y,w-6,h,ink);
    db_fill(v,x+1,y+1,w-2,h-2,ink);
    db_fill(v,x,y+3,w,h-6,ink);
}
static void db_tile(DbUi *v,int x,int y,int w,int h,uint16_t edge,uint16_t fill)
{
    /* Draw only the outline behind the inner box. Large cards used to
     * overwrite the same PSRAM pixels up to six times per frame. */
    if(w>=9 && h>=9){
        for(int side=0;side<2;side++){
            int top=side?y+h-1:y,dir=side?-1:1;
            db_fill(v,x+3,top,w-6,1,edge);
            db_fill(v,x+1,top+dir,w-2,1,edge);
            db_fill(v,x+1,top+2*dir,w-2,1,edge);
            db_fill(v,x,top+3*dir,w,1,edge);
        }
        db_fill(v,x,y+4,1,h-8,edge);
        db_fill(v,x+w-1,y+4,1,h-8,edge);
        db_box(v,x+1,y+1,w-2,h-2,fill);
        return;
    }
    db_box(v,x,y,w,h,edge);
    db_box(v,x+1,y+1,w-2,h-2,fill);
}
static int db_width(const char *s,int scale)
{
    int w=0;
    for(;*s;s++)w+=scale ? font_small[(*s>=32 && *s<=95 ? *s : '?')-32].w*scale : 8;
    return w;
}
static void db_print(DbUi *v,int x,int y,const char *s,int scale,uint16_t ink)
{
    int z=scale?scale:1;
    for(;*s;s++){
        int c=(*s>=32 && *s<=95 ? *s : '?')-32;
        const uint8_t *r=scale ? font_small[c].r : font_menu[c];
        for(int j=0;j<(scale?FONT_SMALL_H:8);j++)
            for(int i=0;i<8;i++)if(r[j]&(128u>>i))db_fill(v,x+i*z,y+j*z,z,z,ink);
        x+=scale?font_small[c].w*scale:8;
    }
}
static void db_center(DbUi *v,int cx,int y,const char *s,int scale,uint16_t ink)
{
    db_print(v,cx-db_width(s,scale)/2,y,s,scale,ink);
}
static void db_spark(DbUi *v,int x,int y,int r,uint16_t c)
{
    db_fill(v,x-r,y,2*r+1,1,c);
    db_fill(v,x,y-r,1,2*r+1,c);
}
static void db_caption(DbUi *v,int x,int y,const char *text,int room,uint16_t ink)
{
    /* Enlarge with whole source pixels. The longest name still fits on one line. */
    int n=(int)strlen(text),advance=n ? room/n : 0;
    if(advance>12)advance=12;
    if(advance<8){db_print(v,x,y+2,text,1,ink);return;}
    for(;*text;text++,x+=advance){
        int c=(*text>=32 && *text<=95 ? *text : '?')-32;
        const uint8_t *glyph=font_menu[c];
        for(int j=0;j<7;j++){
            int top=(j*12+3)/7,bottom=((j+1)*12+3)/7;
            for(int i=0;i<7;i++)if(glyph[j]&(0x80>>i)){
                int left=(i*advance+4)/8,right=((i+1)*advance+4)/8;
                db_fill(v,x+left,y+top,right-left,bottom-top,ink);
            }
        }
    }
}
static void db_sprite(DbUi *v,int which,int cx,int bottom,int size,unsigned tick,int break_up)
{
    const DbCached *pic=v->pic[which];
    if(!pic){db_center(v,cx,bottom-20,"?",2,DB_LABEL);return;}
    unsigned frame=((tick/360u)+(unsigned)which)&1u;
    const uint16_t *p=pic->image.art.frame[frame];
    DbBounds box=pic->bounds[frame];
    if(!box.w || !box.h)return;
    int span=box.w>box.h?box.w:box.h;
    int denom=span<29 ? 29 : span;
    int ow=(box.w*size+denom-1)/denom,oh=(box.h*size+denom-1)/denom;
    uint8_t cols[64];
    if(ow<=0 || ow>64 || oh<=0)return;
    for(int x=0;x<ow;x++)cols[x]=(uint8_t)(box.x+x*box.w/ow);
    int bob=(int)((tick/180u+(unsigned)which)%4u);
    if(bob==3)bob=1;
    for(int y=0;y<oh;y++){
        int sy=box.y+y*box.h/oh;
        const uint16_t *src=p+sy*48;
        int yy=bottom+v->rise-oh+y-bob;
        for(int x=0;x<ow;x++){
            int sx=cols[x];
            uint16_t c=src[sx];
            if(c==0x07e0)continue;
            int dx=cx+x-ow/2,dy=yy;
            if(break_up){
                int key=(sx*13+sy*17+sx*sy)%97;
                if(key<break_up){
                    if(break_up-key>24)continue;
                    dy-=(break_up-key)*2;
                    dx+=(key%7-3)*(break_up-key)/3;
                    c=key&1 ? DB_GOLD : DB_ROSE;
                }
            }
            if((unsigned)dx<DB_W && (unsigned)dy<DB_W)v->screen[dy*DB_W+dx]=c;
        }
    }
}
static bool db_swap_ok(const DbUi *v,int cell)
{
    const int i=v->page*DB_CARDS+cell;
    if(v->dex || (unsigned)cell>=DB_CARDS || i>=v->n || !v->info.ready ||
       v->info.backup.words[0]==DB_EMPTY)return false;
    return v->book.users[v->book.player].slots[v->items[i]].edition==v->info.backup.edition;
}
static void db_button(DbUi *v,int x,int y,int w,int h,const char *label,uint16_t color,bool lit)
{
    db_tile(v,x,y,w,h,lit?color:DB_EDGE,lit?color:DB_FACE);
    db_center(v,x+w/2,y+(h-7)/2,label,(int)strlen(label)*8>w-6?1:0,lit?DB_INK:color);
}
/* Keep names legible without scrolling six independent marquees. Only
 * the narrowest tiles remove a single blank column between glyphs. */
static void db_label(DbUi *v,int cx,int y,const char *name,int room,uint16_t color)
{
    int w=db_width(name,1);
    if((int)strlen(name)*8<=room){db_center(v,cx,y,name,0,color);return;}
    if(w<=room){db_center(v,cx,y,name,1,color);return;}
    int x=cx-(w-(int)strlen(name))/2;
    for(;*name;name++){
        int c=(*name>=32 && *name<=95?*name:'?')-32;
        for(int j=0;j<FONT_SMALL_H;j++)
            for(int i=0;i<8;i++)if(font_small[c].r[j]&(128u>>i))db_fill(v,x+i,y+j,1,1,color);
        x+=font_small[c].w-1;
    }
}
static void db_heading(DbUi *v,int cx,int y,int room,const char *name,uint16_t color)
{
    int len=(int)strlen(name);
    int pitch=len?room/len:0;
    if(pitch>12)pitch=12;
    if(pitch>=8)db_caption(v,cx-pitch*len/2,y,name,room,color);
    else db_label(v,cx,y+2,name,room,color);
}
static void db_brand(DbUi *v,unsigned tick)
{
    char b[16];
    db_fill(v,0,0,240,DB_FILTER,DB_NIGHT);
    db_fill(v,0,DB_FILTER,240,240-DB_FILTER,DB_INK);
    for(int y=DB_FILTER+3;y<DB_FOOT;y+=8)
        for(int x=2;x<240;x+=8)v->screen[y*240+x]=DB_FACE;
    for(int i=0;i<2;i++){
        int x=5+93*i;
        bool active=i==(int)v->dex;
        uint16_t accent=i?DB_GOLD:DB_MINT,ink=active?DB_INK:accent;
        uint16_t fill=active?accent:DB_FACE;
        db_tile(v,x,3,89,31,v->focus==DB_MODE && !active?DB_ICE:fill,fill);
        if(i){
            db_box(v,x+10,11,20,15,ink);
            db_fill(v,x+19,11,2,13,fill);
            for(int j=0;j<2;j++){
                db_fill(v,x+12+11*j,15,5,1,fill);
                db_fill(v,x+12+11*j,19,4,1,fill);
            }
        }else for(int j=0;j<3;j++){
            db_box(v,x+8,11+5*j,16,4,ink);
            db_fill(v,x+18,12+5*j,3,2,(tick/360u)%3u==(unsigned)j?DB_ICE:fill);
        }
        db_caption(v,x+(i?40:32),12,i?"DEX":"BANK",50,ink);
    }
    snprintf(b,sizeof b,"P%u",(unsigned)v->book.player+1);
    db_button(v,191,3,44,31,b,DB_VIOLET,v->focus==DB_PLAYER);
    uint16_t accent=v->dex?DB_GOLD:DB_MINT;
    db_button(v,5,38,37,27,"<",DB_ICE,false);
    db_button(v,198,38,37,27,">",DB_ICE,false);
    db_tile(v,45,38,150,27,v->focus==DB_TABS?DB_ICE:DB_TEAL,v->focus==DB_TABS?DB_TEAL:DB_FACE);
    const char *name=v->tab?dmc_bank_name(v->tab):"ALL VERSIONS";
    db_label(v,115,48,name,130,DB_ICE);
    for(int j=0;j<4;j++)db_fill(v,181+j,50+j,7-2*j,1,accent);
}
static void db_header(DbUi *v,unsigned tick)
{
    char b[36];
    const DbPet *p=&v->info.backup;
    unsigned ed=p->edition;
    uint16_t edge=v->focus==DB_HEAD?DB_GOLD:DB_TEAL;
    if(v->drag>=0 && v->drag<DB_CARDS)edge=DB_MINT;
    db_tile(v,5,68,230,37,edge,DB_FACE);
    if(v->dex){
        snprintf(b,sizeof b,"%02d / %02d",v->found,v->n);
        db_print(v,13,73,b,v->n>99?1:2,DB_GOLD);
        if(v->tab==(int)ed && v->info.has_album)
            db_button(v,116,72,114,29,"IMPORT ALBUM",DB_GOLD,false);
        else{
            snprintf(b,sizeof b,"%d%% FOUND",v->n?100*v->found/v->n:0);
            db_center(v,172,83,b,0,DB_GOLD);
        }
        db_fill(v,14,91,90,6,DB_DARK);
        if(v->n)db_fill(v,14,91,90*v->found/v->n,6,DB_GOLD);
        for(int x=22;x<104;x+=9)db_fill(v,x,91,1,6,DB_FACE);
        return;
    }
    bool filled=v->info.readable && p->words[0]!=DB_EMPTY;
    db_box(v,10,71,39,31,DB_DARK);
    db_fill(v,14,98,31,1,DB_TEAL);
    if(!v->info.readable)db_center(v,29,83,"?",0,DB_LABEL);
    else if(!filled)db_spark(v,29,87,4,DB_TEAL);
    else if(v->fx!=DB_FLIGHT && v->fx!=DB_CROSS && v->drag!=DB_HEAD)
        db_sprite(v,DB_HEAD,29,100,27,tick,0);
    if(ed==DB_20TH)snprintf(b,sizeof b,"20TH  SLOT %u",v->info.slot+1u);
    else snprintf(b,sizeof b,"BACKUP  %s",db_short[ed]);
    db_center(v,102,75,b,1,DB_MINT);
    db_label(v,102,89,filled?db_tile_name(db_species(ed,p->words[0])):"---",99,DB_ICE);
    bool swap=db_swap_ok(v,v->marked);
    const char *state=!v->info.readable ? "NO SAVE" : !v->info.ready ? "GO IDLE" :
        !filled ? "EMPTY" : swap ? "SWAP" : v->empty<0 ? "PICK SLOT" : "DEPOSIT";
    db_button(v,DB_ACTION_X,72,74,29,state,swap?DB_GOLD:DB_MINT,
              v->info.ready && filled && (v->empty>=0 || swap));
}
/* Two separate arcs keep the partners visible even on the shortest swap. */
static void db_arc(DbUi *v,int who,int dest,bool into_bank,bool dual,unsigned tick)
{
    int xx=db_col(dest)+37,yy=db_row(dest)+37;
    int t=v->phase;
    int eased=t*t*(300-2*t)/10000;
    int u=into_bank?eased:100-eased;
    int bow=u*(100-u);
    int x=29+(xx-29)*u/100,y=100+(yy-100)*u/100;
    if(dual){
        x+=(into_bank?1:-1)*bow/(xx<80?115:185);
        y+=(into_bank?-1:1)*bow/(xx<80?320:112);
    }else y-=bow/115;
    uint16_t ink=into_bank?DB_MINT:DB_GOLD;
    static const int sx[]={10,7,0,-7,-10,-7,0,7},sy[]={0,7,10,7,0,-7,-10,-7};
    for(int j=0;j<8;j++){
        int k=(j+t/8)%8,radius=15+bow/220+(t>79?(t-79)/2:0);
        if(t<94 || (j&1))
            db_spark(v,x+sx[k]*radius/10,y-15+sy[k]*radius/10,1+j%2,j%3?ink:DB_ICE);
    }
    db_sprite(v,who,x,y,27+u*5/100+bow/(dual?310:160),tick,0);
}
static void db_cards(DbUi *v,unsigned tick)
{
    char b[24];
    for(int i=0;i<DB_CARDS;i++){
        int slot=v->page*DB_CARDS+i,x=db_col(i),y=db_row(i);
        if(v->fx==DB_SLIDE){
            int r=100-(v->phase*5/4-i*5);
            if(r<0)r=0;
            if(r>100)r=100;
            x+=v->slide*r*r/10000;
        }
        bool selected=i==v->focus || i==v->pressed || (i==v->marked && v->focus==DB_HEAD);
        if(v->drag==DB_HEAD && v->drag_x>=x && v->drag_x<x+DB_TILE_W && v->drag_y>=y && v->drag_y<y+DB_TILE_H)
            selected=slot>=v->n || db_swap_ok(v,i);
        db_tile(v,x,y,DB_TILE_W,DB_TILE_H,selected?DB_GOLD:DB_EDGE,selected?DB_TEAL:DB_FACE);
        if(slot>=v->n){
            db_spark(v,x+37,y+24,4,DB_EDGE);
            db_center(v,x+37,y+37,"EMPTY",1,DB_LABEL);
            continue;
        }
        int key=v->items[slot];
        const DbUser *u=&v->book.users[v->book.player];
        int ed=v->dex?v->tab:u->slots[key].edition;
        int id=v->dex?key:u->slots[key].words[0];
        if(i==v->cell && v->fx>=DB_FLIGHT){ed=v->moving;id=v->moving_id;}
        bool known=!v->dex || (db_found(u,v->tab,key));
        const DbSpecies *mon=db_species(ed,id);
        snprintf(b,sizeof b,"%03d",key+1);
        db_print(v,x+3,y+3,b,1,selected?DB_GOLD:DB_LABEL);
        if(!known){
            db_box(v,x+32,y+15,10,10,DB_LABEL);
            db_box(v,x+34,y+17,6,8,selected?DB_TEAL:DB_FACE);
            db_box(v,x+29,y+21,16,11,DB_LABEL);
            db_fill(v,x+36,y+24,2,5,DB_INK);
        }else{
            if(v->dex || ed==v->info.backup.edition)db_spark(v,x+66,y+6,2,v->dex?DB_GOLD:DB_MINT);
            db_box(v,x+18,y+34,38,4,DB_DARK);
            db_fill(v,x+23,y+37,28,1,selected?DB_GOLD:DB_TEAL);
            if(i!=v->drag && (i!=v->cell || v->fx<DB_FLIGHT))
                db_sprite(v,i,x+37,y+37,32,tick,0);
        }
        if(!v->dex && !v->tab && ed){
            static const char *const code[]={"","D1","D2","D3","D4","D5","DG","MH","XW",
                                             "P0","P1","P2","P3","P4","P5","P6","P7","PG","MD","P8","P9","20"};
            db_print(v,x+3,y+14,code[ed],1,ed==v->info.backup.edition?DB_MINT:DB_LABEL);
        }
        db_label(v,x+37,y+40,db_tile_name(mon),70,!known?DB_LABEL:selected?DB_GOLD:DB_ICE);
    }
    /* Dim only the other cards. Both moving sprites stay legible when
     * crossing an occupied row, without an overlay or an extra framebuffer. */
    if(v->fx>=DB_FLIGHT && v->phase>=9 && v->phase<92){
        for(int i=0;i<DB_CARDS;i++){
            if(i==v->cell)continue;
            int x=db_col(i),y=db_row(i);
            for(int j=0;j<DB_TILE_H;j++){
                uint16_t *row=v->screen+DB_W*(y+j)+x;
                for(int k=0;k<DB_TILE_W;k++)row[k]=(row[k]&0xf7de)>>1;
            }
        }
    }
    if(v->fx==DB_DISSOLVE){
        db_sprite(v,v->cell,db_col(v->cell)+37,db_row(v->cell)+37,32,tick,v->phase*125/100);
    }else if(v->fx==DB_CROSS){
        db_arc(v,v->cell,v->cell,false,true,tick);
        db_arc(v,DB_HEAD,v->cell,true,true,tick);
    }else if(v->fx==DB_FLIGHT){
        db_arc(v,v->action==DB_PUT?DB_HEAD:v->cell,v->cell,v->action==DB_PUT,false,tick);
    }else if(v->drag>=0){
        int x=v->drag_x,y=v->drag_y;
        db_box(v,x-19,y+3,38,5,DB_DARK);
        db_spark(v,x-22,y-23,2,DB_GOLD);
        db_spark(v,x+22,y-31,3,DB_MINT);
        db_sprite(v,v->drag,x,y,46,tick,0);
    }
}
static void db_arrival(DbUi *v,int x,int y,unsigned t,uint16_t color)
{
    for(int i=0;i<4;i++){
        int r=1+(int)((320-t)/110);
        int dx=(int)(14+t/26),dy=(int)(7+t/29);
        db_spark(v,x+(i&1?dx:-dx),y+(i&2?dy:-dy),r,i&1?color:DB_ICE);
    }
}
static void db_footer(DbUi *v,unsigned tick)
{
    char b[32];
    if(v->mode==DB_BROWSE){
        db_fill(v,0,DB_FOOT,240,240-DB_FOOT,DB_DARK);
        if(v->notice && tick-v->landed<1450){
            unsigned t=tick-v->landed;
            uint16_t color=v->action==DB_SWAP?DB_GOLD:v->action==DB_DELETE?DB_ROSE:DB_MINT;
            const char *msg=v->action==DB_SWAP?"SWAP OK":v->action==DB_TAKE?"IN BACKUP":
                               v->action==DB_DELETE?"DELETED":"DEPOSITED";
            db_center(v,40,222,msg,0,color);
            if(t<320){
                if(v->action==DB_PUT || v->action==DB_SWAP)
                    db_arrival(v,db_col(v->cell)+37,db_row(v->cell)+21,t,DB_MINT);
                if(v->action==DB_TAKE || v->action==DB_SWAP)db_arrival(v,29,87,t,DB_GOLD);
            }
        }else{
            if(v->dex)snprintf(b,sizeof b,"%d%% FOUND",v->n?100*v->found/v->n:0);
            else snprintf(b,sizeof b,"%d/%d",v->used,DB_SLOTS);
            db_center(v,40,222,b,0,DB_LABEL);
        }
        if(v->pages>1){
            db_button(v,79,214,35,24,"<",DB_MINT,false);
            snprintf(b,sizeof b,"%d/%d",v->page+1,v->pages);
            db_center(v,132,222,b,1,v->focus==DB_PAGE?DB_GOLD:DB_ICE);
            db_button(v,151,214,35,24,">",DB_MINT,false);
        }else db_center(v,132,222,v->dex?"DIGIDEX":"DIGIMON BANK",1,v->dex?DB_GOLD:DB_MINT);
        db_button(v,189,214,47,24,"BACK",DB_ROSE,false);
        return;
    }
    db_fill(v,0,220,240,20,DB_DARK);
    const char *ok=v->mode==DB_CONFIRM || v->mode==DB_IMPORT?"CONFIRM":
        v->mode==DB_DETAIL || v->mode==DB_MESSAGE?"OK":"SELECT";
    for(int i=0;i<3;i++){
        uint16_t c=i==0 ? DB_BLUE : i==1 ? DB_MINT : DB_ROSE;
        int x=11+i*79;
        db_box(v,x,224,13,12,c);
        db_center(v,x+6,226,i==0?"A":i==1?"B":"C",1,DB_INK);
        db_print(v,x+17,227,i==0?"NEXT":i==1?ok:"BACK",1,DB_ICE);
    }
}
static int db_limit(const DbUi *v)
{
    return (DB_LAST_TAB+1-(int)v->dex-DB_SHOWN)*DB_ROW;
}
static void db_versions(DbUi *v)
{
    char b[40];
    const DbUser *u=&v->book.users[v->book.player];
    uint16_t accent=v->dex?DB_GOLD:DB_MINT;
    db_fill(v,0,0,240,240,DB_INK);
    for(int j=(int)v->dex+v->scroll/DB_ROW;j<=DB_LAST_TAB;j++){
        int ed=db_order[j],y=DB_LIST_TOP+(j-(int)v->dex)*DB_ROW-v->scroll;
        if(y>=DB_BOTTOM)break;
        bool active=ed==v->info.backup.edition,sel=j==v->choice;
        const char *name=ed?dmc_bank_name(ed):"ALL VERSIONS";
        if(db_is_pen(ed) && ed!=17)name+=2;
        db_tile(v,7,y+1,218,40,sel?accent:DB_EDGE,sel?DB_TEAL:DB_FACE);
        uint16_t group=ed==0?DB_MINT:db_is_pen(ed)?DB_VIOLET:DB_BLUE;
        db_box(v,12,y+6,40,30,sel?accent:DB_INK);
        db_center(v,32,y+17,db_short[ed],strlen(db_short[ed])<=4?0:1,sel?DB_DARK:group);
        db_caption(v,59,y+7,name,161,DB_ICE);
        if(v->dex){
            int found=0;
            for(unsigned part=0;part<db_parts(ed);part++)found+=__builtin_popcountll(u->dex[ed-1+part]);
            snprintf(b,sizeof b,"%02d / %02u FOUND",found,dmc_bank_count(ed));
        }else snprintf(b,sizeof b,"%03d SAVED",ed?v->by_edition[ed]:v->used);
        db_print(v,59,y+25,b,0,sel?accent:DB_LABEL);
        if(active){
            db_box(v,180,y+22,39,14,DB_GOLD);
            db_center(v,199,y+25,"ROM",0,DB_DARK);
        }
    }
    db_fill(v,229,DB_LIST_TOP+2,5,168,DB_EDGE);
    int thumb=168*DB_SHOWN/(DB_LAST_TAB+1-(int)v->dex);
    db_box(v,228,DB_LIST_TOP+2+(168-thumb)*v->scroll/db_limit(v),7,thumb,accent);
    db_fill(v,0,0,240,DB_LIST_TOP,DB_NIGHT);
    db_caption(v,12,11,v->dex?"DIGIDEX":"ALL VERSIONS",155,accent);
    db_button(v,193,4,40,26,"X",DB_ROSE,false);
    db_fill(v,0,DB_BOTTOM,240,220-DB_BOTTOM,DB_INK);
    db_center(v,120,210,"DRAG TO SCROLL   /   TAP TO OPEN",1,DB_LABEL);
}

/* All numbers below are read from a stored partner, never the live RAM.
 * Indices are relative to DbPet.words, not to the enclosing save. Xros has
 * consecutive battle counters. PenC Godzilla adds a word before the flags. */
typedef struct {
    unsigned age,weight,dp,battles,wins;
    bool has_weight;
} DbStats;
static DbStats db_stats(const DbPet *p)
{
    unsigned ed=p->edition;
    bool xros=ed==8,pen=db_is_pen(ed);
    unsigned ofs=xros || ed==17?1:0;
    /* The numbered Pendulums have DP at word 4. The other layouts
     * (including Pendulum Godzilla) show word 5 on the energy screen. */
    unsigned dp=pen && ed!=17?4:5;
    unsigned battles=pen?5+ofs:6;
    unsigned wins=xros?7:pen?7+ofs:8;
    return (DbStats){p->words[2+ofs],p->words[3+ofs],p->words[dp],
                     p->words[battles],p->words[wins],ed!=7};
}
static void db_number(DbUi *v,int x,int y,const char *label,unsigned value,
                      const char *suffix,bool valid,uint16_t color)
{
    char b[24];
    if(valid)snprintf(b,sizeof b,"%u%s",value,suffix);
    else snprintf(b,sizeof b,"--");
    db_box(v,x,y,74,28,DB_FACE);
    db_center(v,x+37,y+3,label,1,DB_LABEL);
    db_center(v,x+37,y+12,b,db_width(b,2)<=70?2:0,valid?color:DB_LABEL);
}
static void db_numbers(DbUi *v,const DbPet *p,const DbSpecies *mon,unsigned elapsed)
{
    DbStats s=db_stats(p);
    bool record=s.wins<=s.battles && s.battles!=0xffffu;
    unsigned pct=record && s.battles?100u*s.wins/s.battles:0;
    db_number(v,5,94,"AGE",s.age," YR",s.age!=0xffffu,DB_ICE);
    if(s.has_weight)db_number(v,83,94,"WEIGHT",s.weight," G",s.weight!=0xffffu,DB_ICE);
    else db_number(v,83,94,"BASE POWER",mon->power,"",mon->power!=0,DB_ICE);
    db_number(v,161,94,"DP",s.dp,"",s.dp!=0xffffu,DB_BLUE);
    db_number(v,5,125,"BATTLES",s.battles,"",s.battles!=0xffffu,DB_ICE);
    db_number(v,83,125,"WINS",s.wins,"",s.wins!=0xffffu,DB_MINT);
    db_number(v,161,125,"LOSSES",record?s.battles-s.wins:0,"",record,DB_ROSE);
    db_print(v,9,161,"WIN RATE",1,DB_LABEL);
    db_box(v,66,161,121,7,DB_FACE);
    unsigned bar=pct*119/100;
    if(elapsed<250)bar=bar*elapsed/250;
    if(bar)db_fill(v,67,162,(int)bar,5,DB_MINT);
    for(int i=1;i<10;i++)db_fill(v,66+12*i,162,1,5,DB_INK);
    char b[12];
    if(record && s.battles)snprintf(b,sizeof b,"%u%%",pct);
    else snprintf(b,sizeof b,"--");
    db_center(v,212,161,b,0,DB_GOLD);
}
static void db_swap_buttons(DbUi *v)
{
    db_button(v,5,177,71,38,"SWAP",DB_GOLD,v->choice==0);
    db_button(v,79,177,82,38,v->empty>=0?"NEW SLOT":"FULL",v->empty>=0?DB_MINT:DB_LABEL,v->choice==1);
    db_button(v,164,177,71,38,"DELETE",DB_ROSE,v->choice==2);
}
static void db_profile(DbUi *v,unsigned tick)
{
    const DbUser *u=v->book.users+v->book.player;
    bool dex=v->mode==DB_DETAIL,head=v->mode==DB_BACKUP;
    int key=head?-1:v->items[v->page*DB_CARDS+v->cell];
    int source=head?DB_SLOTS:dex?v->source:key;
    const DbPet *p=source==DB_SLOTS?&v->info.backup:source<0?NULL:u->slots+source;
    unsigned ed=dex?(unsigned)v->tab:p->edition;
    unsigned id=dex?(unsigned)key:p->words[0];
    const DbSpecies *mon=db_species(ed,id);
    bool found=!dex || (db_found(u,ed,id));
    unsigned elapsed=tick-v->opened;
    uint16_t accent=dex?DB_GOLD:DB_MINT;
    char b[48];
    db_fill(v,0,0,240,240,DB_INK);
    db_fill(v,0,0,240,37,DB_NIGHT);
    db_heading(v,99,6,186,mon->name,DB_ICE);
    if(source==DB_SLOTS)snprintf(b,sizeof b,"%s  /  ROM BACKUP",db_short[ed]);
    else if(source>=0)snprintf(b,sizeof b,"%s  /  P%u   SLOT %03d",db_short[ed],(unsigned)v->book.player+1,source+1);
    else snprintf(b,sizeof b,"%s  /  DEX %02u",db_short[ed],id+1);
    db_center(v,99,24,b,1,accent);
    db_button(v,196,3,39,31,"X",DB_ROSE,false);
    db_tile(v,5,40,63,51,DB_TEAL,DB_DARK);
    db_box(v,14,84,45,4,DB_TEAL);
    if(found){
        int lift=elapsed>=160?0:(int)((160-elapsed)*(160-elapsed)/3300);
        db_sprite(v,head?DB_HEAD:v->cell,36,86-lift,44-lift,tick,0);
        db_spark(v,13,48,(int)(tick/180%3)+1,accent);
        db_spark(v,59,77,3-(int)(tick/180%3),DB_VIOLET);
    }else db_center(v,36,59,"?",2,DB_LABEL);
    static const char *const stage[]={"MOD","I","II","III","IV","V","VI","VI+"};
    static const char *const type[]={"FREE","VIRUS","DATA","VACCINE"};
    if(mon->stage)snprintf(b,sizeof b,"STAGE %s",stage[mon->stage]);
    else snprintf(b,sizeof b,"MOD");
    db_box(v,72,40,81,22,DB_FACE);
    db_center(v,112,47,b,0,DB_ICE);
    db_box(v,156,40,79,22,DB_FACE);
    db_center(v,195,47,ed==7?"HUNTER":ed==DB_MOD?"MOD":type[mon->attribute],0,
              mon->attribute==1?DB_ROSE:mon->attribute==2?DB_BLUE:DB_MINT);
    db_box(v,72,65,163,26,DB_NIGHT);
    if(mon->power && (ed!=7 || !p)){
        db_print(v,80,74,"BASE POWER",0,DB_LABEL);
        snprintf(b,sizeof b,"%u",(unsigned)mon->power);
        db_center(v,205,71,b,2,DB_GOLD);
    }else db_label(v,153,74,dmc_bank_name(ed),155,DB_ICE);
    if(p)db_numbers(v,p,mon,elapsed);
    else{
        db_tile(v,5,96,230,73,DB_EDGE,DB_NIGHT);
        db_heading(v,120,108,208,found?"DISCOVERED":"LOCKED",found?DB_GOLD:DB_LABEL);
        db_center(v,120,131,found?"NO STORED PARTNER":"NOT DISCOVERED YET",0,DB_ICE);
        db_center(v,120,149,found?"STATS NEED A BANK SLOT OR BACKUP":"RAISE THIS PARTNER TO UNLOCK",1,DB_LABEL);
    }
    if(dex){
        if(v->examples>1){
            db_button(v,5,177,72,38,"< PREV",DB_MINT,false);
            snprintf(b,sizeof b,"%d/%d",v->example+1,v->examples);
            db_center(v,120,193,b,0,DB_GOLD);
            db_button(v,163,177,72,38,"NEXT >",DB_MINT,false);
        }else db_button(v,5,177,230,38,"BACK TO DEX",DB_GOLD,false);
    }else if(head){
        db_button(v,5,177,107,38,"BACK",DB_ICE,false);
        db_button(v,116,177,119,38,db_swap_ok(v,v->marked)?"SWAP":"DEPOSIT",DB_MINT,true);
    }else if(db_swap_ok(v,v->cell))db_swap_buttons(v);
    else{
        bool match=ed==v->info.backup.edition;
        db_button(v,5,177,125,38,match?"TO BACKUP":"OTHER VERSION",
                  match?DB_MINT:DB_LABEL,v->choice==0 && match);
        db_button(v,134,177,101,38,"DELETE",DB_ROSE,v->choice==1);
    }
}

/* Delete confirmation is on the opposite side from the initial delete key.
 * Tapping the same spot twice on a touch panel cannot erase a partner. */
static void db_actions(DbUi *v,const char *yes,uint16_t color)
{
    bool del=v->mode==DB_CONFIRM && v->action==DB_DELETE;
    db_button(v,del?122:15,151,103,40,"CANCEL",DB_ICE,false);
    db_button(v,del?15:122,151,103,40,yes,color,true);
}
static void db_pair(DbUi *v,unsigned tick,int index)
{
    const DbPet *p=&v->book.users[v->book.player].slots[index];
    char b[32];
    bool prompt=v->mode==DB_PICK;
    if(prompt){
        db_fill(v,0,0,240,240,DB_INK);
        db_fill(v,0,0,240,37,DB_NIGHT);
        db_heading(v,99,12,184,"SWAP PARTNERS?",DB_GOLD);
        db_button(v,196,3,39,31,"X",DB_ROSE,false);
        db_center(v,120,44,dmc_bank_name(p->edition),1,DB_MINT);
    }else db_heading(v,106,32,164,"CONFIRM SWAP?",DB_GOLD);
    for(int i=0;i<2;i++){
        int x=i?175:65;
        uint16_t ink=i?DB_GOLD:DB_MINT;
        db_box(v,x-43,58,86,66,DB_DARK);
        if(i)snprintf(b,sizeof b,"SLOT %03d",index+1);
        else snprintf(b,sizeof b,"BACKUP");
        db_center(v,x,63,b,0,ink);
        db_fill(v,x-23,120,46,1,ink);
        db_sprite(v,i?v->cell:DB_HEAD,x,119,45,tick,0);
        const DbPet *pet=i?p:&v->info.backup;
        db_label(v,x,131,db_tile_name(db_species(pet->edition,pet->words[0])),100,DB_ICE);
        int dir=i?-1:1,y=86+i*13,dx=(int)(tick/90%5)-2;
        db_fill(v,111+dir*dx,y,19,2,ink);
        for(int j=0;j<6;j++)db_fill(v,119+dir*(9-j+dx),y-j,2,2+2*j,ink);
    }
    if(prompt){
        db_center(v,120,155,"ACTIVE PARTNER UNCHANGED",1,DB_LABEL);
        db_swap_buttons(v);
    }else db_actions(v,"SWAP",DB_GOLD);
}
static void db_dialog(DbUi *v,unsigned tick)
{
    char b[40];
    for(int i=0;i<220*240;i++)v->screen[i]=(v->screen[i]&0xe79c)>>2;
    bool del=v->mode==DB_CONFIRM && v->action==DB_DELETE;
    bool pair=v->mode==DB_CONFIRM && v->action==DB_SWAP;
    uint16_t accent=del?DB_ROSE:pair?DB_GOLD:DB_MINT;
    unsigned elapsed=tick-v->opened;
    v->rise=elapsed<140 ? (int)((140-elapsed)*(140-elapsed)/2300) : 0;
    db_box(v,9,23,226,184,DB_DARK);
    db_tile(v,7,20,226,184,accent,DB_NIGHT);
    db_button(v,191,24,37,30,"X",DB_ROSE,false);
    if(v->mode==DB_PROFILES){
        db_heading(v,104,33,166,"SELECT PLAYER",DB_MINT);
        for(int i=0;i<DB_USERS;i++){
            int n=0;
            for(int j=0;j<DB_SLOTS;j++)n+=v->book.users[i].slots[j].edition!=0;
            snprintf(b,sizeof b,"P%d   %03d SAVED",i+1,n);
            db_button(v,17,57+33*i,206,30,b,DB_MINT,i==v->choice);
        }
        db_center(v,120,190,"SEPARATE BANK AND DIGIDEX",1,DB_LABEL);
    }else if(v->mode==DB_MESSAGE || v->mode==DB_IMPORT){
        db_center(v,120,59,v->mode==DB_IMPORT?"ALBUM":"BANK",2,accent);
        db_center(v,120,93,v->message,0,DB_ICE);
        db_label(v,120,117,v->hint,202,DB_LABEL);
        if(v->mode==DB_IMPORT)db_actions(v,"IMPORT",DB_GOLD);
        else db_button(v,43,151,154,40,"OK",DB_MINT,true);
    }else{
        int index=v->items[v->page*DB_CARDS+v->cell];
        if(pair)db_pair(v,tick,index);
        else{
            bool put=v->action==DB_PUT;
            const DbPet *p=put?&v->info.backup:&v->book.users[v->book.player].slots[index];
            const DbSpecies *mon=db_species(p->edition,p->words[0]);
            db_center(v,104,35,del?"DELETE THIS SLOT?":put?"MOVE TO BANK?":"MOVE TO ROM BACKUP?",0,accent);
            db_box(v,85,53,70,56,DB_DARK);
            db_sprite(v,put?DB_HEAD:v->cell,120,106,49,tick,0);
            db_center(v,48,76,db_short[p->edition],0,DB_LABEL);
            db_center(v,192,70,"SLOT",1,DB_LABEL);
            snprintf(b,sizeof b,"%03d",index+1);
            db_center(v,192,83,b,0,DB_ICE);
            db_heading(v,120,114,206,mon->name,DB_ICE);
            db_center(v,120,134,del?"PERMANENT - DEX KEPT":"ACTIVE PARTNER UNCHANGED",1,DB_LABEL);
            db_actions(v,del?"DELETE":put?"DEPOSIT":"WITHDRAW",accent);
        }
    }
    v->rise=0;
}
static void db_draw(DbUi *v,unsigned tick)
{
    if(v->mode==DB_VERSIONS)db_versions(v);
    else if(v->mode==DB_PICK && v->compare)db_pair(v,tick,v->items[v->page*DB_CARDS+v->cell]);
    else if(v->mode==DB_PICK || v->mode==DB_DETAIL || v->mode==DB_BACKUP)db_profile(v,tick);
    else{
        db_brand(v,tick);
        db_header(v,tick);
        db_cards(v,tick);
        if(v->mode!=DB_BROWSE)db_dialog(v,tick);
    }
    db_footer(v,tick);
}
