/* Friends E9B7AB38: byte-level virtual RF transport, CPU-owner only.
 * Included by t7_memory.c after the native I/O definitions. No save writes.
 * ROM: bank 0 A759 parser, A5EA/A6A0 byte-completion handlers.
 * Synthetic partner; not a physical RF driver or an official kiosk catalogue. */
#ifndef TN_FRIENDS_BUMP22_H
#define TN_FRIENDS_BUMP22_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "friends_v8_native.h"
#include "friends_v8_model.h"
#include "friends_v8_reward.h"
#include "tn_t7_port.h"
#include "t7_eeprom.h"
static struct {
    uint64_t now,deadline,next;
    uint8_t mode,packet,at,len,id0,id1,jewel,bytes[32];
    bool paused,selected,gate_enabled,gate_pending,gate_cancel,auto_start,auto_inflight;
    uint8_t auto_main,auto_sub,auto_friendship;
    uint8_t available,marriage_roll,marriage_baby;bool marriage_negotiated;
    uint8_t cancel_main,cancel_sub;
    bool sent_text_complete, sent_text_acked;
    uint8_t sent_text[24];
    uint8_t name[8],character,flags,operation,extra[24],extra_len;
} tn_fb;
/* Return exact complementary opcode by guest main/substate. */
static unsigned tn_fv8_op(void){
    if(!g_t7_static_off)return 0;
    unsigned m=g_wram[0x24];
    if(g_wram[0x22]==8)switch(m){
        case 7:return 2;case 8:return 3;case 0x0c:return 4;case 0x0d:return 5;
        case 0x11:return 6;case 0x12:return 7;case 0x15:return 0x30;
    }
    if(g_wram[0x22]==9)switch(m){case 5:return 0x10;case 6:case 0x10:case 0x13:return 0x11;}
    return 0;
}
static bool tn_fv8_initiator(unsigned op){return op==3||op==5||op==7||op==0x11||op==0x21;}
static unsigned tn_friends_bump_mode(void){
    return tn_fv8_op()&&(g_wram[0x12f]&0x20)?g_wram[0x24]:0;
}
void tn_friends_bump_reset(void){memset(&tn_fb,0,sizeof tn_fb);}
void tn_friends_local_gate_enable(bool enable){tn_fb.gate_enabled=enable;if(!enable)tn_fb.gate_pending=false;}
bool tn_friends_local_cancel(void){
    if(!tn_fb.gate_pending||tn_fb.mode||tn_fb.selected)return false;
    tn_fb.gate_pending=false;tn_fb.gate_cancel=true;tn_fb.cancel_main=g_wram[0x22];tn_fb.cancel_sub=g_wram[0x24];return true;
}
bool tn_friends_local_gate_pending(void){return tn_fb.gate_pending;}
/* Must be called on the CPU owner at the frozen native wait boundary.
 * Only copies live native records; never modifies WRAM or EEPROM contents.
 * Flush copies already-committed guest pages into the in-memory port. */
