/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Experimental NFC card and app transport. All guest state is owned by the emulator task. */
#include "tn4u_ble.h"
#include "u4_link.h"
#include "tn4u/tn4u_core.h"
#include "tn4u/tn4u_idle.h"
#include "tn4u/tn4u_profile.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "host/ble_att.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
#define TAG "TN4U"
#define U128(x) BLE_UUID128_INIT(1,0,0,0,0,0,0,0x80,0x45,0x4c,0x55,0x74,x,0x34,0x4e,0x54)
static const ble_uuid128_t svc=U128(0),rxuuid=U128(1),txuuid=U128(2);
static uint16_t rxh,txh,conn=BLE_HS_CONN_HANDLE_NONE;
static uint8_t own;
static bool sub, pending, malformed;
static atomic_bool synced,host_exited,link_lost;
static bool pm_acquired;
static size_t frame_cap;
static size_t base_i,base_p,base_li,base_lp;
static unsigned session_count;
static long long link_start, last_payload;
static bool last_allowed;
static unsigned epoch, seen_epoch, mode, phase;
static uint8_t op,*rxbuf,*cardbuf,*replybuf,*guestbuf;
static uint8_t negotiated,tap;
static bool peer_acked;
static size_t tx_pos,tx_len;
static unsigned activity,done_poll;
static size_t len;
static tn4u_stream stream;
/* R11 candidate: only Touch Spot link tuning. No extra large buffers. */
static unsigned link_mode; /* immutable while this BLE session owns the host */
static int64_t card_rx_start;
static unsigned card_rx_writes,card_rx_bytes;

static SemaphoreHandle_t mu;
static esp_pm_lock_handle_t lock;
/* R45: protect a contiguous internal heap block from the temporary start
 * allocations. No controller guard is relaxed; no RAM is retained at idle. */
static void *r45_start_reserve;
static const size_t r45_min_free=32*1024u, r45_min_block=14*1024u;
static void r45_reserve_release(void){
 if(r45_start_reserve){heap_caps_free(r45_start_reserve);r45_start_reserve=NULL;}
}
static void r45_reserve_start(void){
 size_t n=16*1024u;
 r45_start_reserve=heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!r45_start_reserve){n=r45_min_block;r45_start_reserve=heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);}
 ESP_LOGI(TAG,"R45 4U APP contiguous reserve=%u",(unsigned)(r45_start_reserve?n:0));
}

/* 0 off, 1 starting, 2 on, 3 stopping, 4 ended, 5 failed cleanly, 6 teardown failed */
static atomic_int state;
static atomic_bool bump,cancel,permit,ui_gate,bump_busy;
static volatile long long bump_req_until, bump_retry_until; /* TamaNest: BUMP asked for from the quick menu (until this time) */
static bool bump_left_room,bump_count_seen,bump_wait_logged;
static uint32_t bump_counter,bump_skip;
static uint64_t bump_cycles;
static long long bump_start, r37_next_trace;
static uint64_t r37_prev_cycles;
static long long r37_prev_time;
static tn4u_room room;
static uint32_t room_root,browser_ret;
static const tn4u_native_profile *native_profile;
static bool known_r07, native_attempted; /* exact built-in profile (4U or 4U+) */
static unsigned native_screen;
static size_t card_size;
static bool card_confirmed;
static tn4u_hold hold;
static unsigned last_poll;
static long long last_rf,retry,field_off,native_seen;
static bool read_logged;
static bool native_ready, boot_disabled;
static long long boot_start;
/* R44: only fingerprint-verified normal 4U (JP or Mr.Blinky EN), app mode.
 * A BLE connection lifetime is not necessarily a native menu lifetime.
 * Re-arm only after complete host teardown and a new native NFC poll. */
static bool r44_rearm_pending;
static unsigned r44_rearm_poll;
static long long r44_poll_at;
static bool r44_normal_4u(void){
 return known_r07 && native_profile && native_profile->root==0x024c68c4u;
}
static void r44_schedule_rearm(unsigned poll){
 if(!r44_normal_4u() || link_mode!=1 || native_screen!=1 || !native_attempted)return;
 r44_rearm_pending=true;r44_rearm_poll=poll;
 ESP_LOGI(TAG,"R44 4U APP rearm waiting for fresh native poll=%u",poll);
}
static void r44_reset_app_protocol(void){
 negotiated=0;tap=1;peer_acked=false;tx_pos=tx_len=0;done_poll=last_poll;
 card_size=0;card_confirmed=false;read_logged=false;
}
static bool enqueue(void *ctx,uint8_t code,const uint8_t*p,size_t n){
 (void)ctx;(void)p;if(pending)return false;op=code;len=n;pending=true;
 if(link_mode==2&&code==TN4U_PHONE_DATA&&card_rx_start){
  ESP_LOGI(TAG,"R11 card BLE RX complete bytes=%u wire=%u writes=%u elapsed_ms=%lld",(unsigned)n,card_rx_bytes,card_rx_writes,(long long)((esp_timer_get_time()-card_rx_start)/1000));
  card_rx_start=0;
 }
 return true;
}
static int access_chr(uint16_t c,uint16_t a,struct ble_gatt_access_ctxt *ctxt,void *arg){
 (void)arg;if(a!=rxh||ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR||!mu)return BLE_ATT_ERR_UNLIKELY;
 uint8_t buf[512];uint16_t got=0,n=OS_MBUF_PKTLEN(ctxt->om);
 if(!n||n>sizeof buf||ble_hs_mbuf_to_flat(ctxt->om,buf,sizeof buf,&got))return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 xSemaphoreTake(mu,portMAX_DELAY);
 bool eligible=c==conn&&sub&&!pending&&!malformed;
 if(eligible&&link_mode==2){
  if(!stream.head&&buf[0]==TN4U_PHONE_DATA){card_rx_start=esp_timer_get_time();card_rx_writes=card_rx_bytes=0;ESP_LOGI(TAG,"R11 card BLE RX first fragment bytes=%u",(unsigned)got);}
  if(card_rx_start){card_rx_writes++;card_rx_bytes+=got;}
 }
 bool ok=eligible&&tn4u_stream_feed(&stream,buf,got,enqueue,NULL);
 if(!ok&&c==conn)malformed=true;
 xSemaphoreGive(mu);return ok?0:BLE_ATT_ERR_UNLIKELY;
}
static const struct ble_gatt_svc_def svcs[]={
 {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&svc.u,.characteristics=(struct ble_gatt_chr_def[]){
  {.uuid=&rxuuid.u,.access_cb=access_chr,.val_handle=&rxh,.flags=BLE_GATT_CHR_F_WRITE},
  {.uuid=&txuuid.u,.access_cb=access_chr,.val_handle=&txh,.flags=BLE_GATT_CHR_F_NOTIFY},{0}}},{0}};
