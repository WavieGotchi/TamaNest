// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "dmc.h"

/* 4x2 guest cells give both panels even horizontal bounds at every zoom.
 * Keep coordinates in the original 96x96 image until the display handoff. */
enum { DC_MAX_WINDOWS=32 };
#if CONFIG_TAMANEST_BOARD_LCD154
enum { DC_WINDOW_COST=128 };
#else
/* A new QSPI window costs more than filling a short gap. */
enum { DC_WINDOW_COST=192 };
#endif
_Static_assert(DMC_WIDTH==96 && DMC_HEIGHT==96,"DMC damage mask geometry");
typedef struct {uint8_t l,t,r,b;} DcRegion;
typedef struct {
    uint32_t mask[DMC_HEIGHT/2];
#if !CONFIG_TAMANEST_BOARD_LCD154
    uint32_t left[DMC_HEIGHT/2],right[DMC_HEIGHT/2];
#endif
    unsigned cost[DMC_HEIGHT/2+1];
    uint8_t span[DMC_HEIGHT/2];
} DcDamage;
typedef uint32_t DcWord __attribute__((__may_alias__));

static inline DcRegion dc_union(DcRegion a,DcRegion b){
    a.l=a.l<b.l?a.l:b.l;
    a.r=a.r>b.r?a.r:b.r;
    a.b=b.b;
    return a;
}
static inline int dc_area(DcRegion a){return (a.r-a.l)*(a.b-a.t);}

/* Price a band in 2x2 display units. A four-column group maps to
 * 2*z units across on either board. Bridge gaps cheaper than opening another window.
 * The first pass only prices candidates, the second emits the winners. */
static unsigned dc_band(uint32_t mask,int top,int h,int z,DcRegion *out,unsigned *count)
{
    const int block=h*z*z;
    unsigned cost=0;
    while(mask){
        int start=__builtin_ctz(mask),end=start;
        do{
            int i=__builtin_ctz(mask);
            if((i-end)*block>DC_WINDOW_COST)break;
            end=i+__builtin_ctz(~(mask>>i));
            mask&=~((1u<<end)-1u);
        }while(mask);
        cost+=DC_WINDOW_COST+(end-start)*block;
        if(!out)continue;
        DcRegion r={start*4,top,end*4,top+h};
        int hit=-1,budget=4*DC_WINDOW_COST;
        for(unsigned i=0;i<*count;i++){
            DcRegion a=out[i];
            if(a.b>top || a.b+2<top)continue;
            int extra=(dc_area(dc_union(a,r))-dc_area(a)-dc_area(r))*z*z;
            if(extra<=budget){budget=extra;hit=(int)i;}
        }
        if(hit>=0)out[hit]=dc_union(out[hit],r);
        else if(*count<DC_MAX_WINDOWS)out[(*count)++]=r;
        else return 0;
    }
    return cost;
}

/* Scroll the pet and incoming clock digits independently. Look ahead at
 * most eight row pairs. Keep the small plan in the existing UI strip,
 * which is free again before the first DMA fill. */
static unsigned dc_windows(DcDamage *p,DcRegion *out,int z)
{
    int top=DMC_HEIGHT/2,end=0;
    uint32_t all=0;
    for(int y=0;y<DMC_HEIGHT/2;y++){
        uint32_t mask=p->mask[y];
        if(!mask)continue;
        if(!all)top=y;
        end=y+1;
        all|=mask;
    }
    if(!all)return 0;
    DcRegion bounds={4*__builtin_ctz(all),2*top,4*(32-__builtin_clz(all)),2*end};
    unsigned whole=(unsigned)dc_area(bounds)*z*z/4;
    out[0]=bounds;
    if(whole<=DC_WINDOW_COST)return 1;
#if !CONFIG_TAMANEST_BOARD_LCD154
    /* Prefer a single short transfer at small zooms. */
    if(z<=2 && whole<=1024)return 1;
#endif
    p->cost[end]=0;
    for(int y=end-1;y>=top;y--){
        p->span[y]=1;
        if(!p->mask[y]){p->cost[y]=p->cost[y+1];continue;}
        p->cost[y]=UINT32_MAX;
        uint32_t mask=0;
        for(int j=y;j<y+8 && j<end;j++){
            mask|=p->mask[j];
            if(!p->mask[j])continue;
            unsigned c=p->cost[j+1]+dc_band(mask,2*y,2*(j-y+1),z,NULL,NULL);
            if(c<p->cost[y]){p->cost[y]=c;p->span[y]=j-y+1;}
        }
    }
    if(p->cost[top]>=whole+DC_WINDOW_COST)return 1;
    unsigned count=0;
    for(int y=top;y<end;y+=p->span[y]){
        if(!p->mask[y])continue;
        uint32_t mask=0;
        for(int j=y;j<y+p->span[y];j++)mask|=p->mask[j];
        if(!dc_band(mask,2*y,2*p->span[y],z,out,&count)){
            /* Over budget on a fragmented frame. Send the bounds once. */
            out[0]=bounds;
            return 1;
        }
    }
    return count;
}

#if !CONFIG_TAMANEST_BOARD_LCD154
/* QSPI can address half of a four-column cell. Trim only pairs proven
 * unchanged across the entire window. All endpoints remain even. */
static void dc_trim(const DcDamage *p,DcRegion *windows,unsigned count)
{
    for(unsigned i=0;i<count;i++){
        DcRegion *r=windows+i;
        uint32_t l=0,h=0;
        for(int y=r->t/2;y<r->b/2;y++){
            l|=p->left[y];
            h|=p->right[y];
        }
        if(!(l&(1u<<(r->l/4))))r->l+=2;
        if(!(h&(1u<<((r->r-1)/4))))r->r-=2;
    }
}
#endif
