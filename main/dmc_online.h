// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>
#include "dmc.h"

/* No wall-clock time is charged to the guest during a network wait.  Only
 * the native contact records cross the wire.  ROM code generates all of them. */
typedef struct {
    Dmc *guest;
    uint8_t mode,turn;
    bool started,first,done;
    uint8_t jogress_group;
} DcBattle;

// Wire opcodes in the cartridge's contact record, distinct from room codes.
// PenC battle and Jogress share a signature. The pair negotiates two or four Jogress turns.
static inline unsigned dc_opcode(uint8_t mode)
{
    if(dmc_word_port(mode))return 0x30;
    switch(mode){
    case DMC_PORT_COLOR:return 0;
    case DMC_PORT_PEN:return 0x10;
    case DMC_PORT_JOGRES:return 0x14;
    case DMC_PORT_XROS:return 0x20;
    default:return 0xff;
    }
}
static inline unsigned dc_records(uint8_t mode)
{
    if(dmc_word_port(mode) && mode!=DMC_PORT_OTHER)return 20;
    return mode==DMC_PORT_JOGRES?2:4;
}
static inline unsigned dc_net_count(const DcBattle *b)
{
    return b->jogress_group?4:dc_records(b->mode);
}
static inline bool dc_net_port(DmcPins p)
{
    return p.ready && !p.driving && dc_opcode(p.service)!=0xff;
}
/* A alone is idle at BATTLE. Also support units with no touch controller.
 * Never consume an ordinary game key or use the local B as a shortcut. */
static inline bool dc_net_hold(int64_t *since,bool available,uint8_t keys,int64_t now)
{
    if(!available || keys!=1)*since=0;
    else if(!*since)*since=now;
    return *since && now-*since>=800000;
}
static inline bool dc_net_ready(DcBattle *b)
{
    for (unsigned i=0;i<64;i++) {
        DmcPins p=dmc_pins(b->guest);
        if (p.ready) return dc_net_port(p) && p.service==b->mode;
        if (p.driving || (p.service && p.service!=b->mode) || !dmc_step(b->guest,1000,0)) return false;
    }
    return false;
}
static inline bool dc_net_turn(DcBattle *b,uint8_t frame[DMC_PACKET])
{
    bool driving=false;
    for (unsigned i=0;i<750;i++) {
        uint8_t keys=b->turn==0 && i<100 ? 2 : 0;
        if (!dmc_step(b->guest,1000,keys)) return false;
        bool tx=dmc_pins(b->guest).driving;
        if (driving && !tx) return dmc_contact_read(b->guest,b->mode,frame);
        driving=tx;
    }
    return false;
}
static inline bool dc_net_record(DcBattle *b,const uint8_t *p)
{
    if(p[4]!=b->turn+dc_opcode(b->mode) || p[5])return false;
    // 0x14/15 carry the native edition in word 3. Only two matching
    // extended groups request 0x16/17. The original trio and cross-group
    // links finish after 0x15. Never substitute a character or edition.
    if(b->mode==DMC_PORT_JOGRES && b->turn<2){
        uint8_t group=p[7] || p[6]<3 ? 0 : p[6]<6 ? 1 : 2;
        if(!b->turn)b->jogress_group=group;
        else if(b->jogress_group!=group)b->jogress_group=0;
    }
    return true;
}
/* Read a single whole text message. Return -1 on bad order/data, 0 when
 * waiting for the next message, or the number of bytes to send. */
static inline int dc_net_step(DcBattle *b,const char *msg,int n,char out[34])
{
    static const char hex[]="0123456789abcdef";
    uint8_t data[DMC_PACKET];
    if (b->done || dc_opcode(b->mode)==0xff) return -1;
    if (!b->started) {
        if (n!=1 || (*msg!='S' && *msg!='W') || !dc_net_ready(b)) return -1;
        b->started=true;
        b->first=*msg=='S';
        if(!b->first)return 0;
    } else if(b->turn==dc_net_count(b)) {
        if(n!=1 || *msg!='K')return -1;
        b->done=true;
        return 0;
    } else {
        if(n!=33 || *msg!='F' || b->first==(b->turn%2==0))return -1;
        for (int i=0;i<DMC_PACKET;i++) {
            const char *hi=strchr(hex,msg[i*2+1]),*lo=strchr(hex,msg[i*2+2]);
            if (!hi || !lo || !*hi || !*lo)return -1;
            data[i]=(uint8_t)((hi-hex)*16+(lo-hex));
        }
        if (!dc_net_record(b,data) || !dc_net_ready(b) ||
            !dmc_contact_write(b->guest,b->mode,data))return -1;
        if (++b->turn==dc_net_count(b)) {
            /* Finish the receive interrupt, then give the first animation
             * frame and all following timing back to the normal worker. */
            for(unsigned i=0;i<64;i++){
                if(!dmc_step(b->guest,1000,0))return -1;
                DmcPins state=dmc_pins(b->guest);
                if(state.driving)return -1;
                if(!state.service){out[0]='A';return 1;}
            }
            return -1;
        }
    }
    if (!dc_net_turn(b,data) || !dc_net_record(b,data))return -1;
    out[0]='F';
    for (int i=0;i<DMC_PACKET;i++) {
        out[1+2*i]=hex[data[i]>>4];
        out[2+2*i]=hex[data[i]&15];
    }
    b->turn++;
    return 33;
}
/* Layout uses the same 160x160 virtual panel coordinates on both boards. */
static inline int dc_net_hit(bool pad,int x,int y)
{
    if (x<0 || x>=160 || y>=160)return -1;
    if(!pad)return y>=29 && y<78 ? 0 : y>=83 && y<132 ? 1 : -1;
    if(y<28)return -1;
    return ((y-28)/33)*3+(x*3)/160;
}
static inline int dc_net_digit(int slot)
{
    return slot==10 ? 0 : (slot>=0 && slot<9 ? slot+1 : -1);
}