static int gap(struct ble_gap_event*ev,void*arg);
static void advertise(void){
 if(!synced||atomic_load(&state)!=2)return;
 struct ble_hs_adv_fields f={0};f.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
 f.uuids128=(ble_uuid128_t*)&svc;f.num_uuids128=1;f.uuids128_is_complete=1;
 int rc=ble_gap_adv_set_fields(&f);if(rc){ESP_LOGE(TAG,"advertising fields rc=%d",rc);return;}
 struct ble_hs_adv_fields sr={0};static const char name[]="TamaNest 4U";sr.name=(const uint8_t*)name;sr.name_len=sizeof name-1;sr.name_is_complete=1;
 rc=ble_gap_adv_rsp_set_fields(&sr);if(rc){ESP_LOGE(TAG,"scan response rc=%d",rc);return;}
 struct ble_gap_adv_params p={0};p.conn_mode=BLE_GAP_CONN_MODE_UND;p.disc_mode=BLE_GAP_DISC_MODE_GEN;p.itvl_min=32;p.itvl_max=64;
 rc=ble_gap_adv_start(own,NULL,BLE_HS_FOREVER,&p,gap,NULL);ESP_LOGI(TAG,"R04 advertising UUID TN4U rc=%d",rc);
}
static void new_link(uint16_t h){conn=h;sub=pending=malformed=false;epoch++;card_rx_start=0;card_rx_writes=card_rx_bytes=0;tn4u_stream_init(&stream,rxbuf,frame_cap);}
static int gap(struct ble_gap_event*ev,void*arg){(void)arg;bool adv=false;uint16_t tune=BLE_HS_CONN_HANDLE_NONE;
 xSemaphoreTake(mu,portMAX_DELAY);
 switch(ev->type){
 case BLE_GAP_EVENT_CONNECT:if(!ev->connect.status){new_link(ev->connect.conn_handle);ESP_LOGI(TAG,"R04 connected");if(link_mode==2)tune=ev->connect.conn_handle;}else adv=true;break;
 case BLE_GAP_EVENT_MTU:if(link_mode==2)ESP_LOGI(TAG,"R11 negotiated ATT MTU=%u",(unsigned)ev->mtu.value);break;
 case BLE_GAP_EVENT_CONN_UPDATE:if(link_mode==2){struct ble_gap_conn_desc d;if(!ble_gap_conn_find(ev->conn_update.conn_handle,&d))ESP_LOGI(TAG,"R11 link update status=%d interval_units=%u latency=%u",ev->conn_update.status,(unsigned)d.conn_itvl,(unsigned)d.conn_latency);}break;
 case BLE_GAP_EVENT_DISCONNECT:new_link(BLE_HS_CONN_HANDLE_NONE);atomic_store(&link_lost,true);ESP_LOGI(TAG,"R04 disconnected reason=%d",ev->disconnect.reason);break;
 case BLE_GAP_EVENT_SUBSCRIBE:if(ev->subscribe.attr_handle==txh&&ev->subscribe.conn_handle==conn)sub=ev->subscribe.cur_notify!=0;break;
 case BLE_GAP_EVENT_ADV_COMPLETE:adv=true;break;
 default:break;}
 xSemaphoreGive(mu);
 if(tune!=BLE_HS_CONN_HANDLE_NONE){
  /* 15-30 ms, latency zero. The central can reject; keep its original link. */
  struct ble_gap_conn_desc d;if(!ble_gap_conn_find(tune,&d))ESP_LOGI(TAG,"R11 initial interval_units=%u latency=%u",(unsigned)d.conn_itvl,(unsigned)d.conn_latency);
  struct ble_gap_upd_params p={.itvl_min=12,.itvl_max=24,.latency=0,.supervision_timeout=400,.min_ce_len=0,.max_ce_len=0};
  int rc=ble_gap_update_params(tune,&p);ESP_LOGI(TAG,"R11 request interval 15-30 ms rc=%d",rc);
 }
 if (adv) {
  advertise();
 }
 return 0;
}
static void sync_cb(void){int rc=ble_hs_util_ensure_addr(0);if(!rc)rc=ble_hs_id_infer_auto(0,&own);if(!rc){synced=true;advertise();}else ESP_LOGE(TAG,"R04 address rc=%d",rc);}
static void reset_cb(int why){ESP_LOGW(TAG,"R04 host reset %d",why);synced=false;atomic_store(&link_lost,true);xSemaphoreTake(mu,portMAX_DELAY);new_link(BLE_HS_CONN_HANDLE_NONE);xSemaphoreGive(mu);}
static void host(void*p){(void)p;atomic_store(&state,2);nimble_port_run();atomic_store(&host_exited,true);vTaskDelete(NULL);}
static bool shutdown_host(void){
 synced=false;ble_gap_adv_stop();xSemaphoreTake(mu,portMAX_DELAY);uint16_t c=conn;xSemaphoreGive(mu);
 if(c!=BLE_HS_CONN_HANDLE_NONE)ble_gap_terminate(c,BLE_ERR_REM_USER_CONN_TERM);
 int rc=nimble_port_stop();if(rc!=0){ESP_LOGE(TAG,"R04 stop rc=%d; resources retained",rc);return false;}
 for(unsigned i=0;i<1000&&!atomic_load(&host_exited);i++)vTaskDelay(1);
 if(!atomic_load(&host_exited)){ESP_LOGE(TAG,"R04 host not exited; resources retained");return false;}
 esp_err_t err=nimble_port_deinit();if(err!=ESP_OK){ESP_LOGE(TAG,"R04 deinit rc=%d; resources retained",(int)err);return false;}
 return true;
}
static void control(void*p){
 if((intptr_t)p==1){
  if(esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP,0,"tn4u",&lock)==ESP_OK){pm_acquired=esp_pm_lock_acquire(lock)==ESP_OK;}
  /* Only the guest/start worker can own the reserve here. Free it after
   * all our temporary setup allocations, before inspecting actual heap. */
  r45_reserve_release();
  /* R10: the S3 controller can assert rather than return ENOMEM. Check
   * actual byte-addressable internal heap AFTER task/mutex/PM allocations. */
  size_t free_i=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  size_t largest_i=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  ESP_LOGI(TAG,"R10 BLE preflight internal=%u largest=%u",(unsigned)free_i,(unsigned)largest_i);
  if(r44_normal_4u()&&link_mode==1)ESP_LOGI(TAG,"R45 BLE guard free=%u largest=%u minimum=%u",(unsigned)free_i,(unsigned)largest_i,(unsigned)r45_min_block);
  if(free_i<r45_min_free||largest_i<r45_min_block){
   ESP_LOGE(TAG,"R10 BLE start refused: insufficient internal heap; return to native menu and retry");
   atomic_store(&state,5);vTaskDelete(NULL);return;
  }
  esp_err_t err=nimble_port_init();if(err!=ESP_OK){ESP_LOGE(TAG,"R04 NimBLE init rc=%d",(int)err);atomic_store(&state,5);vTaskDelete(NULL);return;}
  /* Change at runtime, not sdkconfig: keep the proven APP and other cores. */
  if(link_mode==2){int rc=ble_att_set_preferred_mtu(247);ESP_LOGI(TAG,"R11 preferred MTU 247 rc=%d",rc);if(rc)(void)ble_att_set_preferred_mtu(81);}
  else (void)ble_att_set_preferred_mtu(81);
  ble_hs_cfg.sync_cb=sync_cb;ble_hs_cfg.reset_cb=reset_cb;ble_svc_gap_init();ble_svc_gatt_init();
  int rc=ble_gatts_count_cfg(svcs);if(!rc)rc=ble_gatts_add_svcs(svcs);
  if(rc){ESP_LOGE(TAG,"R04 GATT rc=%d",rc);err=nimble_port_deinit();atomic_store(&state,err==ESP_OK?5:6);vTaskDelete(NULL);return;}
  ble_svc_gap_device_name_set("TamaNest 4U");
  if(xTaskCreatePinnedToCore(host,"tn4u-host",4096,NULL,5,NULL,0)!=pdPASS){ESP_LOGE(TAG,"R04 host task allocation failed");err=nimble_port_deinit();atomic_store(&state,err==ESP_OK?5:6);}
 }else{atomic_store(&state,shutdown_host()?4:6);}
 vTaskDelete(NULL);
}
#if CONFIG_HEAP_TRACING_STANDALONE   /* TamaNest 2026-12-27: diagnostic builds only - what a Bluetooth session leaves in internal RAM */
#include "esp_heap_trace.h"
#include "esp_memory_utils.h"
static heap_trace_record_t *s_bt_trace;
static void bt_trace_start(void){
 if(!s_bt_trace)s_bt_trace=heap_caps_calloc(1500,sizeof(heap_trace_record_t),MALLOC_CAP_SPIRAM);
 if(!s_bt_trace||heap_trace_init_standalone(s_bt_trace,1500)!=ESP_OK)return;
 heap_trace_start(HEAP_TRACE_LEAKS);
}
static void bt_trace_dump(void){
 heap_trace_stop();size_t n=heap_trace_get_count();
 for(size_t i=0;i<n;i++){heap_trace_record_t r;if(heap_trace_get(i,&r)!=ESP_OK)continue;
  if(!esp_ptr_internal(r.address))continue;
  char t[200];int k=0;for(int d=0;d<CONFIG_HEAP_TRACING_STACK_DEPTH&&k<(int)sizeof t-12;d++)k+=snprintf(t+k,sizeof t-k," %p",r.alloced_by[d]);
  ESP_LOGI(TAG,"BTTRACE left %p size %u by%s",r.address,(unsigned)r.size,t);}
}
#else
static void bt_trace_start(void){}
static void bt_trace_dump(void){}
#endif
static void release(void){
 r45_reserve_release();
 tc_tn4u_detach();
 if(lock){if(pm_acquired)esp_pm_lock_release(lock);esp_pm_lock_delete(lock);lock=NULL;pm_acquired=false;}
 if(mu){vSemaphoreDelete(mu);mu=NULL;}heap_caps_free(rxbuf);rxbuf=NULL;
 heap_caps_free(cardbuf);cardbuf=NULL;heap_caps_free(replybuf);replybuf=NULL;heap_caps_free(guestbuf);guestbuf=NULL;
 frame_cap=0;
 bt_trace_dump();
 ESP_LOGI(TAG,"R04 session %u released: internal %u -> %u (largest %u -> %u), PSRAM %u -> %u (largest %u -> %u)",session_count,(unsigned)base_i,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),(unsigned)base_li,(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),(unsigned)base_p,(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),(unsigned)base_lp,(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}
void tn4u_radio_room(bool need);   /* TamaNest 2027-01-02 (main.c): emulator memory to PSRAM while Bluetooth needs internal RAM, back after */
static bool start(void){
 tn4u_radio_room(true);
 bt_trace_start();
 link_mode=mode;
 if(r44_normal_4u()&&link_mode==1)r44_reset_app_protocol();
 base_i=heap_caps_get_free_size(MALLOC_CAP_INTERNAL);base_li=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
 base_p=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);base_lp=heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);session_count++;
 if(r44_normal_4u()&&link_mode==1)r45_reserve_start();
 frame_cap=mode==2?TN4U_MAX_CARD:TN4U_MAX_FRAME;
 rxbuf=heap_caps_malloc(frame_cap,MALLOC_CAP_SPIRAM);cardbuf=heap_caps_malloc(frame_cap,MALLOC_CAP_SPIRAM);
 if(mode==1)guestbuf=heap_caps_malloc(TN4U_MAX_FRAME,MALLOC_CAP_SPIRAM);
 if(mode==2)replybuf=heap_caps_malloc(TN4U_APDU_REPLY_CAP,MALLOC_CAP_SPIRAM);
 mu=xSemaphoreCreateMutex();
 if(!mu&&r45_start_reserve){r45_reserve_release();mu=xSemaphoreCreateMutex();}
 if(!rxbuf||!cardbuf||(mode==1&&!guestbuf)||(mode==2&&!replybuf)||!mu){ESP_LOGE(TAG,"R04 buffer allocation failed");release();return false;}
 tc_tn4u_begin(replybuf);tc_tn4u_peer_buffer(guestbuf,mode==1?TN4U_MAX_FRAME:0);new_link(BLE_HS_CONN_HANDLE_NONE);seen_epoch=epoch;synced=false;phase=0;atomic_store(&host_exited,false);atomic_store(&link_lost,false);atomic_store(&state,1);
 ESP_LOGI(TAG,"R04 starting mode=%u internal=%u largest=%u PSRAM=%u",mode,(unsigned)base_i,(unsigned)base_li,(unsigned)base_p);
 if(xTaskCreatePinnedToCore(control,"tn4u-start",4096,(void*)1,5,NULL,0)!=pdPASS){
  /* The protected hole can compete with task allocation. Fall back once
   * without the reservation, but never bypass the actual controller guard. */
  bool reserved=r45_start_reserve!=NULL;r45_reserve_release();
  if(reserved){
   ESP_LOGW(TAG,"R45 reserve released to allocate control task");
   if(xTaskCreatePinnedToCore(control,"tn4u-start",4096,(void*)1,5,NULL,0)==pdPASS)return true;
  }
  ESP_LOGE(TAG,"R04 start task allocation failed");release();atomic_store(&state,0);return false;
 }return true;
}
static void stop(void){
 if(atomic_load(&state)!=2)return;
 tc_tn4u_clear();phase=0;atomic_store(&state,3);
 if(xTaskCreatePinnedToCore(control,"tn4u-stop",4096,(void*)2,5,NULL,0)!=pdPASS){atomic_store(&state,2);atomic_store(&cancel,true);}
}
static bool notify(uint16_t c,uint8_t code,const uint8_t*p,size_t n){
 uint8_t b[20];if(n>15||!tn4u_header(b,code,n))return false;if(n)memcpy(b+5,p,n);
 struct os_mbuf*m=ble_hs_mbuf_from_flat(b,n+5);return m&&ble_gatts_notify_custom(c,txh,m)==0;
}
static bool dress_follow;
void tn4u_dress_follow(bool listen){dress_follow=listen;}
void tn4u_ble_begin(Emu *e,const char *rom_path){
 dress_follow=false;
 native_ready=false;boot_disabled=false;tc_tn4u_enable(false);
 if(atomic_load(&state)!=0){ESP_LOGE(TAG,"R05 previous host not released; restart required");return;}
 tc_tn4u_end();tc_tn4u_begin(NULL);last_allowed=false;link_start=last_payload=0;hold=(tn4u_hold){.down=true,.consumed=true};last_poll=activity=0;last_rf=retry=field_off=0;mode=phase=0;read_logged=false;
 atomic_store(&bump,false);atomic_store(&cancel,false);atomic_store(&permit,false);atomic_store(&ui_gate,false);atomic_store(&bump_busy,false);bump_left_room=false;bump_req_until=0;bump_retry_until=0;
 (void)e; native_ready=false;boot_start=0;room=(tn4u_room){0};room_root=browser_ret=0;known_r07=false;native_profile=NULL;native_screen=0;native_attempted=false;native_seen=0;r44_rearm_pending=false;r44_rearm_poll=0;r44_poll_at=0;
 FILE *flag=fopen("/sdcard/tn4u_disable.flag","rb");
 if(flag){fclose(flag);boot_disabled=true;ESP_LOGW(TAG,"R05 recovery: TN4U disabled by microSD flag");}
 else {
  ESP_LOGI(TAG,"R06 boot guard: no live ROM scanner");
  if(tn4u_profile_load_native(rom_path,&room,&room_root,&browser_ret,&native_profile))
   ESP_LOGI(TAG,"R06 PC profile: idle=%04x view=%04x browser=%08lx",room.idle,room.view,(unsigned long)browser_ret);
  else ESP_LOGW(TAG,"R06 no matching PC profile; BLE available, idle BUMP/card browser ACK not armed");
  known_r07=native_profile!=NULL;
  if(known_r07)ESP_LOGI(TAG,"R38 exact %s profile active; timed NFC fast path",native_profile->name);
 }
}
static void enable_native(Emu *e){
 (void)e;
 /* Never disassemble guest code in the emulator task. The R05 panic
  * occurred immediately after the browser scan, during room discovery. */
 tc_tn4u_exact(known_r07);tc_tn4u_enable(true);native_ready=true;
 ESP_LOGI(TAG,"R06 TN4U enabled after guest boot (no scanner)");
}
bool tn4u_ble_touch_allowed(void){return atomic_load(&permit);}
void tn4u_ble_touch_gate(bool enabled){
 bool was=atomic_exchange(&ui_gate,enabled);
 if(!enabled){atomic_store(&bump,false);if(was)hold=(tn4u_hold){.down=true,.consumed=true};}
}
void tn4u_ble_touch(bool down,unsigned long long now){
 if(!atomic_load(&ui_gate))return;
 if(tn4u_hold_update(&hold,now,down,atomic_load(&permit)))atomic_store(&bump,true);
}
/* TamaNest 2026-12-19: BUMP from the quick menu (GAME > BUMP) instead of a 2 s touch hold: the request waits up to
 * 4 s for the game to be ready (idle home room) and then starts the BUMP like the hold did. */
