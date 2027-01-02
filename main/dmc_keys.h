// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "dmc.h"

/* Reserve a solo C for the TamaNest Quick Menu. Forward taps on release.
 * Never join a synthetic tap to the next physical button.
 * (TamaNest 2027-01-02) k: the reserved key (4 = C as before, 1 = A) - SETTINGS > QUICK MENU KEY / QUICK QUIT. */
typedef struct {
    int64_t start, pulse, tap_end;
    bool held, combo, second;   /* (TamaNest 2026-12-22) second: this C hold follows a C tap = save and quit */
    uint8_t k;
} DcHostKeys;

static inline uint8_t dc_game_keys(DcHostKeys *c, uint8_t keys, int64_t now)
{
    const uint8_t k=c->k ? c->k : 4, others=(uint8_t)(7 & ~k);
    if(keys)c->pulse=0;
    if(keys&k){
        if(!c->held){c->held=true;c->second=now-c->tap_end<600000;c->start=now;c->combo=false;}
        if(keys&others)c->combo=true;
        return c->combo ? keys : 0;
    }
    if(c->held){
        c->held=false;
        if(!c->combo && !keys){c->pulse=now+90000;c->tap_end=now-c->start<600000 ? now : 0;}
    }
    return now<c->pulse ? k : keys;
}

/* Resolve chords on the emulation worker, before injecting any button.
 * The existing 35 ms stagger window admits ABC in any order. BC is
 * latched even on a tap shorter than that window. No hold is required. */
typedef struct {
    int64_t first, until, gap;
    uint8_t pending, down;
    bool wait_up, held, idle;
} DcChords;

static inline uint8_t dc_chord_keys(DcChords *c, DmcKeyMode mode, uint8_t keys, int64_t now)
{
    // A gesture that began asleep, on an icon or in a game screen cannot
    // become a menu shortcut just because the screen changed underneath it.
    if(!c->held && keys)c->idle=mode==DMC_KEYS_IDLE;
    c->held=keys!=0;
    if(mode!=DMC_KEYS_IDLE || (keys&1))c->idle=false;
    if(!keys && !c->down && !c->pending && !c->gap && !c->wait_up)return 0;
    if(c->wait_up){
        if(!keys)c->wait_up=false;
        return 0;
    }
    if(c->down==7 || c->down==6){
        if(now<c->until || keys==c->down)return c->down;
        if(c->down==7){
            c->gap=now+80000;
        }else c->wait_up=keys!=0;
        c->down=0;
        return 0;
    }
    if(c->gap){
        if(now<c->gap)return 0;
        c->gap=0;
        if(keys && keys!=6 && keys!=7){c->wait_up=true;return 0;}
    }
    if(mode==DMC_KEYS_GAME){c->first=0;c->pending=c->down=0;return keys;}
    if(keys==7){
        c->pending=0;
        c->down=7;
        c->until=now+100000;
        return 7;
    }
    if(c->down){
        if(now<c->until)return c->down;
        if(!keys)c->down=0;
        return keys;
    }
    if(!c->pending && !keys)return 0;
    if(!c->pending)c->first=now;
    if(keys && c->pending!=6)c->pending=keys;
    if(now-c->first<35000 && keys && !(c->pending==6 && keys!=6))return 0;
    const uint8_t press=c->pending;
    c->pending=0;
    if(press==6 && c->idle){
        c->wait_up=keys!=0;
        return DMC_SETTINGS;
    }
    c->down=press;
    c->until=now+(press==6 ? 100000 : 85000);
    return press;
}
