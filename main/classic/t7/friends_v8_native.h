/* Friends V8 / E9B7AB38 only. No EEPROM, save, or radio operations.
 * Frame shape per R2 research map; validation here is structural, not
 * proof of semantic acceptance by the ROM or correct session role. */
#ifndef TN_FRIENDS_V8_NATIVE_H
#define TN_FRIENDS_V8_NATIVE_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#define TN_FV8_MAX_PAYLOAD 28u
#define TN_FV8_MAX_FRAME (TN_FV8_MAX_PAYLOAD+4u)
static inline unsigned tn_fv8_payload_len(uint8_t op){
    switch(op){
    case 0x00: case 0x01:return 15;
    case 0x02:return 6;
    case 0x03: case 0x06: case 0x11: case 0x20: case 0x31:
    case 0xf0: case 0xf1:return 4;
    case 0x04: case 0x07: case 0x21: case 0x30:return 5;
    case 0x05:return 7;
    case 0x10:return 28;
    default:return 0;
    }
}
static inline uint8_t tn_fv8_checksum(const uint8_t *f,size_t n){
    unsigned sum=0;for(size_t i=1;i<n;i++)sum+=f[i];return (uint8_t)sum;
}
/* Payload starts at f+3; no allocation/copy. Caller supplies actual buffer capacity. */
static inline bool tn_fv8_seal(uint8_t *f,size_t cap,uint8_t op,size_t len){
    if(!f||len!=tn_fv8_payload_len(op)||len<2||len>TN_FV8_MAX_PAYLOAD||
       cap<len+4||f[3]!=1||f[4]!=op)return false;
    f[0]=0xf0;f[1]=op;f[2]=(uint8_t)len;f[len+3]=tn_fv8_checksum(f,len+3);
    return true;
}
static inline bool tn_fv8_valid(const uint8_t *f,size_t size){
    if(!f||size<6||size>TN_FV8_MAX_FRAME||f[0]!=0xf0)return false;
    unsigned len=tn_fv8_payload_len(f[1]);
    return len>=2&&f[2]==len&&size==len+4&&f[3]==1&&f[4]==f[1]&&
        f[size-1]==tn_fv8_checksum(f,size-1);
}
/* CPU $DF08 is in the private static ROM copy at $C000, not the original
 * ROM file or EEPROM. The BCS displacement alone becomes zero in Unlimited.
 * All other instructions, flags, count increment and rollover are native. */
static inline bool tn_fv8_apply_limit(uint8_t *common,size_t size,bool friends,bool unlimited){
    static const uint8_t before[]={0xad,0x2b,0x03,0xc9,0x05,0xb0,0x03,0xa9,0x01,0x60,0xa9,0x00,0x60};
    const size_t off=0x1f08;
    if(!friends||!common||size<off+sizeof before)return false;
    for(size_t i=0;i<sizeof before;i++){
        if(i==6){if(common[off+i]!=0x03&&common[off+i]!=0)return false;}
        else if(common[off+i]!=before[i])return false;
    }
    common[off+6]=unlimited?0:3;return true;
}
#endif
