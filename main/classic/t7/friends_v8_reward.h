/* Exact virtual receiver's BFF choice, traced to ROM bank 0 $9230-$9282.
 * r0/r1 correspond to the two receiver-side 8-bit random draws; interaction
 * is the receiver's native relationship value at reward selection.
 * No missing-item preference, no direct inventory/GP writes. */
#ifndef TN_FV8_REWARD_H
#define TN_FV8_REWARD_H
#include <stdint.h>
static inline uint8_t fv8_bff_reward(unsigned interaction,uint8_t r0,uint8_t r1){
    static const uint8_t jewels[32]={1,5,6,8,10,11,13,14,15,16,18,20,21,24,25,29,30,31,34,37,38,40,41,44,45,46,49,50,52,53,58,59};
    unsigned threshold=interaction>=20?50:interaction>=11?30:10;
    if(r0%100>=threshold)return jewels[r1%32];
    unsigned r=r1%100;
    return r>=95?0xff:r>=85?0xfe:r>=70?0xfd:r>=40?0xfc:0xfb;
}
#endif