bool tn_friends_local_roster(fv8_list *list,fv8_id *profile){
    if(!list||!profile||!g_t7_static_off||tn_fb.mode||tn_fb.selected)return false;
    uint8_t ee[512]={0};t7_eeprom_flush();
    if(persist_exists(101)&&persist_read_data(101,ee,256)!=256)return false;
    if(persist_exists(102)&&persist_read_data(102,ee+256,256)!=256)return false;
    fv8_id local={{g_wram[0x300]&63,g_wram[0x301]&63},{0}};
    memcpy(local.name,g_wram+0x309,8);
    if(!fv8_identity_valid(&local)||!fv8_snapshot_records(list,ee,sizeof ee,g_wram,0x600))return false;
    *profile=local;return true;
}
bool tn_friends_local_snapshot(fv8_list *list,fv8_id *profile,fv8_id *recipient,
                               unsigned *operation,bool *has_recipient){
    if(!list||!profile||!recipient||!operation||!has_recipient||!tn_fb.gate_pending||
       !g_t7_static_off||g_rom_bank_id!=0||!tn_fv8_op())return false;
    *operation=tn_fv8_op();*has_recipient=*operation==0x11;
    memset(recipient,0,sizeof *recipient);
    if(!tn_friends_local_roster(list,profile))return false;
    if(*has_recipient){
        recipient->id[0]=g_wram[0x5d0]&63;recipient->id[1]=g_wram[0x5d1]&63;
        memcpy(recipient->name,g_wram+0x5d2,8);
        if(fv8_find(list,recipient)<0)return false;
    }
    return true;
}
unsigned tn_friends_bump_wait(void){return tn_fb.paused||tn_fb.mode?0:tn_friends_bump_mode();}
unsigned tn_friends_bump_active(void){return tn_fb.mode;}
static unsigned tn_fb_owned(unsigned id){return id<60?g_wram[0x3a0+id]:0;}
/* Only set by explicit selector, prior to RF start. */
bool tn_friends_local_select(unsigned mode,const uint8_t id[2],const uint8_t name[8],unsigned character,unsigned flags){
    if(!g_t7_static_off||g_rom_bank_id!=0||g_wram[0x24]!=mode||!tn_fv8_op()||tn_fb.mode||tn_fb.selected)return false;
    /* Text send is already addressed by the native editor. Never redirect. */
    if(tn_fv8_op()==0x11 &&
       (!id||!name||(g_wram[0x5d0]&63)!=id[0]||(g_wram[0x5d1]&63)!=id[1]||
        memcmp(g_wram+0x5d2,name,8)))return false;
    if(tn_fv8_op()==0x30){tn_fb.id0=1;tn_fb.id1=2;memset(tn_fb.name,0,8);tn_fb.character=0;tn_fb.flags=0;tn_fb.available=0;}
    else{
        if(!id||!name||id[0]>63||id[1]>63||!(id[0]|id[1])||(id[0]==1&&id[1]==2)||
            ((g_wram[0x300]&63)==id[0]&&(g_wram[0x301]&63)==id[1])||!character||character>36)return false;
        bool nonblank=false;for(unsigned i=0;i<8;i++){if(name[i]>26)return false;if(name[i]<26)nonblank=true;}
        if(!nonblank)return false;
        tn_fb.id0=id[0];tn_fb.id1=id[1];memcpy(tn_fb.name,name,8);tn_fb.character=character;tn_fb.flags=flags&0x80;tn_fb.available=flags&0x10;
    }
    tn_fb.operation=(uint8_t)tn_fv8_op();tn_fb.extra_len=0;tn_fb.selected=true;tn_fb.gate_pending=false;
    tn_fb.sent_text_complete=tn_fb.sent_text_acked=false;memset(tn_fb.sent_text,0,24);
    return true;
}
bool tn_friends_local_extra(const uint8_t *data,unsigned len){
    unsigned n=tn_fv8_payload_len(tn_fb.operation);
    if(!tn_fb.selected||n<4||len!=n-4||len>sizeof tn_fb.extra||(!data&&len))return false;
    if(len){memcpy(tn_fb.extra,data,len);}
    tn_fb.extra_len=(uint8_t)len;return true;
}
static uint8_t tn_fb_reward(unsigned mode,uint32_t seed){
    /* BFF ordinary reward pool, ROM bank 0 at 928D. SPECIAL uses a
     * synthetic rotating selection, preferring missing jewels outside that pool. */
    static const uint8_t regular[]={1,5,6,8,10,11,13,14,15,16,18,20,21,24,25,29,30,31,34,37,38,40,41,44,45,46,49,50,52,53,58,59};
    if(mode==0x12){unsigned k=seed%sizeof regular;for(unsigned i=0;i<sizeof regular;i++){unsigned id=regular[(k+i)%sizeof regular];if(!tn_fb_owned(id))return (uint8_t)id;}return regular[k];}
    unsigned k=seed%60;
    for(unsigned pass=0;pass<2;pass++)for(unsigned i=0;i<60;i++){
        unsigned id=(k+i)%60;bool common=false;
        for(unsigned j=0;j<sizeof regular;j++)if(regular[j]==id){common=true;break;}
        if((pass||!common)&&!tn_fb_owned(id))return (uint8_t)id;
    }
    return (uint8_t)k;
}
/* One explicit tap, only in the actual native link screen. Return 1=start,
 * 2=left native mode (not proof of award), 3=cancel/timeout. */
