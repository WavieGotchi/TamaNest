/* SPDX-License-Identifier: GPL-3.0-or-later
 * Included from dmc_session.inc. The UI owns the paused guest exactly as in
 * the Bank. Do not run a socket on the ESP-NOW or emulator task. */
#include "esp_transport.h"
#include "esp_transport_ssl.h"
#include "esp_transport_ws.h"
#include "esp_crt_bundle.h"
/* (TamaNest 2027-01-01, owner: the colours follow the menu THEME) the boxes: the mid shade on light themes, the darker
 * highlight shade in DARK MODE, where the mid shade is light and the text would not stand out on it */
#define DCN_BOX (menu_dark() ? 3 : 1)
static void dc_net_big(int x,int y,const char *s)
{
    int w=(int)strlen(s)*16;
    if(x<0)x=(VL-w)/2;
    /* Double the existing 8x8 font in place, bottom-right first. */
    vlcd_text(x,y,s,2);
    for(int r=7;r>=0;r--) for(int j=w/2-1;j>=0;j--){
        uint8_t c=s_vlcd[(y+r)*VL+x+j];
        vlcd_rect(x+j*2,y+r*2,2,2,c);
    }
}
static void dc_net_card(const char *title,const char *big,const char *bottom)
{
#if TL_DEVLOG
    ESP_LOGI(TAG,"ONLINE screen: %s | %s | %s",title,big?big:"",bottom?bottom:"");
#endif
    /* (TamaNest 2027-01-01, owner) while something goes on in the background the SPIN egg turns under the box, so the
     * screen never looks frozen; a question (B ...) or an error has none */
    const bool busy=big && strcmp(big,"ERROR") && !(big[0]=='B' && (big[1]==' ' || big[1]==':'));
    if(!busy)netegg_stop();
    if(s_neg_mtx)xSemaphoreTake(s_neg_mtx,portMAX_DELAY);
    s_neg_drawing=true;
    vlcd_clear(0);
    s_neg_drawing=false;
    {   /* the egg sits top left, beside the title (owner 2027-01-01): a long title starts right of it */
        const int tw=(int)strlen(title)*8;
        if(busy && (VL-tw)/2<NEG_X1+2)vlcd_text(NEG_X1+2,19,title,2);
        else vlcd_text_center(19,title,2);
    }
    vlcd_rect(6,52,148,48,DCN_BOX);
    dc_net_big(-1,68,big);
    vlcd_text_center(130,bottom,2);
    netegg_begin(busy);
    vlcd_present();
    if(s_neg_mtx)xSemaphoreGive(s_neg_mtx);
}
/* (TamaNest 2027-01-01, owner) what an online error means, in words a player understands; the original code stays
 * in the log */
static const char *net_err_text(const char *e)
{
    if(!e)return "";
    static const struct { const char *code, *text; } M[]={
        {"TIMEOUT","TIMED OUT"},{"NET TIMEOUT","TIMED OUT"},
        {"LINK FAILED","CONNECTION LOST"},{"DISCONNECTED","CONNECTION LOST"},{"EARLY END","CONNECTION LOST"},
        {"ROOM CLOSED","FRIEND LEFT"},
        {"BAD CODE","ROOM NOT FOUND"},{"CODE OR MODE","ROOM NOT FOUND"},{"HTTP 404","ROOM NOT FOUND"},
        {"SAVE BUFFER BUSY","BUSY, TRY AGAIN"},{"SERVER ERROR","SERVER PROBLEM"},{"SYNC PS SERVER","SERVER PROBLEM"},
        {"DNS FAILED","SERVER UNREACHABLE"},{"TCP CONNECT","SERVER UNREACHABLE"},
    };
    const char *t=NULL;
    for(unsigned i=0;i<sizeof M/sizeof M[0] && !t;i++)if(!strcmp(e,M[i].code))t=M[i].text;
    if(!t && (strstr(e,"LOW MEM") || strstr(e,"LOW RAM")))t="NOT ENOUGH MEMORY";
    if(!t && (!strncmp(e,"SYNC",4) || !strncmp(e,"BAD ",4)))t="LINK ERROR, RETRY";
    if(!t && (!strncmp(e,"CERT ",5) || !strncmp(e,"TLS ",4) || !strncmp(e,"NET ",4) || !strncmp(e,"LINK ",5)))t="SERVER UNREACHABLE";
    if(!t && !strncmp(e,"HTTP 5",6))t="SERVER PROBLEM";
    if(!t && !strncmp(e,"HTTP 4",6))t="SERVER REFUSED";
    if(!t)return e;
    ESP_LOGW(TAG,"Online: %s (shown as %s)",e,t);
    return t;
}
static bool dc_net_cancel(void)
{
    return (keys_poll()&4) || s_low_exit || s_power_req ||
      (s_bat_pct>=0 && s_bat_pct<=LOW_BAT_PCT && !s_bat_chg && !s_low_ack);
}
/* A moves focus and B selects. C backs out. One hit per touch, even if
 * the finger remains on the panel while changing screens. */
