#ifndef TN_FV8_LOCAL_API_H
#define TN_FV8_LOCAL_API_H
#include "friends_v8_model.h"
bool tn_friends_local_roster(fv8_list *,fv8_id *);
bool tn_friends_local_snapshot(fv8_list *,fv8_id *,fv8_id *,unsigned *,bool *);
void tn_friends_local_gate_enable(bool);
bool tn_friends_local_gate_pending(void);
bool tn_friends_local_cancel(void);
bool tn_friends_local_select(unsigned,const uint8_t *,const uint8_t *,unsigned,unsigned);
bool tn_friends_local_extra(const uint8_t *,unsigned);
bool tn_friends_local_text_receipt(uint8_t *);
bool tn_friends_local_inbox(uint8_t out[5][34]);
bool tn_friends_local_marriage_negotiated(void);
bool tn_friends_local_commit(unsigned,const fv8_candidate *,unsigned,const uint8_t *,unsigned);
unsigned tn_friends_local_drive(uint64_t,bool,uint32_t);
bool tn_friends_local_inflight(void);
#endif