unsigned tn_friends_bump_tick(uint64_t cyc,unsigned tap,bool paused,uint32_t seed){
    tn_fb.now=cyc;tn_fb.paused=paused;unsigned mode=tn_friends_bump_mode();
    if(tn_fb.gate_cancel&&(g_wram[0x22]!=tn_fb.cancel_main||g_wram[0x24]!=tn_fb.cancel_sub))tn_fb.gate_cancel=false;
    if(tn_fb.mode){
        if(paused||cyc>=tn_fb.deadline||mode!=tn_fb.mode){
            /* Native 09/08 is observed after a completed Text send response.
             * Keep receipt separate from the native UI outcome until tested. */
            tn_fb.sent_text_acked=!paused&&tn_fb.sent_text_complete&&tn_fb.packet==2&&g_wram[0x22]==9&&g_wram[0x24]==8;
            unsigned result=(!paused&&mode!=tn_fb.mode&&tn_fb.packet==2)?2:3;tn_fb.mode=0;tn_fb.at=tn_fb.len=tn_fb.packet=0;return result;}
        return 0;
    }
    if(paused||!mode||tap!=mode)return 0;
    tn_fb.mode=(uint8_t)mode;tn_fb.packet=tn_fb.at=tn_fb.len=0;tn_fb.deadline=cyc+80000000ULL;tn_fb.next=cyc;
    if(!tn_fb.selected){tn_fb.mode=0;return 0;}
    if(tn_fb.extra_len!=tn_fv8_payload_len(tn_fb.operation)-4){
        if(tn_fb.operation==7||tn_fb.operation==0x30){
            tn_fb.extra[0]=tn_fb.auto_inflight&&tn_fb.operation==7?
                fv8_bff_reward(tn_fb.auto_friendship,(uint8_t)seed,(uint8_t)(seed>>8)):
                tn_fb_reward(mode,seed);
            tn_fb.extra_len=1;}
        else{tn_fb.mode=0;return 0;}
    }
    tn_fb.marriage_roll=(uint8_t)(seed>>16);tn_fb.marriage_baby=(uint8_t)((seed>>24)&1);
    tn_fb.selected=false;return 1;
}

/* UI-selected local session. The adapter owns one native handshake. Payloads
 * are supplied by the peer policy (not synthesized by the UI). */
bool tn_friends_local_commit(unsigned op,const fv8_candidate *peer,unsigned flags,
                            const uint8_t *extra,unsigned len){
    if(!tn_fb.gate_pending||tn_fb.auto_inflight||op!=tn_fv8_op())return false;
    bool request_available=(flags&0x10)!=0;
    unsigned need=tn_fv8_payload_len(op);
    if(need<4)return false;
    bool default_reward=(op==7||op==0x30)&&len==0;
    if(!default_reward&&(len!=need-4||(len&&!extra)))return false;
    if(op!=0x30&&(!peer||!fv8_identity_valid(&peer->identity)))return false;
    unsigned friendship=0;
    if(op==7||op==4||op==5){
        fv8_list roster;fv8_id profile;
        if(!tn_friends_local_roster(&roster,&profile))return false;
        int idx=fv8_find(&roster,&peer->identity);
        if(idx>=0)friendship=roster.row[idx].interaction;
    }
    if(peer&&op!=0x30){
        unsigned local=g_wram[0x310];
        flags=(peer->character<39&&fv8_characters[peer->character].gender)?0x80:0;
        /* Availability is supplied by the caller separately below. */
        if((op==4||op==5)&&friendship>=20&&local<39&&peer->character<39&&
           fv8_characters[local].stage==4&&fv8_characters[peer->character].stage==4&&
           fv8_characters[local].gender!=fv8_characters[peer->character].gender&&request_available)flags|=0x10;
    }
    if(!tn_friends_local_select(g_wram[0x24],peer?peer->identity.id:NULL,
       peer?peer->identity.name:NULL,peer?peer->character:0,flags))return false;
    if(!default_reward&&!tn_friends_local_extra(extra,len)){
        tn_fb.selected=false;tn_fb.gate_pending=true;return false;
    }
    tn_fb.auto_start=tn_fb.auto_inflight=true;
    tn_fb.auto_main=g_wram[0x22];tn_fb.auto_sub=g_wram[0x24];tn_fb.auto_friendship=(uint8_t)friendship;
    tn_fb.marriage_negotiated=false;
    return true;
}
bool tn_friends_local_marriage_negotiated(void){return tn_fb.marriage_negotiated;}
bool tn_friends_local_inflight(void){return tn_fb.auto_inflight||tn_fb.gate_cancel;}
unsigned tn_friends_local_drive(uint64_t cycles,bool paused,uint32_t seed){
    unsigned tap=tn_fb.auto_start?tn_friends_bump_wait():0;
    bool cancel=tn_fb.gate_cancel;
    unsigned event=tn_friends_bump_tick(cycles,tap,paused,seed);
    /* Native RF loops at 8270/853B read active-low C. Keep the native
     * button asserted until the original cancellation branch exits the
     * wait; then release before the menu can consume another press. */
    if(tn_fb.gate_cancel&&!paused)t7_set_buttons(T7_BTN_C);
    else if(cancel)t7_set_buttons(0);
    if(event==1)tn_fb.auto_start=false;
    if(tn_fb.auto_inflight&&!tn_fb.mode&&!tn_fb.selected&&!tn_fb.auto_start&&
       (g_wram[0x22]!=tn_fb.auto_main||g_wram[0x24]!=tn_fb.auto_sub)){
        tn_fb.auto_inflight=false;
    }
    return event;
}

