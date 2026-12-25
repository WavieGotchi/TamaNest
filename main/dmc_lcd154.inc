/* SPDX-License-Identifier: GPL-3.0-or-later
 * LCD 1.54 only. The 96x96 guest is centred in a 240x240 viewport. */
_Static_assert(BSP_LCD_PHYS_H_RES==240 && BSP_LCD_PHYS_V_RES==240,"DMC LCD geometry");

/* Keep channel carries separate when summing four RGB565 samples. Round
 * once, exactly as the virtual panel's avg4 does, then put red on the wire. */
static inline uint32_t dc_lcd_pack(uint16_t p)
{
    return (p&0xf81fu)|((uint32_t)(p&0x07e0u)<<16);
}
static inline uint16_t dc_lcd_mean(uint32_t sum)
{
    uint32_t v=(sum+0x00401002u)>>2;
    return (uint16_t)((v&0xf81fu)|((v>>16)&0x07e0u));
}
/* At 4x each source pixel becomes a physical 2x2 cell. At 2x it is one
 * pixel. Do not build a virtual 480x480 intermediate in either case. */
static void dc_lcd_even(uint16_t *out,int x,int y,int w,int h,int z,int fx)
{
    const int scale=z/2;
    x/=scale;
    for(int stop=y+h;y<stop;){
        const uint16_t *src=s_shown[y/scale]+x;
        if(scale==1){
            for(int i=0;i<w;i++){
                DcCell c=dc_cell(src[i],z,fx);
                uint16_t p=fx==FX_OFF?c.a:dc_lcd_mean(dc_lcd_pack(c.a)+dc_lcd_pack(c.b)+
                                                     dc_lcd_pack(c.c)+dc_lcd_pack(c.d));
                out[i]=__builtin_bswap16(p);
            }
            y++;out+=w;
            continue;
        }
        const int n=(!(y&1) && y+1<stop)?2:1;
        DcWord *dst=(DcWord *)(void *)out;
        uint32_t top=0,bottom=0;
        for(int i=0;i<w/2;i++){
            if(!i || src[i]!=src[i-1]){
                DcCell c=dc_cell(src[i],z,fx);
                if(fx==FX_GRID){
                    /* A one-pixel grid line covers half of an edge and
                     * three quarters of the bottom-right sample. */
                    uint32_t p=dc_lcd_pack(c.a),d=dc_lcd_pack(c.d);
                    c.b=c.c=dc_lcd_mean(2*(p+d));
                    c.d=dc_lcd_mean(p+3*d);
                }
                top=dc_pair(c.a,c.b);
                bottom=dc_pair(c.c,c.d);
            }
            dst[i]=(y&1)?bottom:top;
            if(n==2)dst[w/2+i]=bottom;
        }
        y+=n;out+=n*w;
    }
}

/* At odd zoom a physical pixel can straddle two guest cells on both
 * axes. Store horizontal sums for just one pair of guest rows. */
typedef struct { DcWord line[4][BSP_LCD_PHYS_H_RES]; } DcLcdSums;
_Static_assert(sizeof(DcLcdSums)<=STRIP_BYTES,"DMC LCD row scratch");
static inline void dc_lcd_half(DcWord *dst,int z,bool grid,
                               uint16_t a,uint16_t b,uint16_t c,uint16_t d)
{
    uint32_t l=dc_lcd_pack(a),r=dc_lcd_pack(b),u=dc_lcd_pack(c),v=dc_lcd_pack(d);
    dst[0]=l+l;
    if(z==3){
        dst[1]=r+u;dst[2]=u+v;
    }else{
        dst[1]=grid?l+l:l+r;dst[2]=r+u;dst[3]=u+u;dst[4]=grid?u+v:v+v;
    }
}
static void dc_lcd_odd(uint16_t *out,int x,int y,int w,int h,int z,int fx)
{
    const bool grid=fx==FX_GRID,split_y=grid || fx==FX_MATRIX;
    const int split=grid?z-1:(z+1)/2;
    DcLcdSums *s=(DcLcdSums *)(void *)s_strip;
    x=2*(x/z);
    for(int stop=y+h;y<stop;){
        int sy=2*(y/z);
        for(int j=0;j<2;j++){
            const uint16_t *src=s_shown[sy+j]+x;
            DcWord *upper=s->line[2*j],*lower=s->line[2*j+1];
            for(int i=0;i<w;i+=z,src+=2){
                if(z==1){
                    upper[i]=dc_lcd_pack(dc_tint(src[0]))+dc_lcd_pack(dc_tint(src[1]));
                    continue;
                }
                DcCell a=dc_cell(src[0],z,fx);
                DcCell b=src[0]==src[1]?a:dc_cell(src[1],z,fx);
                dc_lcd_half(upper+i,z,grid,a.a,a.b,b.a,b.b);
                if(split_y)dc_lcd_half(lower+i,z,grid,a.c,a.d,b.c,b.d);
            }
        }
        for(int j=y%z;j<z && y<stop;j++,y++,out+=w){
            int a=j*2,b=a+1;
            const DcWord *p=s->line[2*(a>=z)+(split_y && a%z>=split)];
            const DcWord *q=s->line[2*(b>=z)+(split_y && b%z>=split)];
            for(int i=0;i<w;i++)out[i]=__builtin_bswap16(dc_lcd_mean(p[i]+q[i]));
        }
    }
}
static void dc_lcd_strip(const void *ctx,uint16_t *out,int x,int y,int w,int h)
{
    const int z=*(const int *)ctx,fx=z>1?dc_effect:FX_OFF;
    x-=(SCR_W-DMC_WIDTH*z)/4;
    y-=(SCR_H-DMC_HEIGHT*z)/4;
    if(z&1)dc_lcd_odd(out,x,y,w,h,z,fx);
    else dc_lcd_even(out,x,y,w,h,z,fx);
}
static bool dc_flush(const DcRegion *windows,unsigned count)
{
    const int z=dc_zoom,x=(SCR_W-DMC_WIDTH*z)/4,y=(SCR_H-DMC_HEIGHT*z)/4;
    bsp_lcd_rect_t areas[DC_MAX_WINDOWS];
    for(unsigned i=0;i<count;i++){
        const DcRegion r=windows[i];
        areas[i]=(bsp_lcd_rect_t){x+r.l*z/2,y+r.t*z/2,x+r.r*z/2,y+r.b*z/2};
    }
    if(bsp_lcd_present_strips(areas,count,dc_lcd_strip,&z))return true;
    const bsp_lcd_rect_t full={x,y,x+DMC_WIDTH*z/2,y+DMC_HEIGHT*z/2};
    return bsp_lcd_present_strips(&full,1,dc_lcd_strip,&z);
}