static const char *u4_title(char mode)
{
    switch(mode){
    case 'g':return "4U GREETING";
    case 'r':return "4U RECEIVE";
    case 'd':return "4U DRESS UP";
    case 's':case 'l':return "4U DRESS UP 2";
    case 'a':case 'm':return "4U PROPOSE";
    case 'p':return "4U PHOTO";
    default:return "4U EXCHANGE";
    }
}
static bool dc_net_choose(char pin[7],uint8_t mode)
{
    // P's assigns roles and the room size in its own PLAY menu.
    if(mode>='2' && mode<='4')return true;
#if TL_NETTEST
    if(s_net_auto=='H'){pin[0]=0;s_net_auto_b=true;return true;}
#if TL_AUTOTEST == 22
    if(s_net_auto=='J'){pin[0]=0;s_net_auto_b=true;return nettest_code(pin);}   /* (the room code from the Mac) */
#endif
#endif
    /* (2027-01-01) P's PLAY > GO PLAY can only join a room (the host is the toy on INVITE): straight to the room code.
     * It showed HOST / JOIN under the Xros Wars title ('W' is both), and HOST always ended in HTTP 400. */
    const bool psgo=mode=='W' && s_emu && id_kind==M_PS;
    bool held=true,pad=mode=='?'||psgo,redraw=true;
    int focus=0,n=0;
#ifdef TN_MEETS_TASK
    const bool quick=true;
    int old_focus=-1,old_count=0;
#else
    const bool quick=false;
#endif
    int64_t end=esp_timer_get_time()+90000000;
    while (esp_timer_get_time()<end && !s_power_req && !s_low_exit){
        if(redraw){
            vlcd_clear(0);
            if(!pad){
                const char *title=mode=='K'?"M!X ONLINE":mode=='Z'?"MEETS / ON ONLINE":
                    mode=='J'?"JOGRESS ONLINE":
                    mode=='W'?"XROS WARS ONLINE":
                    dmc_word_port(mode)?"COLOR 20TH ONLINE":
                    mode==DMC_PORT_PEN?"PENDULUM ONLINE":
                    mode==DMC_PORT_COLOR?"DIGIMON ONLINE":
                    mode>='a' && mode<='z'?u4_title(mode):
                    mode=='U'?"P'S + iD L PLAY":
                    mode=='B'?"P'S + iD L PROPOSE":
                    mode=='X'?"iD / iD L + COLOR":
                    mode=='Y'?"iD + HEXAGONTCHI":
                    mode=='S'?"P'S EXCHANGE GIVE":
                    mode=='N'?"P'S EXCHANGE RECEIVE":
                    mode=='A'?"P'S PROPOSE":
                    mode=='O'?"VISIT - HOST IS HOME":
                    mode=='Q'?"P'S GOODBYE":
                    mode=='H'?"HEXAGONTCHI ONLINE":
                    mode=='I'||mode=='V'?"iD ONLINE":
                    mode=='L'?"iD L PLAY ONLINE":
                    mode=='F'?"iD L PHOTO ONLINE":
                    mode=='G'||mode=='R'?"iD L ITEM ONLINE":
                    mode=='M'?"iD L PROPOSE ONLINE":"PLUS COLOR ONLINE";
                vlcd_text_center(9,title,2);
                for(int k=0;k<2;k++){
                    vlcd_rect(4,29+k*54,152,49,DCN_BOX);
                    if(focus==k)vlcd_frame(4,29+k*54,152,49,2);
                    dc_net_big(-1,45+k*54,k?"JOIN":"HOST");
                }
                vlcd_text_center(143,mode>='a' && mode<='z'?"C  BACK":"C  LOCAL",2);
            }else{
                char digits[]="------";
                memcpy(digits,pin,n);
                dc_net_big(-1,6,digits);
                for(int k=0;k<12;k++){
                    int x=(k%3)*160/3,y=28+(k/3)*33;
                    int d=dc_net_digit(k);
                    char s[2]={(char)('0'+d),0};
                    vlcd_rect(x+1,y+1,51,31,DCN_BOX);
                    if(focus==k)vlcd_frame(x+1,y+1,51,31,2);
                    if(d>=0)dc_net_big(x+18,y+8,s);
                    else vlcd_text(x+16,y+12,k==9?"DEL":"OK",2);
                }
            }
#ifdef TN_MEETS_TASK
            if(quick && pad && old_focus>=0){
                on_pad_mask=on_pad_delta(old_focus,old_count,focus,n);
                if(on_pad_mask)vlcd_present();
                on_pad_mask=0;
            }else vlcd_present();
            old_focus=pad?focus:-1;old_count=n;
#else
            vlcd_present();
#endif
            redraw=false;
        }
        unsigned interval=pdMS_TO_TICKS(quick?4:10);
        vTaskDelay(interval?interval:1);
        uint8_t key=keys_poll();
        int x=0,y=0;
        bool down=touch_panel(&x,&y);
        int hit=down && !held ? dc_net_hit(pad,x/3,y/3) : -1;
        held=down;
        if(key&4){
            if(!pad || mode=='?' || psgo)return false;
            n=0;pin[0]=0;focus=1;pad=false;redraw=true;continue;
        }
        if(key&1){focus=(focus+1)%(pad?12:2);redraw=true;continue;}
        if(key&2)hit=focus;
        if(hit<0)continue;
        focus=hit;redraw=true;
        if(!pad){
            if(!hit)return true;
            pad=true;focus=0;continue;
        }
        if(hit==11){if(n==6)return true;continue;}
        if(hit==9){if(n)pin[--n]=0;continue;}
        if(n<6){
            pin[n++]=(char)('0'+dc_net_digit(hit));
            pin[n]=0;
            if(n==6)focus=11;
        }
    }
    return false;
}
static bool dc_net_send(esp_transport_handle_t ws,char *p,int n)
{
    /* IDF masks the bytes in place before restoring them. Always use RAM. */
    return esp_transport_ws_send_raw(ws,WS_TRANSPORT_OPCODES_FIN|WS_TRANSPORT_OPCODES_TEXT,
                                     p,n,2000)==n;
}
enum { DC_BINARY=2 }; // WebSocket binary data opcode
static int dc_net_frame(esp_transport_handle_t ws,char *p,int cap,bool *binary)
{
    int m=esp_transport_poll_read(ws,18);
    if(m<=0)return m;
    int n=esp_transport_read(ws,p,cap,1500);
    /* With control propagation off the IDF answers ping and consumes pong
     * internally. Both return zero with a cleared frame header. */
    if(n==0 && esp_transport_ws_get_read_opcode(ws)==WS_TRANSPORT_OPCODES_NONE)return 0;
    if(n<1)return -1;
    int size=esp_transport_ws_get_read_payload_len(ws);
    int op=esp_transport_ws_get_read_opcode(ws);
    if(size<n || size>cap || !esp_transport_ws_get_fin_flag(ws) ||
       (op!=WS_TRANSPORT_OPCODES_TEXT && !(binary && op==DC_BINARY)))return -1;
    if(binary)*binary=op==DC_BINARY;
    while(n<size){
        m=esp_transport_read(ws,p+n,size-n,1500);
        if(m<=0)return -1;
        n+=m;
    }
    p[n]=0;
    return n;
}
static int dc_net_read(esp_transport_handle_t ws,char *p,int cap)
{
    return dc_net_frame(ws,p,cap,NULL);
}
static const char *dc_net_exchange(esp_transport_handle_t ws,void *context,const char *pin)
{
    DcBattle *b=context;
    char in[34],out[34];
    bool paired=false,asked=false,code=false,released=false;
    bool jog=b->mode==DMC_PORT_JOGRES;
    int64_t until=esp_timer_get_time()+12000000;
    while(!b->done){
        if(esp_timer_get_time()>=until)return "TIMEOUT";
        if(dc_net_cancel()){
            out[0]='X';dc_net_send(ws,out,1);return "CANCELLED";
        }
        if(!(s_keys&2))released=true;
        if(paired && released && !asked && !b->started && (s_keys&2)){
            out[0]='B';
            if(!dc_net_send(ws,out,1))return "LINK FAILED";
            asked=true;
            if(jog)dc_net_card("JOGRESS","WAITING..","FOR YOUR FRIEND");
        }
        int n=dc_net_read(ws,in,33);
        if(n<0)return "DISCONNECTED";
        if(!n)continue;
        if(n==7 && *in=='C' && !pin[0] && !code && !paired){
            for(int j=1;j<=6;j++)if(in[j]<'0'||in[j]>'9')return "BAD CODE";
            code=true;
            dc_net_card("ROOM CODE",in+1,"SHARE IT   C:BACK");
            until=esp_timer_get_time()+93000000;
        }else if(n==1 && *in=='R' && !paired && (code||pin[0])){
            paired=true;
            released=!(s_keys&2);
            dc_net_card(jog?"JOGRESS":"CONNECTED",jog?"B:FUSE?":"B:START",jog?"B ON BOTH  C:BACK":"C:CANCEL");
            until=esp_timer_get_time()+34000000;
        }else{
            if(n==1 && *in=='E')return "SYNC ERROR";
            if(n==1 && *in=='X')return "ROOM CLOSED";
            if(!paired)return "LINK FAILED";
            if(!b->started){
                if(jog && !asked)return "NOT CONFIRMED";
                dc_net_card("ONLINE","SYNCING..",jog?"JOGRESS":"BATTLE");
                until=esp_timer_get_time()+19000000;
            }
            int send=dc_net_step(b,in,n,out);
            if(send<0)return "SYNC ERROR";
            if(send && !dc_net_send(ws,out,send))return "LINK FAILED";
        }
    }
    return NULL;
}
#include "esp_tls.h"
#include <stdio.h>
#ifndef DC_ROOM_HOST   /* (TamaNest 2026-12-31: main.c gives online_host(), which our website can change) */
#define DC_ROOM_HOST "tamanest-link.tamanest.workers.dev"
#endif
static char dc_net_detail[21];
#ifdef TN_PLUS_TASK
#include "psa/crypto.h"
static const char colour_tls_ram[]="TLS LOW RAM 008D";
#endif
static void dc_net_diagnose(char dst[21],esp_err_t e,esp_err_t tls,int code,int flags,int status)
{
    if(status==404)strcpy(dst,"CODE OR MODE");
    else if(status==429)strcpy(dst,"TRY LATER");
    else if(status==503)strcpy(dst,"ROOM BUSY");
    else if(flags)snprintf(dst,21,"CERT %04X",(unsigned)flags&65535u);
    else if(tls==ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME)strcpy(dst,"DNS FAILED");
    else if(tls==ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST)strcpy(dst,"TCP CONNECT");
    else if(tls==ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT || e==ESP_ERR_TIMEOUT)strcpy(dst,"NET TIMEOUT");
    else if(e==ESP_ERR_NO_MEM || tls==ESP_ERR_NO_MEM)strcpy(dst,"NET LOW MEMORY");
    else if(code)snprintf(dst,21,"TLS %04X",(unsigned)(code<0?0u-(unsigned)code:(unsigned)code)&65535u);
    else if(tls>0)snprintf(dst,21,"NET %04X",(unsigned)tls&65535u);
    else if(status>0 && status!=101)snprintf(dst,21,"HTTP %d",status);
    else snprintf(dst,21,"LINK %04X",(unsigned)e&65535u);
    ESP_LOGW(TAG,"[R85] %s e=%x tls=%x code=%d flags=%x status=%d",dst,(unsigned)e,
             (unsigned)tls,code,(unsigned)flags,status);
}