/* Physical RF-ready emulation, scoped to exact original wait-loop PCs.
 * Explicit selection required; no change to another model or menu. */
bool tn_friends_local_rf_entry(uint16_t pc){
    if(tn_fb.gate_cancel&&g_t7_static_off&&g_rom_bank_id==0&&
       g_wram[0x22]==tn_fb.cancel_main&&g_wram[0x24]==tn_fb.cancel_sub&&
       (pc==0x820c||pc==0x847e)){
        g_wram[0xa3]&=0x7f;
        return false;
    }
    /* Text Receive can reach this exact native wait with A3.7 already
     * clear; still capture the CONNECT gate before entering RF. */
    if(tn_fb.gate_enabled&&g_t7_static_off&&g_rom_bank_id==0&&tn_fv8_op()&&
       !tn_fb.selected&&!tn_fb.mode&&!tn_fb.paused&&!tn_fb.auto_inflight&&
       (pc==0x820c||pc==0x847e)){   /* TamaNest: A3.7 (key released) is often still clear here on our timing */
        tn_fb.gate_pending=true;
        return true;
    }
    if(tn_fb.selected&&!tn_fb.paused&&!tn_fb.mode&&g_t7_static_off&&g_rom_bank_id==0&&
       tn_fv8_op()==tn_fb.operation&&
       (pc==0x820c||pc==0x847e))g_wram[0xa3]&=0x7f;
    return false;
}
/* Native Friends inbox: EEPROM 0x0300, five records, stride 0x30;
 * 2 ID + 8 name + 24 text bytes. Verified against actual ROM saves.
 * CPU owner only, at frozen selection or stable native checkpoint.
 * Missing page is an empty inbox. Never edit the guest mailbox. */
bool tn_friends_local_inbox(uint8_t out[5][34]){
    if(!out||!g_t7_static_off||tn_fb.mode||tn_fb.selected)return false;
    memset(out,0,5*34);
    t7_eeprom_flush();
    if(!persist_exists(103))return true;
    uint8_t page[240];
    if(persist_read_data(103,page,sizeof page)!=(int)sizeof page)return false;
    for(unsigned i=0;i<5;i++)memcpy(out[i],page+i*0x30,34);
    return true;
}
bool tn_friends_local_text_receipt(uint8_t out[24]){
    if(!out||!tn_fb.sent_text_acked)return false;
    memcpy(out,tn_fb.sent_text,24);tn_fb.sent_text_acked=false;return true;
}
static bool tn_fb_frame(void){
    if(tn_fb.packet>=2)return false;
    uint8_t *b=tn_fb.bytes;
    unsigned cmd=tn_fb.packet?tn_fb.operation:(tn_fv8_initiator(tn_fb.operation)?1:0);
    unsigned n=tn_fv8_payload_len(cmd);
    if(tn_fb.packet&&cmd==0x11&&!tn_fb.sent_text_complete)return false;
    memset(b,0,sizeof tn_fb.bytes);b[0]=0xf0;b[1]=(uint8_t)cmd;b[2]=(uint8_t)n;
    b[3]=1;b[4]=(uint8_t)cmd;b[5]=tn_fb.id0;b[6]=tn_fb.id1;
    if(!tn_fb.packet){
        b[7]=cmd==1?tn_fb.available:0;b[8]=tn_fb.character;b[9]=tn_fb.flags;memcpy(b+10,tn_fb.name,8);
    }else if(n>4)memcpy(b+7,tn_fb.extra,n-4);
    if(!tn_fv8_seal(b,sizeof tn_fb.bytes,(uint8_t)cmd,n)||!tn_fv8_valid(b,n+4))return false;
    tn_fb.at=0;tn_fb.len=(uint8_t)(n+4);return true;
}
/* Exact four STA $3004,#55 sites immediately before F92C. Called on the
 * CPU owner with live interpreter PC, not the stale saved CPU.pc. */
