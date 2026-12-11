/* Local virtual counterpart policy, not a second full ROM.
 * Uses the native visit weights and secondary selector from bank 0.
 * Calendar follows local guest; virtual peer starts with no birthday
 * event and low needs. A married peer is not eligible again. */
#ifndef TN_FV8_POLICY_H
#define TN_FV8_POLICY_H
#include "friends_v8_peer.h"
typedef struct {
    uint8_t inventory[FP_ITEMS];
    uint8_t month,day,hour,character,family;
    uint8_t gift_category,gift_item;
} fp_native_context;
static inline bool fp_compatible(const fp_native_context *n,const fv8_candidate *c,const fp_state *p,unsigned bar){
    return n&&c&&p&&!p->married&&bar>=8&&n->family==255&&n->character<39&&c->character<39&&
        fv8_characters[n->character].stage==4&&fv8_characters[c->character].stage==4&&
        fv8_characters[n->character].gender!=fv8_characters[c->character].gender;
}
static inline bool fp_season(unsigned month,unsigned day){
    return (month==7&&day>=20)||(month==8&&day<=20)||(month==1&&day>=15)||
        (month==2&&day<=15)||(month==12&&day>=2&&day<=25);
}
static inline unsigned fp_weight(const uint8_t *weights,unsigned n,unsigned r){
    for(unsigned i=0;i<n;i++){if(r<weights[i])return i;r-=weights[i];}
    return n-1;
}
static inline void fp_visit_payload(const fp_native_context *n,bool compatible,unsigned bar,uint32_t seed,uint8_t extra[3]){
    static const uint8_t weights[6][4]={{6,10,0,0},{12,4,0,0},{6,0,10,0},{4,6,0,6},{4,2,0,10},{2,0,10,4}};
    static const uint8_t relation[3][3]={{13,2,1},{6,9,1},{2,6,8}};
    static const uint8_t secondary[8]={0x27,0x2f,0x22,0x2a,0x22,0x27,0x22,0x27};
    unsigned group=(fp_season(n->month,n->day)?3:0)+(n->hour>=19?2:0);
    unsigned interaction=fp_weight(weights[group],4,seed&15);
    unsigned rel=0;
    /* Native eligibility group threshold + table; separate synthetic
     * random draws, not claimed cycle-accurate second-ROM RNG. */
    if(compatible){
        unsigned g=bar>=18?2:bar>=13?1:0;
        unsigned limit=bar>=13?12:8;
        if(((seed>>8)&15)<limit)rel=1+fp_weight(relation[g],3,(seed>>16)&15);
    }
    extra[0]=(uint8_t)interaction;
    extra[1]=secondary[2*interaction+(rel!=0)];
    extra[2]=(uint8_t)(60+((seed>>24)&255)%3);
}
/* Original 24-character Text alphabet: A-Z = 0..25, space = 26.
 * Authored virtual letters, not claimed to be original Bandai text.
 * Do not repeat any exact letter currently in the five native inbox slots.
 * The mailbox is a read-only snapshot; the ROM remains the only writer. */
static const char *const fp_letters[]={
    "HELLO MY FRIEND", "LET US PLAY", "HAVE A NICE DAY", "THANK YOU FRIEND",
    "SEE YOU SOON", "YOU ARE MY BFF", "LET US MEET AGAIN", "HAPPY TO SEE YOU",
    "I MISS YOU", "YOU MAKE ME SMILE", "LET US PLAY A GAME", "COME VISIT ME",
    "I HOPE YOU ARE WELL", "YOU ARE SO KIND", "HAVE A GREAT DAY", "YOU ARE THE BEST",
    "BEST FRIENDS FOREVER", "YOU ARE AWESOME", "I LOVE OUR FRIENDSHIP", "THANKS FOR THE FUN",
    "LET US SHARE A SNACK", "I SAVED YOU A SNACK", "TEA TIME TOGETHER", "LET US BAKE A CAKE",
    "I MADE SOME COOKIES", "LET US HAVE A PICNIC", "I FOUND A PRETTY JEWEL", "LOOK AT THE STARS",
    "THE SUN IS SHINING", "WHAT A LOVELY DAY", "LET US GO OUTSIDE", "LET US WATCH CLOUDS",
    "GOOD MORNING FRIEND", "SWEET DREAMS FRIEND", "SLEEP WELL MY FRIEND", "I HOPE YOU SLEPT WELL",
    "TIME FOR AN ADVENTURE", "LET US EXPLORE", "A NEW DAY TO PLAY", "I HAD SO MUCH FUN",
    "YOU BRIGHTEN MY DAY", "SENDING YOU A BIG HUG", "A BIG HUG FROM ME", "KEEP ON SMILING",
    "I AM THINKING OF YOU", "I CANNOT WAIT TO PLAY", "LET US MEET TOMORROW", "VISIT ME AGAIN SOON",
    "LET US BUMP AGAIN", "BUMP TIME MY FRIEND", "WE MAKE A GREAT TEAM", "WE ARE A GREAT PAIR",
    "YOU ARE A STAR", "YOU ARE A TRUE FRIEND", "THANKS FOR BEING YOU", "YOU ARE ONE OF A KIND",
    "GOOD LUCK MY FRIEND", "I BELIEVE IN YOU", "YOU CAN DO IT", "NEVER STOP DREAMING",
    "WISHING YOU HAPPY DAYS", "SMILES FOR YOU", "HERE IS A LITTLE HELLO", "FRIENDS MAKE LIFE FUN",
};
#define FP_LETTER_COUNT (sizeof fp_letters/sizeof fp_letters[0])
static inline void fp_letter_encode(const char *s,uint8_t out[24]){
    memset(out,26,24);
    for(unsigned i=0;i<24&&s[i];i++)if(s[i]>='A'&&s[i]<='Z')out[i]=(uint8_t)(s[i]-'A');
}
static inline void fp_text_payload(uint32_t seed,const uint8_t inbox[5][34],uint8_t out[24]){
    unsigned first=seed%FP_LETTER_COUNT;
    for(unsigned i=0;i<FP_LETTER_COUNT;i++){
        fp_letter_encode(fp_letters[(first+i)%FP_LETTER_COUNT],out);
        bool duplicate=false;
        if(inbox)for(unsigned j=0;j<5;j++){
            fv8_id sender={{inbox[j][0]&63,inbox[j][1]&63},{0}};
            memcpy(sender.name,inbox[j]+2,8);
            if(fv8_identity_valid(&sender)&&!memcmp(out,inbox[j]+10,24)){duplicate=true;break;}
        }
        if(!duplicate)return;
    }
}
#endif