#ifdef ESP_PLATFORM
/* The color Tamagotchi buffer is idle in DMC. Guarantee a replacement
 * BEFORE yielding it to Wi-Fi, so a fragmented heap cannot force a reset.
 * Never release DMC's own buffers or touch another active emulator. */
static bool dc_borrowed;
static void dc_net_memory(Dmc *d)
{
    if(!d || d!=dc_guest || dc_state()!=DC_PAUSED || !s_dmc_active || dc_borrowed ||
       s_emu || s_t18 || s_cls || s_emu_lent || s_bt_lent || !s_emu_buf ||
       !esp_ptr_internal(s_emu_buf))return;
    portal_prepare();
    Emu *alternate=heap_caps_calloc(1,sizeof(Emu),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!alternate)return;
    Emu *idle=s_emu_buf;
    s_emu_buf=alternate;
    heap_caps_free(idle);
    dc_borrowed=true;
}
static void dc_net_return(void)
{
    if(!dc_borrowed || !s_emu_buf || s_emu || s_t18 || s_cls || s_emu_lent || s_bt_lent)return;
    MENU_BAND(false);   /* (TamaNest 2027-01-01) the ONLINE screens' menu send buffer (15 KB) sat inside the space */
    for(int i=0;i<5;i++){
        Emu *fast=heap_caps_calloc(1,sizeof(Emu),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        if(fast){
            Emu *old=s_emu_buf;
            s_emu_buf=fast;
            heap_caps_free(old);
            dc_borrowed=false;
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    ESP_LOGW(TAG,"[R85] idle emulator buffer kept in PSRAM");
}
#endif
#ifdef ESP_PLATFORM
/* TLS negotiation gets its own internal stack. Do not access the transport
 * or release the job on the UI stack until the connect call has returned. */
typedef struct {
    esp_transport_handle_t ws;
    int result;
    uint32_t finished;
    bool parked;
} DcDial;
static void dc_net_dial_task(void *arg)
{
    DcDial *job=(DcDial *)arg;
    job->result=esp_transport_connect(job->ws,DC_ROOM_HOST,443,15000);
    bool parked=job->parked;
    __atomic_store_n(&job->finished,1,__ATOMIC_RELEASE);
    if(!parked)vTaskDelete(NULL);
}
#endif
typedef const char *(*RoomExchange)(esp_transport_handle_t,void *,const char *);
static const char *dc_net_room(uint8_t mode,const char *pin,void *context,RoomExchange exchange)
{
#ifdef TN_4U_TASK
    if(u4_returning(mode))dc_net_card(u4_title(mode),"SERVER..","REJOINING  C:BACK");
    else
#endif
    dc_net_card(pin[0]?"JOIN A ROOM":"HOST A ROOM","SERVER..","C:CANCEL");
    esp_transport_handle_t ssl=esp_transport_ssl_init();
    if(!ssl)return "TLS LOW MEMORY";
    esp_transport_ssl_crt_bundle_attach(ssl,esp_crt_bundle_attach);
    esp_transport_ssl_set_addr_family(ssl,ESP_TLS_AF_INET);
    esp_transport_handle_t ws=esp_transport_ws_init(ssl);
    const char *error="WSS LOW MEMORY";
    if(ws){
        /* Register in the upgrade. Never log the PIN or put it in the URL. */
        char header[64];
        bool four=mode>='a' && mode<='z';
        // W is also used by the group keypad. Route by exchange first.
        bool battle=exchange==dc_net_exchange;
        bool ps=!battle && (strchr("WSNAOQ",mode)!=NULL || (mode>='2' && mode<='4'));
        bool stream=strchr("IVLGRFMUB",mode)!=NULL;
#ifdef TN_4U_TASK
        if(four && u4_returning(mode))
            snprintf(header,sizeof header,"X-TamaNest: VZ%c%.6s%.32s\r\n",mode,pin,u4_dress.key);
        else
#endif
        snprintf(header,sizeof header,"X-TamaNest: %s%c%c%.6s\r\n",four?"V":stream?"9":ps?"P":"",pin[0]?'J':'H',four?'n':mode,pin);
        esp_transport_ws_set_path(ws,mode=='K'?"/mix":mode=='Z'?"/meets":battle?"/battle":four?"/4u":stream?"/id":ps?"/ps":"/plus-color");
#if TL_DEVLOG
        ESP_LOGI(TAG,"Online room: mode '%c' (0x%02x), %s, route %s",mode>=32&&mode<127?mode:'?',mode,pin[0]?"join":"host",
                 mode=='K'?"/mix":mode=='Z'?"/meets":battle?"/battle":four?"/4u":stream?"/id":ps?"/ps":"/plus-color");
#endif
        if(esp_transport_ws_set_headers(ws,header)!=ESP_OK)goto cleanup;
        int rc;
#ifdef ESP_PLATFORM
        DcDial job={.ws=ws};
#ifdef TN_PLUS_TASK
        // The Plus guest is between frames. Reuse its 16 KiB stack for TLS.
        if(!battle && mode!='Z' && !(mode=='K' && s_t18)){
            job.parked=true;
            plus_dispatch(dc_net_dial_task,&job);
        }else
#endif
        if(xTaskCreate(dc_net_dial_task,"dc_tls",12288,&job,5,NULL)!=pdPASS)goto cleanup;
        bool cancel=false;
        while(!__atomic_load_n(&job.finished,__ATOMIC_ACQUIRE)){
            if(!cancel && dc_net_cancel()){
                cancel=true;
                dc_net_card("ONLINE","CLOSING..","CANCELLED");
            }
            vTaskDelay(pdMS_TO_TICKS(10)?pdMS_TO_TICKS(10):1);
        }
        if(cancel){error="CANCELLED";goto cleanup;}
        rc=job.result;
#else
        rc=esp_transport_connect(ws,DC_ROOM_HOST,443,15000);
#endif
        if(rc==0){
            error=exchange(ws,context,pin);
        }else{
            int code=0,flags=0;
            esp_err_t e=esp_tls_get_and_clear_last_error(esp_transport_get_error_handle(ssl),&code,&flags);
            int status=esp_transport_ws_get_upgrade_request_status(ws);
            dc_net_diagnose(dc_net_detail,rc,e,code,flags,status);
            error=dc_net_detail;
#ifdef TN_4U_TASK
            if(four){
                if(status==404)error=u4_returning(mode)?"RETURN EXPIRED":"ROOM NOT FOUND";
                if(status==409)error="ROOM IN USE";
                if(status==410)error="ROOM EXPIRED";
                if(status==412)error="UPDATE BOTH TO R99";
            }
#endif
#ifdef TN_PLUS_TASK
            if(!battle && status<=0 && !flags &&
               (code==PSA_ERROR_INSUFFICIENT_MEMORY || code==-PSA_ERROR_INSUFFICIENT_MEMORY)){
                ESP_LOGW(TAG,"[R91] TLS %d internal=%u largest=%u psram=%u",code,
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                    (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
                error=colour_tls_ram;
            }
#endif
        }
cleanup:
        esp_transport_close(ws);
        esp_transport_destroy(ws);
    }
    esp_transport_destroy(ssl);
    return error;
}
typedef struct {
    Dmc *dmc;
    const char *error;
    char mode;
    bool cancel,station,strip,colour;
} NetJob;
static bool net_choose(NetJob *j,char pin[7],bool resume);
static void net_finish(NetJob *j);

static void dc_net_menu(Dmc *d)
{
    DmcPins port=dmc_pins(d);
    if(!dc_net_port(port))return;
    char pin[7]={0};
    NetJob j={.dmc=d,.mode=port.service};
    if(net_choose(&j,pin,false)){
        DcBattle b={.guest=d,.mode=port.service};
        if(!dmc_online_checkpoint(d,false))j.error="NOT READY";
        else{
            j.error=dc_net_room(port.service,pin,&b,dc_net_exchange);
            if(j.error && !dmc_online_checkpoint(d,true))j.error="RESTORE FAILED";
        }
    }
    net_finish(&j);
    if(j.error){
        dc_net_card("ONLINE   C:BACK","ERROR",net_err_text(j.error));
        int64_t until=esp_timer_get_time()+20000000;
        while(esp_timer_get_time()<until && !keys_poll() && !s_power_req)vTaskDelay(pdMS_TO_TICKS(10)?pdMS_TO_TICKS(10):1);
    }
}