void tn_friends_bump_poll(uint16_t pc){
    unsigned mode=tn_friends_bump_mode();
    if(tn_fb.paused||!mode||g_rom_bank_id!=0||tn_fb.now<tn_fb.next)return;
    if((pc==0x83fe||pc==0x84cd)&&(g_wram[0x164]&1)&&g_wram[0x169]==1){
        /* A5EA: native TX byte completed. No fabricated high-level result. */
/* TX buffer at $0220 contains the original ROM's payload.
         * Phase $20 is the checksum transmission. A Text response must
         * not be synthesized before the complete native message is sent. */
        if(tn_fb.mode==mode&&tn_fb.operation==0x11&&g_wram[0x166]==0x20&&
           g_wram[0x220]==1&&g_wram[0x221]==0x10&&
           (g_wram[0x222]&63)==(g_wram[0x300]&63)&&
           (g_wram[0x223]&63)==(g_wram[0x301]&63)){
            memcpy(tn_fb.sent_text,g_wram+0x224,24);
            tn_fb.sent_text_complete=true;
        }
        /* Native marriage follows Visit/Host, not a separate menu.
         * Initiator: observe actual opcode 20, chosen by the local ROM.
         * Responder: only send 20 after the native identity response
         * advertises eligibility and the peer's native RNG rule accepts.
         * Experimental; persistent partner eligibility must be wired by UI. */
        if(tn_fb.mode==mode&&tn_fb.auto_inflight&&tn_fb.packet==1&&
           g_wram[0x166]==0x20&&g_wram[0x220]==1&&
           (g_wram[0x222]&63)==(g_wram[0x300]&63)&&
           (g_wram[0x223]&63)==(g_wram[0x301]&63)){
            if(tn_fb.operation==5&&tn_fb.available&&g_wram[0x221]==0x20){
                tn_fb.operation=0x21;tn_fb.extra[0]=tn_fb.marriage_baby;tn_fb.extra_len=1;
                tn_fb.marriage_negotiated=true;
            }else if(tn_fb.operation==4&&tn_fb.available&&g_wram[0x221]==1&&
                     (g_wram[0x224]&0x10)&&(tn_fb.marriage_roll&15)<12){
                tn_fb.operation=0x20;tn_fb.extra_len=0;tn_fb.marriage_negotiated=true;
            }
        }
        g_wram[0xb1]&=(uint8_t)~0x20; t7_io_write(0x3071,g_wram[0xb1]);
        t7_io_write(0x3031,0);g_wram[0x169]=0x10;
        t7_io_write(0x303c,(uint8_t)(g_cpureg[0x3c]&~1u));t7_io_write(0x3074,0x20);
        tn_fb.next=tn_fb.now+4000;return;
    }
    if(tn_fb.mode!=mode||!(g_wram[0x164]&2)||g_wram[0x169]!=0)return;
    if(pc!=(tn_fv8_initiator(tn_fb.operation)?0x8524:0x8259))return;
    unsigned phase=g_wram[0x166];
    if(!tn_fb.len){if(phase!=1||!tn_fb_frame())return;}
    unsigned at=tn_fb.at,expected=at==0?1:at==1?2:at==2?4:at+1==tn_fb.len?16:8;
    if(phase!=expected)return;
    /* A6A0 RX completion, byte delivered to native parser (A759). */
    g_wram[0xb1]&=(uint8_t)~0x20;t7_io_write(0x3071,g_wram[0xb1]);
    t7_io_write(0x3031,(uint8_t)(g_cpureg[0x31]&~3u));t7_io_write(0x3074,0x20);
    g_wram[0x168]=tn_fb.bytes[at];g_wram[0x169]=8;
    if(++tn_fb.at==tn_fb.len){tn_fb.at=tn_fb.len=0;++tn_fb.packet;}
    tn_fb.next=tn_fb.now+4000;
}
#endif