void tn4u_ble_bump_request(long long now){atomic_store(&ui_gate,true);bump_req_until=now+4000000;bump_retry_until=now+15000000;}
void tn4u_ble_cancel(void){atomic_store(&cancel,true);}
bool tn4u_ble_busy(void){return atomic_load(&state)!=0||atomic_load(&bump_busy);}
/* Only call on the guest task or while parked. Never infer a toy-to-toy
 * session from a phone/card polling loop or an unrecognised ROM. */
bool tn4u_online_idle(Emu *e)
{
 return native_profile && mem_read32(e,0x4ffc)==native_profile->root &&
    tn4u_room_idle(&room,e->a0ram,sizeof e->a0ram) &&
    tn4u_native_eligible(native_profile,e->a0ram,sizeof e->a0ram) &&
    e->lcd.disp_on && e->lcd.sleep_out && !e->flash_busy && !e->flash_autoselect &&
    tc_tn4u_field_ready();
}
char tn4u_online_offer(Emu *e)
{
 if(!native_ready || !native_profile || native_screen || boot_disabled ||
    !e->dev.nfc_pn512 || tn4u_ble_busy() || field_off || e->stopped)return 0;
 if(!e->a0ram[room.comm])dress_follow=false;
 // Only the visitor from the first completed Dress Up waits for a
 // second field-on edge. The other pet will issue its own ATR.
 if(dress_follow && e->a0ram[native_profile->session]==4 && tc_tn4u_field_ready())return 'l';
 if(tn4u_ble_touch_allowed() && tc_tn4u_field_ready() &&
    tn4u_room_idle(&room,e->a0ram,sizeof e->a0ram))return 'r';
 if(!e->a0ram[room.comm])return 0;
 return u4_mode(e->a0ram[native_profile->session],tc_dep_role());
}
void tn4u_ble_service(Emu*e,long long now){
 /* The UI task must not scan ROMs or initialise BLE before the guest opens.
  * Let the normal core finish booting. Never enable while flash status is active. */
 if(boot_disabled)return;
 if(!native_ready){
  if(atomic_load(&state)!=0)return;
  if(!boot_start)boot_start=now;
  if(now-boot_start<750000 || !e->lcd.disp_on || !e->lcd.sleep_out || e->stopped || e->flash_busy || e->flash_autoselect)return;
  enable_native(e);
 }

 unsigned ns=known_r07?tn4u_native_mode(native_profile,e->a0ram,sizeof e->a0ram,e->sp):0;
 if(known_r07&&ns!=native_screen){ESP_LOGI(TAG,"R07 native screen %u -> %u PC=%08lx SP=%04lx",native_screen,ns,(unsigned long)e->pc,(unsigned long)e->sp);native_screen=ns;native_attempted=false;r44_rearm_pending=false;if(ns)last_rf=now;}
 if(native_screen)native_seen=now;
 if(known_r07)tc_tn4u_select_mode(native_screen);
 unsigned observed=0,poll=tc_tn4u_poll(&observed);if(poll!=last_poll){last_poll=poll;r44_poll_at=now;if(!known_r07){if(mode!=observed)ESP_LOGI(TAG,"R04 native NFC poll mode=%u",observed);mode=observed;}last_rf=now;}
 if(known_r07&&native_screen)mode=native_screen;
 unsigned a=tc_tn4u_activity();if(a!=activity){activity=a;last_rf=now;}
 int st=atomic_load(&state);
 if(st==4||st==5){
  tc_tn4u_clear();release();atomic_store(&state,0);retry=now+2000000;tn4u_radio_room(false);
  if(r44_normal_4u()&&link_mode==1){
   r44_reset_app_protocol();
   /* A clean failed start is safe to retry, but do not hammer the heap. */
   if(st==5)retry=now+5000000;
   r44_schedule_rearm(poll);
   ESP_LOGI(TAG,"R44 4U APP host released state=%d native=%u attempted=%u",st,native_screen,(unsigned)native_attempted);
  }
  st=0;
 }
 bool room_ok=room_root&&mem_read32(e,0x4ffc)==room_root&&tn4u_room_idle(&room,e->a0ram,sizeof e->a0ram)&&(!known_r07||tn4u_native_eligible(native_profile,e->a0ram,sizeof e->a0ram));
 /* R09: passive field only; no Bluetooth during the native BUMP. */
 bool running=atomic_load(&bump_busy);
 if(running && now>=r37_next_trace && now-bump_start<=30000000){
  uint32_t p[6];tc_tn4u_bump_perf(p);
  ESP_LOGI(TAG,"R37 BUMP trace ms=%lld dt_ms=%lld cycles=%llu PC=%08lx SP=%08lx halt=%u irq=%lu samples=%lu hot=%08lx hits=%lu hot2=%08lx short_cycles=%lu tick_host_avg=%lu count=%u room=%u root=%08lx idle=%u view=%u comm=%u notice=%u",
    (now-bump_start)/1000,(now-r37_prev_time)/1000,(unsigned long long)(e->cycles-r37_prev_cycles),
    (unsigned long)e->pc,(unsigned long)e->sp,(unsigned)e->halted,(unsigned long)e->pending_irq,
    (unsigned long)p[0],(unsigned long)p[1],(unsigned long)p[2],(unsigned long)p[5],(unsigned long)p[3],(unsigned long)p[4],
    (unsigned)(tn4u_native_bump_count(native_profile,e->a0ram,sizeof e->a0ram)),(unsigned)room_ok,(unsigned long)mem_read32(e,0x4ffc),
    (unsigned)e->a0ram[room.idle],(unsigned)e->a0ram[room.view],(unsigned)e->a0ram[room.comm],(unsigned)e->a0ram[room.notice]);
  r37_prev_cycles=e->cycles;r37_prev_time=now;r37_next_trace=now+1000000;
 }
 if(running){
  if(!room_ok&&!bump_left_room){
   bump_left_room=true;ESP_LOGI(TAG,"R36B BUMP left room elapsed_ms=%lld cycles=%llu PC=%08lx",(now-bump_start)/1000,(unsigned long long)(e->cycles-bump_cycles),(unsigned long)e->pc);
  }
  if(field_off){
   bool ready=tc_tn4u_field_off_ready();
   bool expired=e->cycles-bump_cycles>=90000000ULL||now>=field_off;
   if(ready||expired){
    uint32_t rf=tc_tn4u_bump_rf_state();tc_tn4u_field(e,false);field_off=0;
    ESP_LOGI(TAG,"R36B BUMP field off reason=%s elapsed_ms=%lld cycles=%llu RF=%08lx PC=%08lx",ready?"guest-ready":"legacy-timeout",(now-bump_start)/1000,(unsigned long long)(e->cycles-bump_cycles),(unsigned long)rf,(unsigned long)e->pc);
   }else if(!bump_left_room&&now-bump_start>=1000000&&now<bump_retry_until){
    /* TamaNest 2026-12-19: the game did not take the BUMP within 1 s (it was busy, e.g. an animation the C press for
     * the quick menu started): field off and try again once the home room is ready (until 15 s after the request) */
    tc_tn4u_field(e,false);field_off=0;tc_tn4u_bump_end();atomic_store(&bump_busy,false);running=false;last_rf=now;
    atomic_store(&ui_gate,true);bump_req_until=bump_retry_until;
    ESP_LOGI(TAG,"BUMP: the game did not answer, trying again");
   }else if(!bump_wait_logged&&now-bump_start>=1000000){
    bump_wait_logged=true;ESP_LOGI(TAG,"R36B BUMP still waiting elapsed_ms=%lld cycles=%llu RF=%08lx PC=%08lx",(now-bump_start)/1000,(unsigned long long)(e->cycles-bump_cycles),(unsigned long)tc_tn4u_bump_rf_state(),(unsigned long)e->pc);
   }
  }
  uint32_t count=tn4u_native_bump_count(native_profile,e->a0ram,sizeof e->a0ram);
  if(count!=bump_counter&&!bump_count_seen){
   bump_count_seen=true;ESP_LOGI(TAG,"R36B BUMP native count %u -> %u elapsed_ms=%lld cycles=%llu PC=%08lx",(unsigned)bump_counter,(unsigned)count,(now-bump_start)/1000,(unsigned long long)(e->cycles-bump_cycles),(unsigned long)e->pc);
  }
  if((bump_left_room||count!=bump_counter)&&room_ok){
   if(field_off){tc_tn4u_field(e,false);field_off=0;ESP_LOGI(TAG,"R36B BUMP field off reason=room-return elapsed_ms=%lld",(now-bump_start)/1000);}
   tc_tn4u_bump_end();atomic_store(&bump_busy,false);running=false;last_rf=now;
   bump_retry_until=0;ESP_LOGI(TAG,"R36B BUMP returned count=%u -> %u skipped=%lu elapsed_ms=%lld",(unsigned)bump_counter,(unsigned)count,(unsigned long)(tc_tn4u_skipped()-bump_skip),(now-bump_start)/1000);
  }
 }
 if(known_r07&&room_ok&&st==0&&!running&&!native_screen&&e->lcd.disp_on&&e->lcd.sleep_out)tc_tn4u_resume_idle(e);
 bool allowed=known_r07&&room_ok&&st==0&&!running&&!native_screen&&!field_off&&e->lcd.disp_on&&e->lcd.sleep_out&&!e->stopped&&!e->flash_busy&&!e->flash_autoselect&&(!last_rf||now-last_rf>2000000)&&tc_tn4u_field_ready();
 if(allowed!=last_allowed){last_allowed=allowed;ESP_LOGI(TAG,"R09 idle touch %s",allowed?"enabled":"disabled");}
 atomic_store(&permit,allowed);
 if(bump_req_until){if(allowed){bump_req_until=0;atomic_store(&bump,true);}else if(now>=bump_req_until){bump_req_until=0;atomic_store(&ui_gate,false);ESP_LOGI(TAG,"BUMP request: the game was not ready (home room, awake)");}}
 if(atomic_exchange(&bump,false)&&allowed&&atomic_load(&ui_gate)){
  atomic_store(&bump_busy,true);running=true;bump_left_room=false;bump_count_seen=false;bump_wait_logged=false;bump_start=now;bump_cycles=e->cycles;bump_skip=tc_tn4u_skipped();bump_counter=tn4u_native_bump_count(native_profile,e->a0ram,sizeof e->a0ram);
  r37_prev_cycles=e->cycles;r37_prev_time=now;r37_next_trace=now+1000000;
  tc_tn4u_field(e,true);field_off=now+30000000;atomic_store(&permit,false);ESP_LOGI(TAG,"R36B BUMP field on");
 }
 bool abort=atomic_exchange(&cancel,false);
 /* Consume both edges for the normal 4U APP, including simultaneous C
  * and disconnect; neither edge belongs to the next clean session. */
 if(r44_normal_4u()&&link_mode==1){bool lost=atomic_exchange(&link_lost,false);abort=abort||lost;}
 else abort=abort||atomic_exchange(&link_lost,false);
 abort=abort||!e->lcd.disp_on||!e->lcd.sleep_out||e->stopped;
 if(abort){last_rf=0;if(field_off){tc_tn4u_field(e,false);field_off=0;}}
 if(st==0){
  if(r44_rearm_pending && r44_normal_4u() && native_screen==1 &&
     !abort&&!running&&!field_off&&now>=retry && poll!=r44_rearm_poll &&
     r44_poll_at && now-r44_poll_at<2000000){
   r44_rearm_pending=false;native_attempted=false;last_rf=now;
   ESP_LOGI(TAG,"R44 4U APP rearmed after fresh native poll=%u",poll);
  }
  bool ready=known_r07?(native_screen!=0&&!native_attempted):((mode==1||mode==2)&&last_rf&&now-last_rf<2000000);
  if(!abort&&!running&&!field_off&&ready&&now>=retry){
   link_start=last_payload=last_rf=now;if(known_r07)native_attempted=true;
   if(!start()){
    tn4u_radio_room(false);
    retry=now+2000000;
    if(r44_normal_4u()&&link_mode==1){retry=now+5000000;r44_schedule_rearm(poll);}
   }
  }return;
 }
 if(st!=2){
  /* In STARTING we still need to cancel the eventual host; in STOPPING
   * it is already being torn down. Keep Plus/Spot behaviour unchanged. */
  if(abort&&(!(r44_normal_4u()&&link_mode==1)||st==1))atomic_store(&cancel,true);
  return;
 }
 /* Native reader alternates Type A/F, and the phone opens several RF
  * sessions. Do not shut down while its reader is still running or
  * while the phone is staging bytes. Screen-off/C/disconnect stop now. */
 if(known_r07&&negotiated==1&&tap==2&&phase==4&&!native_screen){
  ESP_LOGI(TAG,"R09 native app session complete; skipped=%lu",(unsigned long)tc_tn4u_skipped());last_rf=0;stop();return;
 }
 if(abort||(known_r07&&!native_screen&&phase!=5&&now-native_seen>1500000)||(phase&&mode!=negotiated&&native_screen)||(phase!=5&&room_ok&&!tc_tn4u_rf_open()&&now-native_seen>1500000)||!last_rf||
    (!known_r07 && phase==0 && !tc_tn4u_rf_open() && now-last_rf>12000000) ||
    (!known_r07 && phase==1 && !tc_tn4u_rf_open() && now-last_rf>30000000 && now-last_payload>30000000) ||
    ((phase==2||phase==3||phase==4) && now-last_rf>15000000 && now-last_payload>15000000) ||
    now-link_start>180000000){ESP_LOGI(TAG,"R08 closing mode=%u phase=%u native=%u abort=%d PC=%08lx polls=%u RF=%u idle_ms=%lld payload_ms=%lld",mode,phase,native_screen,(int)abort,(unsigned long)e->pc,last_poll,activity,(now-last_rf)/1000,(now-last_payload)/1000);last_rf=0;stop();return;}
 xSemaphoreTake(mu,portMAX_DELAY);
 uint16_t c=conn;bool enabled=sub,bad=malformed;unsigned ep=epoch;uint8_t code=0,version=0;size_t n=0;
 if(ep!=seen_epoch){seen_epoch=ep;tc_tn4u_clear();phase=0;negotiated=0;tap=1;peer_acked=false;tx_pos=tx_len=0;read_logged=false;}
 if(pending){last_payload=now;code=op;n=len;if(n==1)version=rxbuf[0];if(code==TN4U_PHONE_DATA&&phase==1&&n<=frame_cap)memcpy(cardbuf,rxbuf,n);pending=false;}
 xSemaphoreGive(mu);
 if(bad){ESP_LOGW(TAG,"R08 malformed BLE stream");stop();return;}
 if(code&&enabled&&c!=BLE_HS_CONN_HANDLE_NONE){
  if(code==TN4U_HELLO&&n==1&&(version==1||version==2)&&mode==version&&phase==0){tap=1;negotiated=version;ESP_LOGI(TAG,"R04 HELLO version=%u",version);if(notify(c,TN4U_HELLO_ACK,&version,1)&&notify(c,TN4U_READY,&tap,1))phase=1;else stop();}
  else if(code==TN4U_PHONE_DATA&&phase==1&&mode==1&&tc_tn4u_peer_stage(cardbuf,n)){phase=2;peer_acked=false;ESP_LOGI(TAG,"R08 app NDEF staged tap=%u bytes=%u",tap,(unsigned)n);}
  else if(code==TN4U_PHONE_DATA&&phase==1&&mode==2&&tc_tn4u_stage(cardbuf,n)){phase=2;read_logged=false;card_size=n;card_confirmed=false;ESP_LOGI(TAG,"Validated card staged: %u bytes",(unsigned)n);}
  else if(code==TN4U_CANCEL){stop();return;}
  else{static const uint8_t msg[]="Unsupported";(void)notify(c,TN4U_ERROR,msg,sizeof msg-1);stop();return;}
 }
 if(phase==2&&negotiated==1&&enabled&&c!=BLE_HS_CONN_HANDLE_NONE){
  if(tc_tn4u_peer_failed()){ESP_LOGW(TAG,"R08 native peer protocol failed tap=%u",tap);stop();return;}
  if(!peer_acked&&tc_tn4u_peer_ack()){peer_acked=notify(c,TN4U_GUEST_ACK,&tap,1);if(peer_acked)ESP_LOGI(TAG,"R08 native SNEP ACK tap=%u",tap);}
  size_t nout=0;if(peer_acked&&tc_tn4u_peer_done(&nout)){tx_len=nout;tx_pos=0;done_poll=last_poll;phase=3;ESP_LOGI(TAG,"R08 native NDEF reply tap=%u bytes=%u",tap,(unsigned)nout);}
 }
 if(phase==3&&enabled&&c!=BLE_HS_CONN_HANDLE_NONE){
  uint8_t b[20],h[5];tn4u_header(h,TN4U_GUEST_NDEF,tx_len);size_t k=tx_len+5-tx_pos;if(k>sizeof b)k=sizeof b;
  for(size_t i=0;i<k;i++){size_t j=tx_pos+i;b[i]=j<5?h[j]:guestbuf[j-5];}
  struct os_mbuf*m=ble_hs_mbuf_from_flat(b,k);
  if(m&&ble_gatts_notify_custom(c,txh,m)==0){tx_pos+=k;last_rf=now;if(tx_pos==tx_len+5){tc_tn4u_clear();phase=4;}}
 }
 if(phase==4&&last_poll!=done_poll&&enabled&&c!=BLE_HS_CONN_HANDLE_NONE&&tap<255){uint8_t next=tap+1;if(notify(c,TN4U_READY,&next,1)){tap=next;phase=1;ESP_LOGI(TAG,"R08 ready tap=%u",tap);}}
 if(phase==2&&negotiated==2&&tc_tn4u_card_read()){
  if(!read_logged){read_logged=true;ESP_LOGI(TAG,"R04 complete card RF read; awaiting native browser");}
  if(!card_confirmed&&browser_ret&&card_size>=71&&card_size<=TN4U_MAX_CARD&&!e->flash_busy&&!e->flash_autoselect&&tn4u_browser_active(browser_ret,e->a0ram,sizeof e->a0ram,e->sp)){
   /* The exact R07 call is after the ROM's checksum/type checks. Avoid
    * scanning live mapped flash on ESP32-S3 (R05 LoadStoreError). */
   if(known_r07)card_confirmed=true;
   /* Unknown sidecar profiles are not trusted to acknowledge cards. */
  }
  if(card_confirmed&&enabled&&c!=BLE_HS_CONN_HANDLE_NONE&&notify(c,TN4U_GUEST_ACK,&tap,1)){
   ESP_LOGI(TAG,"R04 native browser confirmed; card ACK sent");phase=5;last_payload=now;
  }
 }
 if(phase==5&&now-last_payload>1000000){last_rf=0;stop();}
}
void tn4u_ble_end(void){
 native_ready=false;r44_rearm_pending=false;tc_tn4u_enable(false);
 atomic_store(&permit,false);atomic_store(&ui_gate,false);atomic_store(&bump,false);atomic_store(&cancel,false);atomic_store(&bump_busy,false);
 while(atomic_load(&state)==1||atomic_load(&state)==3)vTaskDelay(1);
 if(atomic_load(&state)==2){stop();while(atomic_load(&state)==3)vTaskDelay(1);}
 if(atomic_load(&state)==2)atomic_store(&state,shutdown_host()?4:6);
 if(atomic_load(&state)==6){ESP_LOGE(TAG,"R04 teardown failed; refusing to free live host resources; restart required");return;}
 tc_tn4u_end();if(atomic_load(&state)!=0||mu)release();atomic_store(&state,0);
}
