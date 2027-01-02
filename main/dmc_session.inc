/* SPDX-License-Identifier: GPL-3.0-or-later
 * Digimon Color and Pendulum Color on both boards. This file is included in main.c.
 * Core 1 owns the GPCE4. Core 0 owns LVGL, menus and the SD checkpoints.
 * A pause acknowledgement transfers exclusive guest access to core 0.
 */
#include <errno.h>
#include "dmc_damage.h"
#include "dmc_link.h"
#include "dmc_online.h"   /* (Rurounik R83-R85) online battles through the TamaNest relay */
#include "dmc_keys.h"
#include "penc_motion.h"
static unsigned dc_stats,dc_drawn_stats;
enum { DC_RUN, DC_REQUEST, DC_PAUSED, DC_END, DC_FAULT, DC_DONE, DC_NAP_REQUEST, DC_PARKED, DC_RETURN, DC_NET_REQUEST };
static uint32_t dc_net_offer,dc_native_c;   /* (Rurounik R83) the toy waits at BATTLE > CONNECT and no local link is busy; (R104) the 20th's JP1 screen wants a real C */
static int dc_phase;
static Dmc *dc_guest;
static bool dc_light, dc_picture;   /* guarded by s_ready_mtx */
static uint8_t dc_rows;           /* union of unconsumed bands under s_ready_mtx */
static unsigned dc_sent,dc_blit_peak,dc_draw_sum;  /* UI counters */

static int dc_state(void) { return __atomic_load_n(&dc_phase, __ATOMIC_ACQUIRE); }
static void dc_set(int phase) { __atomic_store_n(&dc_phase, phase, __ATOMIC_RELEASE); }
static void *dc_alloc(size_t bytes)
{
    /* Keep room for switching 480x480 shells, the colour LUT and the task stack. The loader
     * falls back to its SD cache when the remaining art won't fit. */
    /* A shell decoded before dmc_open already accounts for 675 KiB.
     * Replacing it frees that memory before decoding the next one. */
    /* (2026-12-22, owner: CUSTOM SHELLS all said CANNOT READ IT - 48 KB was left in play) more room: a shell picture
     * needs ~675 KB plus the PNG reader's buffers, and other parts take memory after the start */
    const unsigned reserve=(s_shell_raw || s_shell_pic) ? 640u : 1344u;
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < bytes + reserve * 1024u) return NULL;
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
/* The worker alone owns the QMI8658. Sample in wall time, then hold
 * the contact in guest time so a frame delay cannot duplicate a shake. */
typedef struct {
    int64_t next;
    uint64_t until;
    uint8_t previous;
    bool active, chord;
    PencMotion strokes;
} DcMotion;

static void dc_motion_off(DcMotion *m)
{
    if (m->active) motion_off();
    m->active = false;
    m->next = m->until = 0;
    penc_settle(&m->strokes,0);
}

static uint8_t dc_motion_input(DcMotion *m, bool listening, uint8_t keys,
                               int64_t now, uint64_t ns)
{
    const bool changed = keys != m->previous;
    m->previous = keys;
    if (!keys) m->chord = false;
    if (!listening) {
        if (m->active || m->next) dc_motion_off(m);
        return m->chord ? 0 : keys;
    }
    /* One manual shake per A+B+C press, also on boards without a sensor.
     * Suppress partial releases of a chord, including at the end of COUNT. */
    bool shake = keys == 7 && changed && !m->chord;
    if (shake) m->chord = true;
    if (changed) penc_settle(&m->strokes,now+120000);
    if (now >= m->next) {
        if (!m->active) {
            m->active = motion_on();
            if (!m->active && !m->next)
                ESP_LOGW(TAG, "[PenC] No sensor, use A+B+C for one shake");
        }
        m->next = now + (m->active ? 8000 : 1000000);
        int16_t a[3];
        if (m->active && !keys && motion_sample(a) &&
            penc_motion_sample(&m->strokes,a,now)) shake=true;
    }
    if (shake) m->until = ns + 8000000;
    return (m->chord ? 0 : keys) | (ns < m->until ? DMC_SHAKE : 0);
}

/* Only the UI frees the extra DMA strip, between complete blits. The
 * radio can then use that internal RAM. No emulation or I/O under a mutex. */
static uint32_t dc_radio_requested,dc_radio_loan;
static bool dc_radio_busy(void)
{
    return __atomic_load_n(&dc_radio_requested,__ATOMIC_ACQUIRE);
}
#include "nest_sleep_session.inc"
#include "dmc_clock.h"
/* Only the UI task: the extra DMA strip goes to the radio while a link is open, and comes back after. */
static uint16_t *dc_extra;
static void dc_radio_memory(void)
{
    if(dc_radio_busy()){
        if(dc_extra){free(dc_extra);dc_extra=NULL;}
        __atomic_store_n(&dc_radio_loan,true,__ATOMIC_RELEASE);
    } else if(__atomic_exchange_n(&dc_radio_loan,false,__ATOMIC_ACQ_REL)){
#if !CONFIG_TAMANEST_BOARD_LCD154
        dc_extra=game_second_strip();
#endif
    }
}
static void dc_radio_release(DcWire *w)
{
    ESP_LOGI(TAG,"[DigiNOW] closed TX %u RX %u rejected %u",w->sent,w->received,w->rejected);
    if(s_pm_peer)esp_pm_lock_release(s_pm_peer);
    __atomic_store_n(&dc_radio_requested,false,__ATOMIC_RELEASE);
    *w=(DcWire){.held=w->held};
}
static void dc_radio_abort(DcWire *w)
{
    if(!w->service)return;
    mix_now_shutdown();
    dc_radio_release(w);
}
static void dc_radio_step(DcWire *w,DcGuest guest,DmcPins pins,int64_t now)   /* (Rurounik R78: Digimon Color, Pendulum Color or a Digivice) */
{
    if(!w->service){
        if(!pins.service)return;
        if(s_pm_peer)esp_pm_lock_acquire(s_pm_peer);
        __atomic_store_n(&dc_radio_requested,true,__ATOMIC_RELEASE);
        ESP_LOGI(TAG,"[DigiNOW] %c contact open",pins.service);
    }
    const bool failed=w->failed;
    dc_wire_poll(w,guest,pins,__atomic_load_n(&dc_radio_loan,__ATOMIC_ACQUIRE),now);
    if(!failed && w->failed)ESP_LOGW(TAG,"[DigiNOW] radio unavailable");
    if(!w->service)dc_radio_release(w);
}

#define DC_NAP_MS 500
#define DC_STEP_US 5000

/* Some cartridges enable the retained picture, clear GRAM in several
 * writes, then repaint it. Keep the last good picture through this clear.
 * If the very first image is black, keep the physical panel dark instead.
 * All deadlines are in guest time, with no delay in the input/audio loop. */
typedef struct { uint64_t limit,settle; bool dark,blank; } DcWakeFrame;
static uint8_t dc_frame_rows(DcWakeFrame *w,Dmc *d,bool on,bool lit,bool force,bool due,uint64_t ns)
{
    if(!on){
        *w=(DcWakeFrame){.dark=true};
        return force || lit ? 0xffu : 0;
    }
    if(!lit && w->dark)*w=(DcWakeFrame){.limit=ns+500000000};
    if(lit && !force && !due)return 0;
    if(!w->limit)return force || !lit ? 0xffu : dmc_take_rows(d);
    uint8_t rows=dmc_take_rows(d);
    if(ns>=w->limit){
        bool full=force || w->blank || w->settle;
        *w=(DcWakeFrame){0};
        return full ? 0xffu : rows;
    }
    /* The 96 visible lines touch bands 1 through 7. Coalesce a partial
     * write until the same 8 ms quiet interval as the core's draw guard. */
    if(rows && rows!=0xfeu){w->settle=ns+8000000;return 0;}
    if(!rows && lit && !force && (!w->settle || ns<w->settle))return 0;
    w->settle=0;
    const uint16_t *src=dmc_screen(d);
    for(int y=0;y<DMC_HEIGHT;y++,src+=DMC_PITCH)
        for(int x=0;x<DMC_WIDTH;x++)if(src[x]){
            if(w->blank)*w=(DcWakeFrame){0};
            return 0xffu;
        }
    w->blank=true;
    return 0;
}
/* the pet's picture (emulator task, between steps): Digimon Color draws its pet from ROM sprites (dmc_pet); the game
 * flips the sprite to turn the pet. ASSUMED: the sprites face left unflipped (check the loading-bar walk). */
static void dc_pet_look(Dmc *d,int64_t now)
{
    if(!pet_bufs())return;
    PetPic *p=s_pet_tmp;
    if(!dmc_pet(d,p->px,PET_KEY,&p->w,&p->h))return;
    p->magic=PET_MAGIC;p->x=p->y=0;
    const uint32_t hs=pet_hash(p);
    memcpy(s_pet_new,p,8+(size_t)p->w*p->h*2);
    s_pet_ok=true;
    s_pet_face_force=dmc_pet_flipped(d) ? 1 : -1;
    pet_frame_add(p,hs);
    s_pet_face_force=0;
    (void)now;
}
static void db_lcd_send(void);   /* (Rurounik's Digimon Bank, 2026-12-29) */
static void dc_worker(void *unused)
{
    (void)unused;
    Dmc *d = dc_guest;
    DcMotion motion = {0};
    DcWire wire = {0};
    DcChords chord = {0};
    NestMinute minute={0};
    DcWakeFrame wake_frame={0};
    uint8_t wake_press=0;
    uint64_t wake_until=0;
    int64_t debt=0,settle_until=0;
    DcClock clock={.anchor=true};
    bool protected_time=false;
    int64_t last = esp_timer_get_time(), frame_at = 0;
    int64_t yield_at = last + 20000, stats_at=last;
    uint32_t advanced=0,dc_peak_step=0,dc_peak_debt=0;
    uint64_t ns = 0;
    bool force = true, lit = false, fault = false;
    int64_t pet_at = last + 3000000;
    pm_hold(s_pm_emu, true);
    while (dc_state() != DC_END) {
        if(dc_state()==DC_NAP_REQUEST){
            bool safe=last>=clock.nap_after && !lit && !force && !motion.active && !wire.service &&
                !chord.pending && !chord.down && !chord.held && !chord.wait_up &&
                !dmc_motion_listening(d) && !dmc_pins(d).service &&
                !dmc_screen_on(d) && !dmc_voice(d) && debt<DC_STEP_US;
            // Anchor to the last executed guest cycle, not the UI request.
            uint32_t until=safe?dmc_next_minute_us(d):0;
            last+=dc_digimon_park(&minute,until?last-debt+until:0);
            if(minute.left && dc_naps.measuring && s_clock_sync){
                int64_t woke=esp_timer_get_time();
                const int64_t elapsed=minute.left;
                dc_clock_check(&clock,d,woke,woke-last+debt,&minute);
                // A negative trim moves the next IRQ past the original
                // plan. Do not request another short sleep in that gap.
                if(minute.left<elapsed)
                    clock.nap_after=dc_plan.target_us+(elapsed-minute.left);
            }
            continue;
        }
        bool online_pause=dc_state()==DC_NET_REQUEST;
        if (online_pause) {
            // Local B or an incoming ESP-NOW turn can win the race with a tap.
            if(!__atomic_load_n(&dc_net_offer,__ATOMIC_ACQUIRE)){
                dc_set(DC_RUN);
                continue;
            }
            dc_set(DC_REQUEST);
        }
        if (dc_state() == DC_REQUEST) {
            __atomic_store_n(&dc_net_offer,0,__ATOMIC_RELEASE);
            if(!online_pause)dc_radio_abort(&wire);
            dc_motion_off(&motion);
            // An autosave can land between BC and release. Keep the latch
            // so a held button never becomes a fresh press in settings.
            bool autosave=dc_periodic && !lit && s_time_warp==1;
            if(!autosave)debt=0;
            dc_set(DC_PAUSED);
            // The UI can present HOST/JOIN now. Finish stopping ESP-NOW on
            // this same worker before accepting a station setup request.
            if(online_pause)dc_radio_abort(&wire);
            pm_hold(s_pm_emu, false);
            while (dc_state() == DC_PAUSED) {
                /* Allow station preparation while the UI owns the keypad.
                 * TLS still has its own stack. No guest cycles while parked. */
                plus_service();
                db_lcd_send();
                vTaskDelay(1);
            }
            if(dc_state()==DC_END)break;
            pm_hold(s_pm_emu, true);
            stats_at=esp_timer_get_time();
            // The background SD write belongs to elapsed time too. A
            // manually opened Quick Menu deliberately pauses the machine.
            if(autosave)dc_minute_credit(&minute,last,stats_at,1);
            else if(!dc_replaying())minute=(NestMinute){0};
            wake_press=0;wake_until=0;
            last=stats_at;
            advanced=dc_peak_step=dc_peak_debt=0;
            if(!dc_periodic || s_clk_resync){
                clock.anchor=true;
                clock.next=0;
                s_clk_resync=false;
            }
            force = true;
            continue;
        }
        if(s_clk_resync){clock.anchor=true;clock.next=0;s_clk_resync=false;}   /* (GAME > CLOCK SYNC: the game runs on in the menu) */
        const int64_t now = esp_timer_get_time();
        const bool motion_on_now=dmc_motion_listening(d);
        const bool real=wire.service || motion_on_now;
        if(real && !protected_time)debt=0; // never carry fast-forward into a link or COUNT
        protected_time=real;
        const int speed=real ? 1 : s_time_warp;
        debt+=(now-last)*speed;
        last=now;
        /* A timed sleep request often interrupts the plain wait. Finish
         * outstanding guest steps first so the park check can accept it.
         * During the early-wake margin, stop at the next native minute. */
        if(s_pet_asleep && !lit && !real && !s_btn_mask && !minute.left &&
           debt<DC_STEP_US && dc_state()==DC_RUN && !dmc_voice(d)){
            const uint32_t until=speed==1 ? dmc_next_minute_us(d) : 0;
            int ms=DC_NAP_MS;
            if(until){
                settle_until=0;
                if(until-debt<DC_NAP_MS*1000)ms=(int)((until-debt)/1000);
            }else if(speed==1){
                /* The minute handler takes several steps before it either
                 * lights the panel or returns to verified standby. Bound
                 * this grace period for ROMs without a known timer. */
                if(!settle_until)settle_until=now+350000;
                if(now<settle_until)ms=0;
            }
            if(ms>0){
                const int64_t n0=esp_timer_get_time();
                pm_hold(s_pm_emu,false);
                ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(ms));
                pm_hold(s_pm_emu,true);
                const int64_t nd=esp_timer_get_time()-n0;
                s_nap_n++;s_nap_ms+=(uint32_t)(nd/1000);
                continue;
            }
        }
        // Repay only while the original cartridge is dark and silent.
        // Its first visible step goes back to the regular frame/audio path.
        const bool catchup=minute.left && !lit && !real && !dmc_voice(d);
        if(minute.left){
            debt+=nest_minute_take(&minute,catchup,DC_STEP_US-debt);
            if(catchup && s_btn_mask && !wake_press)wake_press=s_btn_mask;
        }else if(debt>(s_pet_asleep ? 2000000 : 250000))debt=s_pet_asleep ? 2000000 : 250000;   /* (a plain nap's catch-up is kept) */
        if(debt<1000 && !catchup){vTaskDelay(1);continue;}
        if(!debt){dc_minute_paid(&minute);continue;}
        const uint32_t elapsed=(uint32_t)debt;
        if(elapsed>dc_peak_debt)dc_peak_debt=elapsed;
        const uint32_t us=elapsed>DC_STEP_US ? DC_STEP_US : elapsed;
        debt-=us;
        // Never inject a wake button into the minute that already elapsed.
        uint8_t current=s_btn_mask;
        if(s_lb_until && esp_timer_get_time()<s_lb_until)current|=2;   /* (the LOCAL button's B) */
        if(!catchup && wake_press){
            if(!wake_until)wake_until=ns+70000000;
            if(current || ns>=wake_until){wake_press=0;wake_until=0;}
            else current=wake_press;
        }
        const uint8_t raw=dc_motion_input(&motion,motion_on_now,catchup?0:current,now,ns);
        uint8_t keys=raw;
        if(real)chord=(DcChords){.held=raw!=0};
        else {
            const DmcKeyMode mode=(raw || chord.pending || chord.down) ? dmc_key_mode(d) : DMC_KEYS_GAME;
            keys=dc_chord_keys(&chord,mode,raw,now);
        }
        const uint8_t buttons=dc_wire_keys(&wire,keys,now,2,4);
        if(speed>1)tone_push(ns,0);
        if(!penc_step(&s_penc_fx,d,us,buttons,ns,speed==1 ? tone_push : NULL)){fault=true;break;}
        DmcPins port=dmc_pins(d);
        dc_radio_step(&wire,(DcGuest){.dmc=d},port,now);
        {   /* (Rurounik R83) online battles are offered while the toy waits at BATTLE > CONNECT and no local link is busy */
            bool available=dc_net_port(port) && !wire.sent && !wire.received &&
                !wire.driving && !wire.pending && !wire.closing && !wire.held &&
                !wire.request_until && !wire.grant && !wire.asked && now>=wire.reserved_until;
            __atomic_store_n(&dc_native_c,dmc_native_c(d),__ATOMIC_RELEASE);
            __atomic_store_n(&dc_net_offer,available,__ATOMIC_RELEASE);
        }
        /* (2026-12-22) the pet's picture for the game list and the loading screen's walking pet, like the other games:
         * a look every second until there are frames, then every 30 s; not during a link */
        if(lit && !real && now>=pet_at){
            dc_pet_look(d,now);
            pet_at=now+(pet_look_often(now) ? 1000000 : 30000000);
        }
        if(s_clock_sync && now>=clock.next && !minute.left && !catchup &&
           !real && speed==1 && !current && !buttons && !chord.pending && debt<DC_STEP_US)
            dc_clock_check(&clock,d,now,debt,NULL);
        ns += (uint64_t)us * 1000u;
        publish_cycles(ns);
        const bool on = dmc_screen_on(d);
        if(on)settle_until=0;
        unsigned step=(unsigned)(esp_timer_get_time()-now);
        if(step>dc_peak_step)dc_peak_step=step;
        advanced+=us;
        if(now-stats_at>=10000000){
            if(s_clock_sync && nest_usb_online())
                ESP_LOGI(TAG,"[DMC] SYNC reads=%u sets=%u trims=%u failed=%u rtc_minus_pet_ms=%d peak_ms=%d",
                         clock.reads,clock.sets,clock.trims,clock.failures,clock.last_ms,clock.peak_ms);
            if(on) ESP_LOGI(TAG,"[DMC] guest=%u ms real=%u ms max_step=%u us max_lag=%u us",
                (unsigned)(advanced/1000),(unsigned)((now-stats_at)/1000),
                (unsigned)dc_peak_step,(unsigned)dc_peak_debt);
            advanced=dc_peak_step=dc_peak_debt=0;stats_at=now;
        }
        const uint8_t rows=dc_frame_rows(&wake_frame,d,on,lit,force,now>=frame_at,ns);
        /* Track the guest power edge even while the panel is waiting for
         * a clean frame. The worker must stay responsive to buttons. */
        lit=on;
        force=false;
        if (rows) {
            DmcMeters meter=dmc_meters(d);
            unsigned levels=meter.valid ? 0x100u | meter.food | ((unsigned)meter.strength<<4) : 0;
            __atomic_store_n(&dc_stats,levels,__ATOMIC_RELEASE);
            s_dc_cm=meter.valid ? (int)dmc_mistakes(d) : -1;   /* (2026-12-31: MISTAKES under the picture, as the Tamagotchis) */
            xSemaphoreTake(s_ready_mtx, portMAX_DELAY);
            if (on) {
                const uint16_t *src = dmc_screen(d);
                for (int y = 0; y < DMC_HEIGHT; ++y)
                    if (rows & (1u << ((y + DMC_LCD_TOP) >> 4)))
                        memcpy(s_ready[y], src + y * DMC_PITCH, DMC_WIDTH * sizeof(*src));
            }
            dc_rows |= rows;
            dc_light = on;
            dc_picture = true;
            xSemaphoreGive(s_ready_mtx);
            /* Hand a completed picture to the UI immediately. Leave the
             * dark-screen wait and the quick menu's input wakeups alone. */
            if(on && !s_vlcd_direct && s_ui_task_h)xTaskNotifyGive(s_ui_task_h);
            int hz = s_colour_timing_hz ? s_colour_timing_hz : s_display_hz;
            frame_at = now + 1000000 / (hz > 0 ? hz : 60);
        }
        /* Give IDLE1 a turn even on a slow card or a heavy guest draw. */
        if(catchup && !minute.left)dc_minute_paid(&minute);
        if ((!catchup && elapsed <= DC_STEP_US) || now >= yield_at) {
            vTaskDelay(lit || elapsed >= DC_STEP_US ? 1 : pdMS_TO_TICKS(5));
            yield_at = now + 20000;
        }
    }
    dc_radio_abort(&wire);
    dc_motion_off(&motion);
    pm_hold(s_pm_emu, false);
    s_emu_task_h = NULL;
    s_emu_task_alive = false;
    dc_set(fault ? DC_FAULT : DC_DONE);
    emu_task_end();
}

/* The 96x96 guest keeps its own display preferences. Do not rebuild or
 * modify the launcher's colour tables when changing games. */
static int dc_zoom,dc_effect,dc_strength,dc_sat=100;
static bool dc_lcd;
static uint16_t *dc_lut;
static uint16_t dc_rgb(uint16_t c)
{
    int v[3]={(c>>11)*255/31,((c>>5)&63)*255/63,(c&31)*255/31};
    const int y=(v[0]*77+v[1]*150+v[2]*29)>>8;
    static const int lo[]={18,20,26}, hi[]={244,240,230};
    for(int i=0;i<3;i++){
        int a=y+(v[i]-y)*dc_sat/100;
        if(a<0)a=0;
        if(a>255)a=255;
        v[i]=dc_lcd ? lo[i]+a*(hi[i]-lo[i])/255 : a;
    }
    return (uint16_t)(((v[0]*31+127)/255)<<11 | ((v[1]*63+127)/255)<<5 | (v[2]*31+127)/255);
}
static void dc_colours(void)
{
    if(!dc_lcd && dc_sat==100){free(dc_lut);dc_lut=NULL;return;}
    if(!dc_lut)dc_lut=heap_caps_malloc(65536u*sizeof(uint16_t),MALLOC_CAP_SPIRAM);
    if(dc_lut)for(unsigned c=0;c<65536u;c++)dc_lut[c]=dc_rgb((uint16_t)c);
}
static inline uint16_t dc_tint(uint16_t p)
{
    if(dc_lut)return dc_lut[p];
    return !dc_lcd && dc_sat==100 ? p : dc_rgb(p);
}
static void dc_display_load(void)
{
    /* (2026-12-28: without its own SIZE, PERFECT 4X; 2026-12-31: SETTINGS > PICTURE > SIZE - SMALL 3X, FULL 5X) */
    int32_t zoom=s_def_size_q==8 ? 3 : s_def_size_q>=15 ? 5 : 4, effect=s_lcd_fx, strength=s_filter_strength;
    int32_t sat=-1,lcd=-1;
    nvs_handle_t prefs;
    if(nvs_open("settings",NVS_READONLY,&prefs)==ESP_OK){
        nvs_get_i32(prefs,"dmc_fx",&effect);
        nvs_get_i32(prefs,"dmc_strength",&strength);
        nvs_get_i32(prefs,"dmc_sat",&sat);
        nvs_get_i32(prefs,"dmc_lcd",&lcd);
        /* (2026-12-28) this game's own choices (pic_save) */
        const uint32_t g=rs_fnv((const uint8_t *)s_game_file,strlen(s_game_file));
        pic_get(prefs,"dmc_zoom",g,&zoom); pic_get(prefs,"dmc_fx",g,&effect); pic_get(prefs,"dmc_strength",g,&strength);
        pic_get(prefs,"dmc_sat",g,&sat); pic_get(prefs,"dmc_lcd",g,&lcd);
        nvs_close(prefs);
    }
    dc_zoom=zoom>=1 && zoom<=5 ? (int)zoom : 4;
    dc_effect=effect>=FX_OFF && effect<=FX_STRIPES ? (int)effect : FX_OFF;
    dc_strength=strength>=1 && strength<=3 ? (int)strength : 1;
    /* Migrate once. The old OFF and 1X modes were always raw RGB565. */
    const bool old_fx=dc_zoom>1 && dc_effect!=FX_OFF;
    dc_sat=sat>=50 && sat<=200 && !(sat%10) ? (int)sat : old_fx ? s_colour : 100;
    dc_lcd=lcd==0 || lcd==1 ? lcd!=0 : old_fx && s_lcd_colours;
#if CONFIG_TAMANEST_BOARD_LCD154
    if(dc_zoom<4)dc_zoom=4;                        /* (2026-12-28: the old 1X..3X sizes are gone: NORMAL) */
#else
    if(dc_zoom<3)dc_zoom=3;                        /* (2026-12-28: the old 1X / 2X sizes are gone: SMALL) */
#endif
    s_dmc_zoom=dc_zoom;
    if(sat!=dc_sat)save_flag("dmc_sat",dc_sat);   /* (the one-time move of the old global choice) */
    if(lcd!=dc_lcd)save_flag("dmc_lcd",dc_lcd);
    dc_colours();
}
static void dc_sat_preview(int k,int n,int value);
static void dc_sat_set(int value)
{
    if(dc_sat==value)return;
    dc_sat=value;
    dc_colours(); // ready for the next draw, before the editor closes
}
static void dc_saturation_edit(void)
{
    static const int levels[]={50,60,70,80,90,100,110,120,130,140,150,160,170,180,190,200};
    const int was=dc_sat;
    const int chosen=level_edit_preview(IC_SATUR " SATURATION",levels,16,was,dc_sat_set,
                                        dc_has_frame ? dc_sat_preview : NULL);
    dc_sat_set(chosen<0 ? was : chosen);
    if(dc_sat!=was)pic_save("dmc_sat",dc_sat);
}
/* SIZE (2026-12-28, owner: "the same options as the colour Tamagotchis and classic toys"): the same names and picker,
 * at the whole-number sizes of the 96-pixel Digimon picture nearest to them (AMOLED: SMALL 3X 288 px, PERFECT 4X 384 px
 * - the colour games' PERFECT size - and FULL 5X 480 px; LCD 1.54: NORMAL 4X, FULL 5X). The old 1X / 2X choices show as
 * the smallest size. */
#if CONFIG_TAMANEST_BOARD_LCD154
#define DC_SIZE_N 2
static const char *const DC_SIZE_NAME[DC_SIZE_N]={"NORMAL","FULL"};
static const int DC_SIZE_Z[DC_SIZE_N]={4,5}, DC_SIZE_GW[DC_SIZE_N]={40,48};
static const char *const DC_SIZE_T[DC_SIZE_N][4]={{"80% OF SCREEN","SHARP PIXELS","2 PX EACH","SHOWS EXTRAS"},
                                                  {"ALL OF SCREEN","SOFT EDGES","2.5 PX EACH","EXTRAS HIDDEN"}};
#else
#define DC_SIZE_N 3
static const char *const DC_SIZE_NAME[DC_SIZE_N]={"SMALL","PERFECT","FULL"};
static const int DC_SIZE_Z[DC_SIZE_N]={3,4,5}, DC_SIZE_GW[DC_SIZE_N]={28,40,48};
static const char *const DC_SIZE_T[DC_SIZE_N][4]={{"60% OF SCREEN","SHARP","EVEN PIXELS","ROOM FOR SHELLS"},
                                                  {"80% OF SCREEN","SHARP","EVEN PIXELS","SHOWS EXTRAS"},
                                                  {"ALL OF SCREEN","BIGGEST","EVEN PIXELS","EXTRAS HIDDEN"}};
#endif
static int dc_size_index(void)
{
    for(int i=0;i<DC_SIZE_N;i++)if(DC_SIZE_Z[i]==dc_zoom)return i;
    return dc_zoom<DC_SIZE_Z[0] ? 0 : DC_SIZE_N-1;
}
static void dc_size_info(int k)                    /* as size_info: a little picture of the screen and the game */
{
    const int Y=s_opt_y+5, S=130-s_opt_y-10<48 ? (130-s_opt_y-10)&~3 : 48, X=13+(48-S)/2;
    const bool extras=DC_SIZE_Z[k]<=4;
    vlcd_rect(X,Y,S,S,extras?3:1);
    int g=(DC_SIZE_GW[k]*S/48)&~3, gx=X+(S-g)/2, gy=Y+(S-g)/2;
    vlcd_rect(gx,gy,g,g,0);
    for(int i=4;i<g;i+=4){vlcd_rect(gx+i,gy,1,g,3);vlcd_rect(gx,gy+i,g,1,3);}
    vlcd_rect(X,Y-1,S,1,2); vlcd_rect(X,Y+S,S,1,2);
    vlcd_rect(X-1,Y,1,S,2); vlcd_rect(X+S,Y,1,S,2);
    for(int i=0;i<4;i++){
        vlcd_rect(70,Y+5+i*11,2,2,2);
        vlcd_text_small(75,Y+3+i*11,DC_SIZE_T[k][i],2,false);
    }
}
static void dc_display_menu(void)
{
    int sel=0;
    for(;;){
        char size[24],fx[24],intensity[24],value[12],lcd[24],sat[24],btn[24],onshell[24];
        list_item(size,sizeof size,IC_SIZE " SIZE",DC_SIZE_NAME[dc_size_index()]);
        int cur=0;
        for(int i=0;i<FX_N;i++)if(FX_VAL[i]==dc_effect)cur=i;
        list_item(fx,sizeof fx,IC_GRID " LCD EFFECT",LCD_FX_NAME[cur]);
        list_item(intensity,sizeof intensity,IC_CHILD " INTENSITY",FILTER_STRENGTH_NAME[dc_strength-1]);
        list_item(lcd,sizeof lcd,IC_SCREEN " LCD COLOURS",dc_lcd?"ON":"OFF");
        snprintf(value,sizeof value,"%d%%",dc_sat);
        list_item(sat,sizeof sat,IC_SATUR " SATURATION",value);
        list_item(btn,sizeof btn,IC_ORIENT " BUTTONS",ORIENT_NAME[s_flip]);
        list_item(onshell,sizeof onshell,IC_CHILD " ON THE SHELL",s_border_fx?"ON":"OFF");
        enum { DC_OPT_SIZE, DC_OPT_LCD, DC_OPT_PATTERN, DC_OPT_STRENGTH, DC_OPT_SHELL, DC_OPT_SAT, DC_OPT_BUTTONS };
        const char *items[7]={size,lcd};int ids[7]={DC_OPT_SIZE,DC_OPT_LCD},count=2;
        if(dc_zoom>1){
            items[count]=fx;ids[count++]=DC_OPT_PATTERN;
            if(dc_effect!=FX_OFF){items[count]=intensity;ids[count++]=DC_OPT_STRENGTH;}
            if(dc_effect!=FX_OFF && dc_zoom<5){items[count]=onshell;ids[count++]=DC_OPT_SHELL;}   /* (no shell at 5X) */
        }
        items[count]=sat;ids[count++]=DC_OPT_SAT;
        items[count]=btn;ids[count++]=DC_OPT_BUTTONS;
        if(sel>=count)sel=count-1;
        /* (owner 2026-12-22) no preview under the list: it covered the options */
        s_title_right="THIS GAME";
        sel=run_list(IC_SCREEN " PICTURE",items,count,sel);
        s_title_right=NULL;
        dc_show_sample=false;
        if(sel<0)return;
        switch(ids[sel]){
        case DC_OPT_SIZE:{
            const int cur=dc_size_index();
            int r=option_pick(IC_SIZE " SIZE",DC_SIZE_NAME,DC_SIZE_N,cur,dc_size_info);
            if(r>=0 && r<DC_SIZE_N && dc_zoom!=DC_SIZE_Z[r]){dc_zoom=DC_SIZE_Z[r];s_dmc_zoom=dc_zoom;pic_save("dmc_zoom",dc_zoom);}
            break;
        }
        case DC_OPT_LCD:dc_lcd=!dc_lcd;pic_save("dmc_lcd",dc_lcd);dc_colours();break;
        case DC_OPT_PATTERN:{
            int r=option_pick(IC_GRID " LCD EFFECT",LCD_FX_NAME,FX_N,cur,lcd_fx_info);
            if(r>=0 && r<FX_N && dc_effect!=FX_VAL[r]){dc_effect=FX_VAL[r];pic_save("dmc_fx",dc_effect);}
            break;
        }
        case DC_OPT_STRENGTH:dc_strength=dc_strength%3+1;pic_save("dmc_strength",dc_strength);break;
        case DC_OPT_SHELL:s_border_fx=!s_border_fx;pic_save("bordfx",s_border_fx);s_bars_redraw=s_clock_redraw=s_bat_redraw=true;dc_drawn_stats=~0u;break;
        case DC_OPT_SAT:dc_saturation_edit();break;
        case DC_OPT_BUTTONS:flip_toggle();break;
        }
    }
}
static inline uint16_t dc_dim(uint16_t p,int z)
{
    unsigned g=(z<=3?13:15)-2*(dc_strength-1);
    return (uint16_t)((((p>>11)*g)>>4)<<11 | (((((p>>5)&63)*g)>>4)<<5) | (((p&31)*g)>>4));
}
static void dc_menu_ink(uint16_t colour,uint16_t *ink,uint16_t *gap)
{
    *ink=dc_tint(colour);
    *gap=dc_dim(*ink,3);
}
/* Shell and preview use the same post-processing as the game. */
static uint16_t dc_border_px(uint16_t c,int x,int y)
{
    const int z=dc_zoom;
    const uint16_t p=dc_tint(c);
    if(z<=1 || dc_effect==FX_OFF)return p;
    const int a=x%z,b=y%z;
    if(dc_effect==FX_GRID)return a==z-1 || b==z-1 ? dc_dim(p,z) : p;
    return r02_lcd_mask(p,a>=(z+1)/2,dc_effect==FX_MATRIX && b>=(z+1)/2,
                        dc_effect==FX_MATRIX?2:1,dc_strength);
}
/* (2026-12-22, owner) the shell, clock, battery and bars get the effect's pattern only with PICTURE > ON THE SHELL
 * (the same setting as the other games); the LCD colours always */
static uint16_t dc_shell_px(uint16_t c,int x,int y)
{
    return s_border_fx ? dc_border_px(c,x,y) : dc_tint(c);
}
/* The six Display rows end at panel Y=306. Show a native-scale centre
 * crop below them, inside the existing menu blit. The colour samples
 * stay useful even on a black-and-white clock or before the first frame. */
static void dc_sample_row(uint16_t *row,int y)
{
    if(y<318 || y>=442)return;
    static const uint16_t samples[]={
        0x0000,0x4208,0x8410,0xffff,0xe328,0xf568,0xeec9,0x45ed,0x54bb,0x9b79
    };
    const int bar=dc_has_frame ? 426 : 354;
    if(y>=bar && y<bar+(dc_has_frame ? 16 : 48)){
        for(int i=0;i<10;i++){
            const uint16_t px=__builtin_bswap16(dc_tint(samples[i]));
            for(int x=0;x<32;x++)row[80+i*32+x]=px;
        }
        return;
    }
    if(!dc_has_frame)return;
    const int z=dc_zoom, h=z==5 ? 100 : 96;
    if(y>=318+h)return;
    const int cols=z<=3 ? DMC_WIDTH : (320/z);
    const int x0=(SCR_W-cols*z)/2;
    const uint16_t *src=s_shown[(DMC_HEIGHT-h/z)/2+(y-318)/z]+(DMC_WIDTH-cols)/2;
    for(int x=0;x<cols*z;x++)
        row[x0+x]=__builtin_bswap16(dc_border_px(src[x/z],x,y-318));
}
static bool dc_gap(int x,int y)
{
    int gap=(SCR_W-DMC_WIDTH*dc_zoom)/2-4;
    return x>=gap && y>=gap && x<SCR_W-gap && y<SCR_H-gap;
}
/* (2026-12-22, owner) the status-bar hearts come from the player's cartridge: every Digimon Color / Pendulum Color
 * cartridge on hand holds the status screen's empty and full heart as two 24x24 RGB565 tiles (0x07e0 = see-through),
 * the empty one right before the full one, at different addresses. Found by a colour of the full heart's shine, then
 * checked by the tiles' checksums (TamaNest keeps only the checksums). Drawn at 8x8 (every third pixel, the game draws
 * them at 3x); the right-hand bar in blue (red and blue swapped). Not found: our own heart. */
static EXT_RAM_BSS_ATTR uint16_t dc_heart[2][64];                 /* [0] empty, [1] full; 0x07e0 = see-through */
static bool dc_heart_rom;
/* A cartridge block: from memory if the core holds it, else read from the file (cartridges bigger than the free PSRAM
 * stream some blocks; Godzilla PenC kept its hearts in one of those) */
static FILE *dc_cart_f;
static const uint8_t *dc_cart_block(Dmc *d, unsigned blk, uint8_t *scratch)
{
    const uint8_t *b = dmc_rom_block(d, blk);
    if (b || !dc_cart_f || !scratch) return b;
    if (fseek(dc_cart_f, (long)blk * 65536L, SEEK_SET) != 0 || fread(scratch, 1, 65536, dc_cart_f) != 65536) return NULL;
    return scratch;
}
static bool dc_rom_bytes(Dmc *d, uint32_t off, uint8_t *out, uint32_t n)
{
    while (n) {
        const uint8_t *b = dmc_rom_block(d, off >> 16);
        uint32_t k = 65536 - (off & 0xffff); if (k > n) k = n;
        if (b) memcpy(out, b + (off & 0xffff), k);
        else if (!dc_cart_f || fseek(dc_cart_f, (long)off, SEEK_SET) != 0 || fread(out, 1, k, dc_cart_f) != k) return false;
        out += k; off += k; n -= k;
    }
    return true;
}
static bool dc_hearts_at(Dmc *d, uint32_t full)  /* the two tiles at full (full heart) and full - 1152 (empty), checked */
{
    static EXT_RAM_BSS_ATTR uint8_t tile[2][1152];
    if (full < 1152) return false;
    if (!dc_rom_bytes(d, full, tile[1], 1152) || cls_fnv_add(0x811c9dc5u, tile[1], 1152) != 0x5b30af80u) return false;
    if (!dc_rom_bytes(d, full - 1152, tile[0], 1152) || cls_fnv_add(0x811c9dc5u, tile[0], 1152) != 0x13cbeb96u) return false;
    for (int k = 0; k < 2; k++)
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                const int o = ((y * 3 + 1) * 24 + x * 3 + 1) * 2;
                dc_heart[k][y * 8 + x] = (uint16_t)(tile[k][o] | tile[k][o + 1] << 8);
            }
    return true;
}
static void dc_find_hearts(Dmc *d, const char *path, const char *file)
{
    const int64_t t0 = esp_timer_get_time();
    dc_heart_rom = false;
    dc_cart_f = fopen(path, "rb");
    char key[12]; snprintf(key, sizeof key, "h%08lx", (unsigned long)rs_fnv((const uint8_t *)file, strlen(file)));
    nvs_handle_t h; uint32_t at = 0; bool cached = false;
    if (nvs_open("dmc", NVS_READWRITE, &h) == ESP_OK) {
        cached = nvs_get_u32(h, key, &at) == ESP_OK;
        if (cached && at && dc_hearts_at(d, at)) dc_heart_rom = true;   /* (remembered: only the two tiles are read) */
        else if (!cached || at) {
            uint8_t *scratch = heap_caps_malloc(65536, MALLOC_CAP_SPIRAM);
            at = 0;
            for (unsigned blk = 0; blk < 128 && !dc_heart_rom; blk++) {
                const uint8_t *b = dc_cart_block(d, blk, scratch);
                if (!b) continue;
                for (uint32_t i = 0; i + 1 < 65536; i += 2)
                    if (b[i] == 0x16 && b[i + 1] == 0xed && blk * 65536u + i >= 246 && dc_hearts_at(d, blk * 65536u + i - 246)) {
                        at = blk * 65536u + i - 246; dc_heart_rom = true; break;
                    }
            }
            heap_caps_free(scratch);
            nvs_set_u32(h, key, at); nvs_commit(h);   /* (0 = this cartridge has none: not searched again) */
        }
        nvs_close(h);
    }
    if (dc_cart_f) { fclose(dc_cart_f); dc_cart_f = NULL; }
    ESP_LOGI(TAG, "[DMC] status-bar hearts %s (%lld ms)", dc_heart_rom ? "from the cartridge" : "not found: our own", (long long)((esp_timer_get_time() - t0) / 1000));
}
/* (2026-12-22, owner: the right hearts looked purple) the cartridge's red heart turned sky blue (like our own drawing's
 * 0x359f): its redness becomes blue with some green, its whites stay white, dark reds become dark blues */
static uint16_t dc_blue(uint16_t c)
{
    const int r = c >> 11, g = ((c >> 5) & 63) / 2, b = c & 31;
    const int lo = r < g ? (r < b ? r : b) : (g < b ? g : b), hi = r > lo ? r - lo : 0;
    if (!hi) return c;                          /* (greys and whites unchanged) */
    const int R = lo + hi / 5, G = lo + hi * 7 / 10, B = lo + hi;
    return (uint16_t)(((R > 31 ? 31 : R) << 11) | ((G > 31 ? 31 : G) * 2 << 5) | (B > 31 ? 31 : B));
}
static bool dc_sb_on;                            /* (the screenshot bar is open; more below) */
static bool dc_cm_force;                         /* (the border was drawn again: draw MISTAKES again too) */
static void dc_bars(void)
{
    if(!s_bars_on || dc_zoom==5)return;
    {   /* MISTAKES (2026-12-31, owner: as the Tamagotchis): the care mistakes of this growth stage under the picture;
         * hidden while the screenshot bar sits there, drawn again when it closes */
        static int drawn=-2; static bool sb;
        const int cm=s_mistakes_on ? s_dc_cm : -1;
        const bool sbn=dc_sb_on || s_ob_on;   /* (or the ONLINE button) */
        if(cm!=drawn || dc_cm_force || sb!=sbn){
            if(!sbn){ s_bar_cm=cm; mistakes_draw(true); }
            drawn=cm; sb=sbn; dc_cm_force=false;
        }
    }
    unsigned v=__atomic_load_n(&dc_stats,__ATOMIC_ACQUIRE);
    if(v==dc_drawn_stats)return;

    dc_drawn_stats=v;
    /* Four native hearts per stat. Restore the underlying shell in all
     * transparent cells and when the pet is absent. */
    static const uint8_t heart[]={0x66,0xff,0xff,0xff,0x7e,0x3c,0x18,0};
    for(int side=0;side<2;side++){
        /* (2026-12-28, owner: at the smaller zooms the hearts stayed at the screen edges) next to the picture,
         * 10 px from it, never closer than 12 px to the screen edge */
        const int lo=(SCR_W-DMC_WIDTH*dc_zoom)/2;
        int x0=side ? SCR_W-lo+10 : lo-10-24;
        if(x0<12)x0=12;
        if(x0>SCR_W-36)x0=SCR_W-36;
        const int y0=SCR_H/2-64;
        const int level=(v>>(4*side))&7;
        for(int y=0;y<128;y++)for(int x=0;x<24;x++){
            int row=(y%32-4),col=x/3;
            uint16_t c=shell_at(x0+x,y0+y);
            bool ink=v && row>=0 && row<24 && (heart[row/3]&(128u>>col));
            if(dc_heart_rom){                    /* the cartridge's own hearts */
                ink=false;
                if(v && row>=0 && row<24){
                    const bool full=3-y/32<level;
                    const uint16_t h=dc_heart[full][(row/3)*8+col];
                    if(h!=0x07e0){c=side && full ? dc_blue(h) : h; ink=true;}
                }
            }
            else if(ink){
                bool full=3-y/32<level;
                c=full ? (side?0x359f:0xe987) : 0xc638;
                if(row<6 && col==2)c=0xffff;
                if(row>=12)c=(uint16_t)((c&0xf7de)>>1);
            }
            if(c || s_bezel_col)c=dc_shell_px(c,x0+x,y0+y);
            s_strip[y*24+x]=__builtin_bswap16(c);
        }
        blit_sync(x0,y0,x0+24,y0+128,s_strip);
    }
}
/* (2026-12-22, owner) the screenshot button for Digimon Color: the colour games' bar (shotbar_render: camera + X) in
 * the bottom border; touch on only while it is open. 5X has no border: SCREENSHOT IN 3S there (and on the 1.54). */
static bool dc_sb_on;
static int64_t dc_sb_until;                       /* "SAVED" / "FAILED" shown until then */
static bool dc_sb_possible(void)
{
#if CONFIG_TAMANEST_BOARD_LCD154
    return false;
#else
    return dc_zoom <= 4;
#endif
}
static int dc_sb_y(void) { const int lo = (SCR_W - DMC_WIDTH * dc_zoom) / 2; return (SCR_H - lo + (lo - SB_H * 3) / 2) & ~1; }
static void dc_sb_draw(void)
{
    if (dc_zoom >= 5) return;
    const int y0 = dc_sb_y();
    const bool on = (dc_sb_on || s_ob_on) && shotbar_render_bar(dc_sb_on);   /* (or the ONLINE button) */
    const int rows = (STRIP_BYTES / 2 / SB_W) & ~1;
    for (int Y = 0; Y < SB_H * 3; Y += rows) {
        const int ye = Y + rows < SB_H * 3 ? Y + rows : SB_H * 3;
        uint16_t *o = s_strip;
        for (int yy = Y; yy < ye; yy++)
            for (int X = 0; X < SB_W; X++) {
                const int i = yy * SB_W + X;
                if (on && s_sb_a[i]) { *o++ = s_sb_buf[i]; continue; }
                uint16_t c = shell_at(SB_X0 + X, y0 + yy);
                if (c || s_bezel_col) c = dc_shell_px(c, SB_X0 + X, y0 + yy);
                *o++ = __builtin_bswap16(c);
            }
        blit_sync(SB_X0, y0 + Y, SB_X0 + SB_W, y0 + ye, s_strip);
    }
}
static void dc_sb_close(const char *why)
{
    if (!dc_sb_on) return;
    dc_sb_on = false; s_shotbar_state = 0; dc_sb_until = 0;
    touch_enable(false);
    if (!s_lcd_off_shown) dc_sb_draw();
    ESP_LOGI(TAG, "[DMC] screenshot button off (%s)", why);
}
static void dc_sb_update(int64_t now)            /* session loop: touches on the bar */
{
    static bool was_down;
    static int64_t next;
    if (!dc_sb_on) { was_down = false; return; }
    if (!dc_light || !dc_sb_possible()) { dc_sb_close(!dc_light ? "the toy switched its screen off" : "no room for it"); was_down = false; return; }
    if (dc_sb_until && now >= dc_sb_until) { dc_sb_until = 0; s_shotbar_state = 0; dc_sb_draw(); }
    if (now < next) return;
    next = now + 15000;
    int px, py;
    const bool down = touch_panel(&px, &py);
    if (down && !was_down) {
        const int y0 = dc_sb_y();
        const bool row = py >= y0 - 24 && py < y0 + SB_H * 3 + 24;
        if (row && px >= SB_X0 - 12 && px < SB_X0 + SB_CW * 3 + SB_GAP * 3 / 2) {
            s_shotbar_state = 1; dc_sb_draw();
            char name[80];
            shot_grab();
            bsp_display_brightness_set(s_brightness / 4);   /* (shutter blink) */
            vTaskDelay(pdMS_TO_TICKS(70));
            bsp_display_brightness_set(s_brightness);
            s_shotbar_state = shot_save(name, sizeof name) ? 3 : 4;
            dc_sb_until = esp_timer_get_time() + 1500000;
            dc_sb_draw();
        } else if (row && px >= SB_XG - SB_GAP * 3 / 2 && px < SB_XG + SB_GW * 3 + SB_GAP * 3 / 2) {
            if (!s_gif_rec && !s_gif_busy && !s_gif_done) {   /* (2026-12-28) GIF: record now, for the GIF LENGTH */
                if (!gif_begin(0)) s_gif_show = -3;
                dc_sb_draw();
            }
        } else if (row && px >= SB_X1 - SB_GAP * 3 / 2 && px < SB_X1 + SB_XW * 3 + 16) {
            s_shotbar_state = 2; dc_sb_draw();
            vTaskDelay(pdMS_TO_TICKS(120));
            dc_sb_close("X");
        }
    }
    was_down = down;
}
static void dc_border(void)
{
    if(dc_zoom>=5)return;
    const int lo=(SCR_W-DMC_WIDTH*dc_zoom)/2,hi=SCR_W-lo;
    if(!s_bezel_col && !s_shell_pic)panel_fill_black(0,0,SCR_W,SCR_H);
    else {
        bezel_rect(0,0,SCR_W,lo);
        bezel_rect(0,hi,SCR_W,SCR_H);
        bezel_rect(0,lo,lo,hi);
        bezel_rect(hi,lo,SCR_W,hi);
    }
    dc_drawn_stats=0;
    dc_cm_force=true;
    dc_bars();
    if(clock_shown() || s_shot_show)game_clock_draw();
    battery_draw();
    if(dc_sb_on)dc_sb_draw();
}

_Static_assert(sizeof(DcDamage)<=STRIP_BYTES,"DMC band plan");
/* Snapshot dirty bands under s_ready_mtx. Keep the unfiltered source for
 * screenshots and menu previews. Window merging happens after unlocking. */
static bool dc_snapshot(DcDamage *damage,unsigned rows,bool full)
{
    bool changed=false;
    for(int y=0;y<DMC_HEIGHT;y++){
        if(!(rows&(1u<<((y+DMC_LCD_TOP)>>4))))continue;
        const uint16_t *src=s_ready[y];
        uint16_t *last=s_shown[y];
        if(!full){
            if(!memcmp(src,last,DMC_WIDTH*sizeof *src))continue;
            const DcWord *a=(const DcWord *)(const void *)src;
            const DcWord *b=(const DcWord *)(const void *)last;
#if CONFIG_TAMANEST_BOARD_LCD154
            uint32_t mask=0;
            for(int i=0;i<DMC_WIDTH/4;i++,a+=2,b+=2)
                if((a[0]^b[0])|(a[1]^b[1]))mask|=1u<<i;
            damage->mask[y/2]|=mask;
#else
            uint32_t lo=0,hi=0;
            for(int i=0;i<DMC_WIDTH/4;i++,a+=2,b+=2){
                if(a[0]!=b[0])lo|=1u<<i;
                if(a[1]!=b[1])hi|=1u<<i;
            }
            damage->left[y/2]|=lo;
            damage->right[y/2]|=hi;
            damage->mask[y/2]|=lo|hi;
#endif
        }
        memcpy(last,src,DMC_WIDTH*sizeof *src);
        changed=true;
    }
    return changed;
}

typedef struct { uint16_t a,b,c,d; } DcCell;
static inline DcCell dc_cell(uint16_t raw,int z,int fx)
{
    uint16_t p=dc_tint(raw);
    DcCell c={p,p,p,p};
    if(fx==FX_GRID)c.b=c.c=c.d=dc_dim(p,z);
    else if(fx==FX_MATRIX){
        c.b=c.c=r02_lcd_mask(p,1,0,2,dc_strength);
        c.d=r02_lcd_mask(p,1,1,2,dc_strength);
    }else if(fx==FX_STRIPES){
        c.a=c.c=r02_lcd_mask(p,0,0,1,dc_strength);
        c.b=c.d=r02_lcd_mask(p,1,0,1,dc_strength);
    }
    return c;
}
static inline uint32_t dc_pair(uint16_t a,uint16_t b)
{
    return __builtin_bswap16(a)|((uint32_t)__builtin_bswap16(b)<<16);
}

/* (Rurounik R78, for the Digivice) the drawing code takes any RGB565 picture: base, row stride, size */
typedef struct { const uint16_t *base; int stride,w,h; } ColourFrame;
#if CONFIG_TAMANEST_BOARD_LCD154
#include "dmc_lcd154.inc"
#else
/* Two adjacent guest pixels occupy exactly z 32-bit words. Emit aligned
 * panel-order pairs even when an odd zoom puts a boundary inside a word.
 * Grid reserves one sample on the right, matrix and stripe split in half. */
static inline void dc_emit_pair(DcWord *out,int z,bool grid,
                                uint16_t a,uint16_t b,uint16_t c,uint16_t d)
{
    if(z==4){
        out[0]=dc_pair(a,a);
        out[1]=dc_pair(grid?a:b,b);
        out[2]=dc_pair(c,c);
        out[3]=dc_pair(grid?c:d,d);
    }else if(z==5){
        out[0]=dc_pair(a,a);
        out[1]=dc_pair(a,grid?a:b);
        out[2]=dc_pair(b,c);
        out[3]=dc_pair(c,c);
        out[4]=dc_pair(grid?c:d,d);
    }else if(z==3){
        out[0]=dc_pair(a,a);
        out[1]=dc_pair(b,c);
        out[2]=dc_pair(c,d);
    }else{
        out[0]=dc_pair(a,b);
        out[1]=dc_pair(c,d);
    }
}

static void dc_expand(uint16_t *dst,const uint16_t *src,int count)
{
    int z=dc_zoom,w=count*z,fx=dc_effect;
    DcWord *top=(DcWord *)(void *)dst;
    if(z==1){
        for(int x=0;x<count;x+=2)*top++=dc_pair(dc_tint(src[x]),dc_tint(src[x+1]));
        return;
    }
    bool grid=fx==FX_GRID;
    int split=grid?z-1:fx==FX_MATRIX?(z+1)/2:z;
    DcWord *bottom=top+split*w/2;
    DcCell b={0};
    for(int x=0;x<count;x+=2,top+=z){
        DcCell a=x && src[x]==src[x-1]?b:dc_cell(src[x],z,fx);
        b=src[x+1]==src[x]?a:dc_cell(src[x+1],z,fx);
        dc_emit_pair(top,z,grid,a.a,a.b,b.a,b.b);
        if(split<z){
            dc_emit_pair(bottom,z,grid,a.c,a.d,b.c,b.d);
            bottom+=z;
        }
    }
    for(int i=1;i<z;i++)if(i!=split)
        memcpy(dst+i*w,dst+(i>split?split*w:0),w*sizeof(*dst));
}

static bool dc_send(const ColourFrame *frame,const DcRegion *windows,unsigned count,bool dual)
{
    const int z=dc_zoom,x0=(SCR_W-frame->w*z)/2,y0=(SCR_H-frame->h*z)/2;
    int flip=0;
    for(unsigned i=0;i<count;i++){
        const int left=windows[i].l,right=windows[i].r,bottom=windows[i].b;
        const int w=(right-left)*z;
        /* Only odd zoom needs an even guest row count for QSPI. */
        int rows=STRIP_BYTES/(2*w*z);
        if(z&1)rows&=~1;
        if(rows<2){if(dual)panel_cmd(0x00);return false;}
        for(int y=windows[i].t;y<bottom;y+=rows){
            int end=y+rows<bottom ? y+rows : bottom;
            uint16_t *buf=flip?dc_extra:s_strip;
            for(int sy=y;sy<end;sy++){
                uint16_t *dst=buf+(sy-y)*w*z;
                const uint16_t *src=frame->base+sy*frame->stride+left;
                if(sy>y && !memcmp(src,src-frame->stride,(right-left)*sizeof(*src)))
                    memcpy(dst,dst-w*z,w*z*sizeof(*dst));
                else dc_expand(dst,src,right-left);
            }
            if((dual ? esp_lv_adapter_dummy_draw_blit(s_disp,x0+left*z,y0+y*z,x0+right*z,y0+end*z,buf,false)
                     : blit_sync(x0+left*z,y0+y*z,x0+right*z,y0+end*z,buf))!=ESP_OK){   /* (see blit_sync) */
                if(dual)panel_cmd(0x00);
                return false;
            }
            if(dual)flip^=1;
        }
    }
    return !dual || panel_cmd(0x00)==ESP_OK;
}

static bool colour_flush(const ColourFrame *frame,const DcRegion *windows,unsigned count)
{
    if(dc_send(frame,windows,count,dc_extra!=NULL))return true;
    ESP_LOGW(TAG,"[DMC] panel retry, single DMA buffer");
    free(dc_extra); dc_extra=NULL;
    const DcRegion full={0,0,frame->w,frame->h};
    return dc_send(frame,&full,1,false);
}
#endif
static bool dc_flush(const DcRegion *windows,unsigned count)
{
    const ColourFrame frame={s_shown[0],GRAM_W,DMC_WIDTH,DMC_HEIGHT};
    return colour_flush(&frame,windows,count);
}
/* Paused menu previews never consume dirty rows, run the guest or
 * overwrite the unfiltered pixels used by screenshots and resume. */
static void dc_preview_frame(void)
{
    const DcRegion full={0,0,DMC_WIDTH,DMC_HEIGHT};
    dc_border();
    dc_flush(&full,1);
}
static void dc_shell_preview(void)
{
    const int saved=dc_zoom;
    if(dc_zoom==5)dc_zoom=4; // leave room for the shell only inside the picker
    dc_preview_frame();
    dc_zoom=saved;
}
static void dc_sat_preview(int k,int n,int value)
{
    dc_preview_frame();
    sat_slider_draw(k,n,value);
}
static int64_t dc_wake_until;          /* (owner 2026-12-22) the quick menu closed on a dark toy: a short A wakes it */
static bool dc_wake_lit;               /* (2026-12-26) the shell was lit for a key press before the toy lit its screen */
static void dc_present(bool *force)
{
    xSemaphoreTake(s_ready_mtx,portMAX_DELAY);
    if(!dc_picture){xSemaphoreGive(s_ready_mtx);return;}
    if(!dc_light && esp_timer_get_time()<dc_wake_until+400000){xSemaphoreGive(s_ready_mtx);return;}   /* (waking: no dark flash) */
    dc_picture=false;
    const unsigned rows = *force || !dc_rows || s_lcd_off_shown ? 0xffu : dc_rows;   /* (waking: everything) */
    dc_rows=0;
    if(!dc_light){
        xSemaphoreGive(s_ready_mtx);
        if(!s_lcd_off_shown){
            ESP_LOGI(TAG,"[DMC] the game switched its screen off");
            bsp_display_brightness_set(0);
            panel_fill_black(0,0,SCR_W,SCR_H);
            panel_sleep();
            s_lcd_off_shown=true;
            low_power(true);                       /* (2026-12-22) the board may light-sleep, as in the other games */
        }
        *force=true;
        return;
    }
    int64_t begin=esp_timer_get_time();
    const bool waking=s_lcd_off_shown;
    if(waking)*force=true;
    DcDamage *damage=(DcDamage *)(void *)s_strip;
    if(!*force)memset(damage,0,sizeof(*damage));
    bool changed=dc_snapshot(damage,rows,*force);
    xSemaphoreGive(s_ready_mtx);
    if(!changed)return;
    /* Sleep-out can wait for the panel. Let the emulator produce the next
     * frame meanwhile, and leave brightness at zero until DMA completes. */
    if(waking){
        low_power(false);
        panel_wake_begin();
        ESP_LOGI(TAG,"[DMC] the game switched its screen on");
    }
    DcRegion windows[DC_MAX_WINDOWS];
    const DcRegion full={0,0,DMC_WIDTH,DMC_HEIGHT};
    unsigned count=1;
    if(*force){
        dc_border();
        windows[0]=full;
    } else {
        count=dc_windows(damage,windows,dc_zoom);
#if !CONFIG_TAMANEST_BOARD_LCD154
        dc_trim(damage,windows,count);
#endif
    }
    pm_hold(s_pm_disp,true);
    const bool flushed=dc_flush(windows,count);
    pm_hold(s_pm_disp,false);
    if(!flushed){
        if(waking){
            bsp_display_brightness_set(0);
            panel_wake_end();
            panel_sleep();
            low_power(true);
        }
        *force=true;
        xSemaphoreTake(s_ready_mtx,portMAX_DELAY);
        dc_picture=true;
        xSemaphoreGive(s_ready_mtx);
        return;
    }
    dc_has_frame=true;
    if(waking){
        panel_wake_end();
        bsp_display_brightness_set(s_brightness);
        s_lcd_off_shown=false;
        if(dc_wake_lit){dc_wake_lit=false;ESP_LOGI(TAG,"[DMC] picture after the key press (shell shown at once)");}
    }
    *force=false;
    unsigned us=(unsigned)(esp_timer_get_time()-begin);
    if(!dc_sent)dc_draw_sum=0;
    dc_draw_sum+=us;
    if(us>dc_blit_peak)dc_blit_peak=us;
    dc_sent++;
}

static void dc_thumbnail(Dmc *d, const char *file)
{
    PetPic *p=s_load_pet;
    if(!p || !dmc_pet(d,p->px,PET_KEY,&p->w,&p->h))return;
    p->magic=PET_MAGIC;p->x=p->y=0;
    char path[160],tmp[168];
    save_path(path,sizeof path,file,".pet");
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE *f=fopen(tmp,"wb");
    if(!f)return;
    size_t n=8u+2u*p->w*p->h;
    bool ok=fwrite(p,1,n,f)==n;
    if(fclose(f)!=0 || !ok){remove(tmp);return;}
    if(rename(tmp,path)!=0){
        if(errno==EEXIST && !remove(path) && !rename(tmp,path))return;
        remove(tmp);
    }
}
/* after SAVE & QUIT / SAVE & POWER OFF / the low-battery exit: the pet's picture (with walking frames once seen);
 * if no look has worked yet this session, the old one-picture way */
static void dc_saved(Dmc *d, const char *file)
{
    if (s_pet_ok) pet_write(file); else dc_thumbnail(d, file);
}
static bool dc_export(Dmc *d,bool portable)
{
    char stem[64],path[128];
    snprintf(stem,sizeof stem,"%s",s_game_file);
    char *dot=strrchr(stem,'.');
    if(dot)*dot=0;
    mkdir("/sdcard/exports",0777);
    uint32_t stamp;
    if(!shared_time(&stamp))stamp=(uint32_t)(esp_timer_get_time()/1000000);
    for(int n=0;n<100;n++){
        snprintf(path,sizeof path,"/sdcard/exports/%s%s_%lu_%02d.sav",portable?"20TH_":"",stem,(unsigned long)stamp,n);
        struct stat info;
        if(stat(path,&info)==0)continue;
        if(errno!=ENOENT)return false;
        return portable ? dmc_export20(d,path) : dmc_save(d,path)==DMC_OK;
    }
    return false;
}
static void dc_overlay(int64_t now,bool changed)
{
    static int64_t result_until,next;
    static int minute=-2;
    bool redraw=false;
    if(s_shot_at && !dc_radio_busy()){
        int left=(int)((s_shot_at-now+999999)/1000000);
        if(left>0){
            if(s_shot_show!=left){s_shot_show=left;redraw=true;}
        }else{
            char name[80];
            s_shot_at=0;
            shot_grab();
            bsp_display_brightness_set(s_brightness/4);
            vTaskDelay(pdMS_TO_TICKS(70));
            bsp_display_brightness_set(s_brightness);
            s_shot_show=shot_save(name,sizeof name)?-1:-2;
            result_until=esp_timer_get_time()+1500000;
            redraw=true;
        }
    }else if(s_shot_show<0 && now>=result_until){s_shot_show=0;redraw=true;}
    if(dc_zoom>=5)return;
    if(now>=next){
        if(clock_shown()){
            int m=clock_minute();
            if(m!=minute){minute=m;redraw=true;}
        }
        if(s_bat_chg || s_bat_pct<=10)changed=true;
        next=now+500000;
    }
    if(redraw)game_clock_draw();
    if(changed)battery_draw();
    dc_bars();
}
static bool dc_pause(bool periodic)
{
    dc_periodic=periodic;
    int old = DC_RUN;
    if (!__atomic_compare_exchange_n(&dc_phase,&old,DC_REQUEST,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return false;
    while (dc_state() == DC_REQUEST) { if (s_emu_task_h) xTaskNotifyGive(s_emu_task_h); vTaskDelay(1); }   /* (wake a napping worker) */
    return dc_state() == DC_PAUSED;
}
static void dc_release_keys(void)
{
    while (s_keys) { keys_poll(); vTaskDelay(pdMS_TO_TICKS(5)); }
}
#pragma GCC push_options
#pragma GCC optimize ("Os")   /* (2026-12-30, app space: menu screens) */
#include "digi_bank.inc"   /* (Rurounik's Digimon Bank / Digidex, 2026-12-29) */
#define DC_ROOM_HOST online_host()   /* (TamaNest 2026-12-31) the relay address, which our website can change */
#include "dmc_online.inc"   /* (Rurounik R83-R85) online battles */

static bool net_touch(PlusInput *input,bool offer,int64_t now,bool blocked);
static void ob_show(bool on);
static bool dc_net_open(Dmc *d)
{
    int old=DC_RUN;
    dc_periodic=false;
    if(!__atomic_compare_exchange_n(&dc_phase,&old,DC_NET_REQUEST,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return false;
    while(dc_state()==DC_NET_REQUEST || dc_state()==DC_REQUEST){
        if(s_emu_task_h)xTaskNotifyGive(s_emu_task_h);
        vTaskDelay(1);
    }
    if(dc_state()!=DC_PAUSED)return false;
    s_btn_mask=0;
    tone_reset();
    s_vlcd_direct=true;
    pm_hold(s_pm_ui,true);
    dc_net_menu(d);
    net_screens_done();
    dc_release_keys();
    s_vlcd_direct=false;
    pm_hold(s_pm_ui,false);
    dc_set(DC_RUN);
    return true;
}
#include "digi_theme.inc"  /* (its colours from the menu THEME, or his ORIGINAL ones) */
#pragma GCC pop_options
/* (owner 2026-12-22) the same quick menu as the other games: BRIGHTNESS, SOUND, PICTURE >, SHELL >, GAME >, SCREENSHOT,
 * then under a line SAVE & QUIT, SAVE & POWER OFF, RESTART ROM, EXPORT SAVE (the last three ask for B again). C goes
 * back to the game; saving happens on its own (every 60 s and on leaving). Digimon Color keeps its own picture settings
 * (dc_display_menu) under PICTURE. Returns true when the game should be left (saved first). */
/* EZTOOLS (2026-12-30, Discord requests): EZCARE (hunger + strength full, calls cancelled, sickness cured like the game's
 * medicine), EZMISTAKE (the care mistakes of this growth stage), EZGROW. Offsets per cartridge: care_at / grow_at in
 * dmc.cpp. Return true when the quick menu should close (back to the game). */
static bool dc_ezgrow(Dmc *d)                      /* (2026-12-30: EZGROW - the evolution timer to one minute, the pet aged by the skipped time) */
{
    if (!dc_pause(false)) return true;
    const int32_t left = dmc_grow_minutes(d);
    const int32_t age = dmc_grow_age_after(d);   /* (2026-12-30: read while the game is paused, like left) */
    dc_set(DC_RUN);
    if (left < 0) { tool_msg(IC_GROW " EZGROW", "YOUR DIGIMON HAS NO EVOLUTION WAITING, OR IT IS ALREADY FULLY GROWN.", NULL); return false; }
    if (left <= 1) { tool_msg(IC_GROW " EZGROW", "YOUR DIGIMON EVOLVES WITHIN A MINUTE.", NULL); return false; }
    char msg[256];
    if (left >= 1440) snprintf(msg, sizeof msg, "IT WOULD GROW BY ITSELF IN %ld D %ld H. ", (long)(left / 1440), (long)(left / 60 % 24));
    else if (left >= 60) snprintf(msg, sizeof msg, "IT WOULD GROW BY ITSELF IN %ld H %ld MIN. ", (long)(left / 60), (long)(left % 60));
    else snprintf(msg, sizeof msg, "IT WOULD GROW BY ITSELF IN %ld MIN. ", (long)left);
    {   /* (2026-12-30) the skipped time is added to its age, as if it had passed */
        size_t ml = strlen(msg);
        if (age >= 0) { snprintf(msg + ml, sizeof msg - ml, "IT WILL BE AGE %ld, AS IF THAT TIME HAD PASSED. ", (long)age); ml = strlen(msg); }
        snprintf(msg + ml, sizeof msg - ml, "%s", age >= 0 ? "IF IT DOES NOT MEET THE NEEDS FOR ITS NEXT FORM YET, IT STAYS AS IT IS."
                                                           : "THE GAME CHECKS THE NEEDS FOR THE NEXT FORM AT ONCE: IF THEY ARE NOT MET YET, YOUR DIGIMON STAYS AS IT IS.");
    }
    tool_msg(IC_GROW " EZGROW", msg, NULL);
    const char *const ask[] = { IC_GROW " GROW NOW", IC_CANCEL " CANCEL" };
    if (run_list(IC_GROW " EZGROW", ask, 2, 1) != 0) return false;
    if (!dc_pause(false)) return true;
    const bool ok = dmc_grow_now(d);
    dc_set(DC_RUN);
    ESP_LOGI(TAG, "EZGROW (Digimon): %s, %ld minutes were left", ok ? "evolution in one minute" : "nothing changed", (long)left);
    if (ok) return true;                   /* back to the game: it evolves within a minute */
    tool_msg(IC_GROW " EZGROW", "THE GAME WAS BUSY. NOTHING WAS CHANGED.", NULL);
    return false;
}
/* GAME INFO (2027-01-02): name, file, care mistakes, hunger and strength (as its status screen, out of 4), age and the
 * minutes to its next evolution (read once while the game is paused: the countdown only moves once a minute) */
static void dc_game_info(Dmc *d)
{
    InfoRows *r = &s_info;
    info_head(r);
    if (dc_pause(false)) {
        const DmcMeters m = dmc_meters(d);
        const int32_t cm = dmc_mistakes(d), left = dmc_grow_minutes(d);
        dc_set(DC_RUN);
        if (m.valid) {
            if (cm >= 0) info_add(r, "CARE MISTAKES", "%ld", (long)cm);
            info_add(r, "HUNGER", "%d OF 4", m.food);
            info_add(r, "STRENGTH", "%d OF 4", m.strength);
            char t[24]; if (left < 0) snprintf(t, sizeof t, "NONE WAITING"); else info_minutes(t, sizeof t, left);
            info_add(r, "NEXT EVOLUTION", "%s", t);
            r->note = "MISTAKES: THIS GROWTH STAGE";
        }
    }
    while (!info_draw_wait(r)) { }
}
static bool dc_eztools(Dmc *d)
{
    int sel = 0;
    bool done = false;
    for (;;) {
        if (!dc_pause(false)) return true;
        const int32_t cm = dmc_mistakes(d);
        dc_set(DC_RUN);
        if (cm < 0) { tool_msg(IC_TOOLS " EZTOOLS", "EZTOOLS WORK ONCE YOUR DIGIMON HAS HATCHED.", NULL); return false; }
        char mi[24], mv[8];
        snprintf(mv, sizeof mv, "%ld", (long)cm);
        list_item(mi, sizeof mi, IC_MISTAKE " EZMISTAKE", mv);
        const char *items[] = { done ? IC_HEART " EZCARE: DONE" : IC_HEART " EZCARE", mi, IC_GROW " EZGROW" };
        const int r = run_list(IC_TOOLS " EZTOOLS", items, 3, sel);
        if (r < 0) return false;
        sel = r;
        if (r == 0) {
            if (!dc_pause(false)) return true;
            const int rc = dmc_care(d);
            dc_set(DC_RUN);
            ESP_LOGI(TAG, "EZCARE (Digimon): %s%s", rc < 0 ? "no pet" : (rc & 1) ? "hunger and strength filled" : "meters were full",
                     rc > 0 && (rc & 2) ? ", sickness cured" : "");
            if (rc < 0) tool_msg(IC_TOOLS " EZCARE", "THE GAME WAS BUSY. NOTHING WAS CHANGED.", NULL);
            else done = true;
        } else if (r == 1) {
            const int nv = mistakes_edit((int)cm, 99, "IN THIS GROWTH STAGE");
            if (nv == cm) continue;
            if (!dc_pause(false)) return true;
            const bool ok = dmc_set_mistakes(d, (unsigned)nv);
            dc_set(DC_RUN);
            if (!ok) tool_msg(IC_MISTAKE " EZMISTAKE", "THE GAME WAS BUSY. NOTHING WAS CHANGED.", NULL);
        } else if (dc_ezgrow(d)) return true;
    }
}
static bool dc_menu(Dmc *d, const char *save)
{
    int sel = 0;
    bool restart_armed = false, export_armed = false, off_armed = false;
    mem_watch_sample();                            /* (MEMORY WATCH) */
    for (;;) {
        char light[24], volume[24], pic[24], shell[24], game[24], value[12];
        snprintf(value, sizeof value, "%d%%", s_brightness);
        list_item(light, sizeof light, IC_SUN " BRIGHTNESS", value);
        snprintf(value, sizeof value, "%d%%", s_sound);
        list_item(volume, sizeof volume, IC_SOUND " SOUND", s_sound ? value : "OFF");
        list_item(pic, sizeof pic, IC_SCREEN " PICTURE", ">");
        list_item(shell, sizeof shell, IC_SHELL " SHELL", ">");   /* (2026-12-28: as the other games; at FULL the shell is hidden) */
        list_item(game, sizeof game, IC_EXTRAS " GAME", ">");
        char ezt[24]; list_item(ezt, sizeof ezt, IC_TOOLS " EZTOOLS", ">");
        char gl[24]; list_item(gl, sizeof gl, IC_CHILD " GIF LENGTH", s_gif_sec == 3 ? "3S" : s_gif_sec == 10 ? "10S" : "5S");
        enum { D_LIGHT, D_SOUND, D_PIC, D_SHELL, D_GAME, D_BANK, D_GROW, D_INFO, D_SHOT, D_GIF, D_QUIT, D_OFF, D_RESTART, D_EXPORT };
        const char *items[16]; int ids[16], n = 0;   /* (2027-01-02: GAME INFO added; EZTOOLS can be switched off in SETTINGS) */
        items[n] = light; ids[n++] = D_LIGHT; items[n] = volume; ids[n++] = D_SOUND; items[n] = pic; ids[n++] = D_PIC;
        items[n] = shell; ids[n++] = D_SHELL; items[n] = game; ids[n++] = D_GAME; items[n] = IC_CDIGI " DIGIMON BANK"; ids[n++] = D_BANK;
        if (s_ez_on) { items[n] = ezt; ids[n++] = D_GROW; }
        items[n] = IC_ABOUT " GAME INFO"; ids[n++] = D_INFO;
        items[n] = dc_sb_possible() ? IC_CAMERA " SCREENSHOT" : IC_CAMERA " SCREENSHOT IN 3S"; ids[n++] = D_SHOT;
        items[n] = dc_sb_possible() ? gl : IC_CAMERA " RECORD GIF"; ids[n++] = D_GIF;   /* (2026-12-28: as the other games) */
        const int quit_at = n;
        items[n] = IC_QUIT " SAVE & QUIT"; ids[n++] = D_QUIT;
        items[n] = off_armed ? IC_POWER " SAVE+OFF: B AGAIN" : IC_POWER " SAVE & POWER OFF"; ids[n++] = D_OFF;
        items[n] = restart_armed ? IC_RESTART " RESTART: B AGAIN" : IC_RESTART " RESTART ROM"; ids[n++] = D_RESTART;
        items[n] = export_armed ? IC_EXPORT " EXPORT: B AGAIN" : IC_EXPORT " EXPORT SAVE"; ids[n++] = D_EXPORT;
        s_list_sep = quit_at;
        int ri = run_list(IC_QUICK " QUICK MENU", items, n, sel);
        s_list_sep = -1;
        if (ri < 0) return false;                   /* C: back to the game */
        sel = ri;
        const int r = ids[ri];
        if (r != D_OFF) off_armed = false;
        if (r != D_RESTART) restart_armed = false;
        if (r != D_EXPORT) export_armed = false;
        if (r == D_LIGHT) brightness_edit();
        else if (r == D_SOUND) sound_edit();
        else if (r == D_PIC) dc_display_menu();
        else if (r == D_SHELL) border_menu();
        else if (r == D_GAME) {
            const int pink = s_pink_poop;
            const bool close = game_menu();
            if (pink != s_pink_poop) {                 /* (2026-12-30: POOP COLOUR changed) */
                if (!dc_pause(false)) return true;
                const int ok = dmc_pink_poop(d, s_pink_poop);
                dc_set(DC_RUN);
                if (!ok && s_pink_poop) tool_msg(IC_POOP " POOP COLOUR", "THIS CARTRIDGE'S POOP PICTURES ARE NOT KNOWN TO TAMANEST (A PATCHED CARTRIDGE?), SO THEY STAY AS THEY ARE.", NULL);
            }
            if (close) return false;
        }
        else if (r == D_BANK) {                    /* (Rurounik's Digimon Bank) */
            if (!dmc_bank_supported(d)) { tool_msg(IC_CDIGI " DIGIMON BANK", "THIS CARTRIDGE HAS ITS OWN DIGIMON, SO IT CANNOT USE THE BANK.", NULL); continue; }
            if (dc_radio_busy() || dc_replaying()) {
                show_error("BANK BUSY", "TRY AGAIN AT IDLE");
                return false;
            }
            if (!dc_pause(false)) return false;
            tone_reset();
            if(dmc_color20(d)){
                char labels[8][32];
                const char *slots[9];
                for(unsigned i=0;i<8;i++){
                    dmc_bank_select20(d,i);
                    DbInfo info=dmc_bank_info(d);
                    unsigned id=info.backup.words[0];
                    const char *name=!info.readable?"UNAVAILABLE":id==DB_EMPTY?"EMPTY":
                        db_tile_name(db_species(DB_20TH,id));
                    snprintf(labels[i],sizeof labels[i],"%u  %.24s",i+1,name);
                    slots[i]=labels[i];
                }
                slots[8]=IC_EXPORT " 20TH EXPORT";
                dc_release_keys();
                int selected=run_list("20TH BACKUP",slots,9,0);
                if(!dmc_bank_select20(d,(unsigned)selected)){
                    bool ok=selected==8 && dc_export(d,true);
                    dc_set(DC_RUN);
                    if(selected==8){
                        if(ok) tool_msg(IC_EXPORT " 20TH BACKUP","PATCHER SAVE IN EXPORTS.",NULL);
                        else show_error("NO 20TH BACKUP","CHECK SAVE AND SD");
                    }
                    return false;
                }
            }
            {   /* the theme's own colour (light tone): built-in themes have it; CUSTOM / shared: the lighter of background and text */
                const uint16_t base = s_theme < THEME_N ? THEMES[s_theme].c[0]
                                    : (db_luma(PAL[0]) > db_luma(PAL[2]) ? PAL[0] : PAL[2]);
                db_theme_apply(s_bank_orig, base);
            }
            if (db_run(d, save)) return true;
            dc_set(DC_RUN);
            return false;
        }
        else if (r == D_GROW) { if (dc_eztools(d)) return false; }   /* (EZTOOLS: EZCARE, EZMISTAKE, EZGROW) */
        else if (r == D_INFO) dc_game_info(d);
        else if (r == D_SHOT) {
            if (dc_sb_possible()) { if (!dc_sb_on) touch_enable(true); dc_sb_on = true; s_shotbar_state = 0; dc_sb_until = 0; return false; }   /* (drawn with the border) */
            s_shot_show = 0; s_shot_at = esp_timer_get_time() + 3000000; return false;
        }
        else if (r == D_GIF) {
            if (dc_sb_possible()) { gif_len_step(); continue; }   /* (the bar's GIF box records; this sets how long) */
            if (s_gif_busy || s_gif_rec) continue;   /* (a clip is still being recorded or saved) */
            if (gif_menu()) return false;            /* back to the game, recording */
        }
        else if (r == D_RESTART) {
            if (!restart_armed) { restart_armed = true; continue; }
            if (!dc_pause(false)) return false;
            dc_minute_reset(); dmc_restart(d); dc_has_frame = false; s_clk_resync = s_clock_sync;   /* (the cartridge's flash is kept) */
            dc_set(DC_RUN); return false;
        } else if (r == D_EXPORT) {
            if (!export_armed) { export_armed = true; continue; }
            export_armed = false;
            const bool paused = dc_pause(false);
            const bool ok = paused && dc_export(d,false);
            if (paused) dc_set(DC_RUN);
            if (ok) tool_msg(IC_EXPORT " EXPORT SAVE", "SAVE COPIED TO SD CARD IN EXPORTS.", NULL);
            else show_error("EXPORT FAILED", "CHECK SD CARD");
        } else {                                   /* SAVE & QUIT, SAVE & POWER OFF */
            if (r == D_OFF && !off_armed) { off_armed = true; continue; }
            if (!dc_pause(false)) return true;          /* (the worker has stopped) */
            save_daily_backup(s_game_file, save);
            if (dmc_save(d, save) == DMC_OK) {
                db_checkpoint(d);
                dc_saved(d, s_game_file);
                if (r == D_OFF) { ESP_LOGI(TAG, "Quick menu SAVE & POWER OFF"); s_power_req = true; }
                return true;
            }
            { report_problem("a Digimon save failed"); show_error("SAVE FAILED", "CHECK SD CARD"); }
            const char *ask[] = { "GO BACK", "EXIT WITHOUT SAVE" };
            if (run_list("SAVE FAILED", ask, 2, 0) == 1) return true;
            dc_set(DC_RUN);
        }
    }
}
static void dc_error(DmcResult r, bool pen)
{
    switch (r) {
        case DMC_NOMEM: show_error(pen ? "PENC LOW MEMORY" : "DMC LOW MEMORY", "RESTART TAMANEST"); break;
        case DMC_BIOS: show_error("CHECK BIOS FOLDER", pen ? "PENC 231024A" : "DMC 221017A"); break;
        case DMC_IMAGE: show_error(pen ? "UNKNOWN PENC ROM" : "UNKNOWN DMC ROM", "CHECK 8 MB FILE"); break;
        case DMC_BAD_SAVE: show_error(pen ? "BAD PENC SAVE" : "BAD DMC SAVE", "FILE KEPT"); break;
        case DMC_CORE: show_error(pen ? "PENC STOPPED" : "DMC STOPPED", "SAVE KEPT"); break;
        default: show_error(pen ? "PENC READ ERROR" : "DMC READ ERROR", "CHECK SD CARD"); break;
    }
}
static void dmc_session(const char *filename)
{
    if (!db_recover()) { show_error("BANK RECOVERY", "CHECK SD CARD"); return; }   /* (Digimon Bank: finish an interrupted move) */
    memset(db_known,0,sizeof db_known);
    static EXT_RAM_BSS_ATTR char path[RF_PATH_MAX]; char save[160];
    rom_path(path, sizeof path, filename);
    save_path(save, sizeof save, filename, ".sav");
    rom_display_name(filename, s_loading_name, sizeof s_loading_name);
    load_pet_prepare(filename);
    loading_begin();
    loading_step(0, 85);
    Dmc *d = NULL;
    const uint32_t fp = rom_info(filename)->fp;
    const bool pen = dmc_is_penc(fp);
    const char *bios = pen ? "/sdcard/bios/internal_rom_231024A.bin"
                           : "/sdcard/bios/internal_rom_221017A.bin";
    skin_shell_prepare(filename,1);
    DmcResult r = dmc_open(&d, path, bios, fp, dc_alloc, heap_caps_free);
    loading_step(85, 100);
    if (r == DMC_OK) r = dmc_resume(d, save);
    loading_finish();
    if (r == DMC_BAD_SAVE) {
        /* (2027-01-02, owner: "BAD DMC SAVE / FILE KEPT" and the game never started - a save of the 20th made while it ran
         * as Ver.1) a save that does not fit this cartridge: explain, and offer a fresh start with the old file kept */
        dmc_close(d); d = NULL;
        tool_msg(pen ? IC_CDIGI " PENDULUM SAVE" : IC_CDIGI " DIGIMON SAVE",
                 "THIS SAVE DOES NOT FIT THIS CARTRIDGE (IT WAS MADE WITH ANOTHER VERSION OF IT). YOU CAN START FRESH: THE OLD SAVE IS KEPT AS A .OLD FILE IN THE SAVES FOLDER.", NULL);
        const char *ask[] = { IC_PLAY " START FRESH", IC_BACK " GO BACK" };
        if (run_list(pen ? IC_CDIGI " PENDULUM SAVE" : IC_CDIGI " DIGIMON SAVE", ask, 2, 1) != 0) { skin_shell_free(); return; }
        char old[176];
        for (int k = 0; k < 100; k++) {
            if (k) snprintf(old, sizeof old, "%s.old%d", save, k); else snprintf(old, sizeof old, "%s.old", save);
            struct stat st_; if (stat(old, &st_) != 0) break;
        }
        if (rename(save, old) != 0) { skin_shell_free(); show_error("SAVE NOT MOVED", "CHECK SD CARD"); return; }
        ESP_LOGW(TAG, "[DMC] %s did not fit this cartridge: kept as %s, starting fresh", save, old);
        g_sd_gen++;
        loading_begin(); loading_step(0, 100);
        r = dmc_open(&d, path, bios, fp, dc_alloc, heap_caps_free);
        if (r == DMC_OK) r = dmc_resume(d, save);
        loading_finish();
    }
    if (r != DMC_OK) { skin_shell_free();dmc_close(d); dc_error(r, pen); return; }
    dc_find_hearts(d, path, filename);
    ESP_LOGI(TAG, "[DMC] %s, %u resident blocks, %u KiB PSRAM free", filename,
             (unsigned)dmc_pages(d), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024));
    dc_release_keys();
    snprintf(s_game_file, sizeof s_game_file, "%s", filename);
    s_low_exit = s_lcd_off_shown = false;
    dc_guest = d; dc_light = dc_picture = false; dc_rows=0;
    dc_has_frame=dc_show_sample=false;
    dc_display_load();
    s_dmc_active = true;
    dc_sent=dc_blit_peak=0;
    s_btn_mask = 0;
    s_time_warp=1;
    s_shot_at=0;s_shot_show=0;
    dc_sb_on=false;s_shotbar_state=0;dc_sb_until=0;
    __atomic_store_n(&dc_stats,0,__ATOMIC_RELEASE);
    s_dc_cm=-1;
    s_shell_rom_col=pen?0x9e57:0x96bd;
    shell_load(filename);
    {   const int pp = TOUR_FORCE ? 2 : s_pink_poop;   /* (the memory tour: RAINBOW in every Digimon game) */
        if (pp && dmc_pink_poop(d, pp)) ESP_LOGI(TAG, "[DMC] %s poop", pp == 2 ? "rainbow" : "pink"); }   /* (2026-12-30: before the worker runs) */
    s_pet_ok=false; pet_frames_seed(filename);   /* (2026-12-22) walking frames for the loading screen */
    s_food.n=0;                                    /* (no food icons here: SHELL showed a dead FOOD ICONS item after a colour game) */
    ESP_LOGI(TAG,"[DMC] %s size=%dx fx=%d intensity=%dx",audio_name(s_audio_mode),dc_zoom,dc_effect,dc_strength);
    tone_reset(); publish_cycles(0); s_game_hz = 96000000;
    s_emu_task_alive = s_emu_running = true;
    __atomic_store_n(&dc_radio_loan,false,__ATOMIC_RELEASE);
    __atomic_store_n(&dc_native_c,0,__ATOMIC_RELEASE);
    __atomic_store_n(&dc_net_offer,0,__ATOMIC_RELEASE);
    dc_minute_reset();
    dc_set(DC_RUN);
    if (!emu_task_create(dc_worker, "dmc_task", 8192)) {
        s_emu_task_alive = s_emu_running = false;
        s_game_hz = 0; s_audio_mode = CL_AUDIO_ORIGINAL;
        skin_shell_free();free(dc_lut);dc_lut=NULL;
        s_dmc_active=false;
        dmc_close(d); dc_guest = NULL; dc_error(DMC_NOMEM, pen); return;
    }

    /* The UI owns the panel in DMC mode. Keep game_present inactive. */
    dc_extra=NULL;
    esp_lv_adapter_set_dummy_draw(s_disp,true);
    MENU_BAND(false);                              /* (2026-12-27: the menu band buffer goes back while the game draws;
                                                    * 2026-12-28 memory tour: first, so its 15 KB can hold the second strip) */
#if !CONFIG_TAMANEST_BOARD_LCD154
    s_strip2_retry=0;
    dc_extra=game_second_strip();
#endif
    pm_hold(s_pm_ui,false);                        /* (2026-12-22) only what is busy runs at full speed, as in game_loop */
    int64_t display_at=esp_timer_get_time();
    bool quit = false, force = true;
    DcHostKeys host={.k=s_menu_key}, hostq={.k=s_quit_key};   /* (2027-01-02: the quick menu key; the QUICK QUIT key when it is another) */
    PlusInput online_touch={0};
    int64_t low = 0, autosave = esp_timer_get_time() + 60000000;
    /* (2027-01-02, owner: Digimon Color games often started with the screen off) loaded from a save that was asleep:
     * a short A wakes it, as the colour Tamagotchis have done since 2026-11-18 (never on a fresh start) */
    int64_t load_wake_at = 0;
    { struct stat st_; if (stat(save, &st_) == 0) load_wake_at = esp_timer_get_time() + 700000; }
    while (!quit && dc_state() != DC_FAULT) {
        keys_poll();
        int64_t now = esp_timer_get_time();
        if (load_wake_at && now >= load_wake_at) {
            load_wake_at = 0;
            if (!dc_light) { dc_wake_until = now + 150000; ESP_LOGI(TAG, "[DMC] loaded asleep: pressing A to wake the screen"); }
        }
        {   /* (2026-12-22, owner: waking took up to three presses) a napping worker could miss a short press
             * completely: tell it at once */
            const uint8_t physical=nest_input(now);
            const bool forward=!host.held && (physical&4) && __atomic_load_n(&dc_native_c,__ATOMIC_ACQUIRE);   /* (Rurounik R104: the 20th's JP1 screen takes a real 2 s C) */
            uint8_t m = (s_quit_key && s_quit_key != s_menu_key ? dc_game_keys(&hostq,dc_game_keys(&host,physical,now),now) : dc_game_keys(&host,physical,now))   /* (Rurounik PIX13: a key that woke the board from a timed nap) */ | (now < dc_wake_until ? 1 : 0);
            if(forward){host.combo=true; m=physical;} // latch through release, even on L/R exit
            if (m != s_btn_mask && s_emu_task_h) { s_btn_mask = m; xTaskNotifyGive(s_emu_task_h); }
            else s_btn_mask = m;
        }
        dc_radio_memory();
        dc_present(&force);
        {   /* (2026-12-26, player: "the first press doesn't wake it, I have to press again") after a timed nap the press
             * waits while the slept minute is replayed, then the toy draws before it lights: a second or more of dark
             * panel. Real toys light at once: after 0.3 s without a picture, the shell, battery and clock go on (the
             * game area black); dark again if the toy has not lit its screen 3.5 s after the press. */
            static int64_t press_t; static uint8_t prev;
            if (s_btn_mask & ~prev) press_t = now;
            prev = s_btn_mask;
            if (s_lcd_off_shown && !dc_wake_lit && press_t && now - press_t > 300000 && now - press_t < 3500000 && !s_vlcd_direct) {
                dc_wake_lit = true;
                low_power(false);
                bool slept_ = panel_wake_begin();
                dc_border();
                if (slept_) panel_wake_end();
                bsp_display_brightness_set(s_brightness);
                ESP_LOGI(TAG, "[DMC] lit the screen for the key press while the toy wakes");
            } else if (dc_wake_lit && s_lcd_off_shown && now - press_t >= 3500000) {
                dc_wake_lit = false;
                bsp_display_brightness_set(0);
                panel_fill_black(0, 0, SCR_W, SCR_H);
                panel_sleep();
                low_power(true);
            }
        }
        if(now-display_at>=10000000){
#if CONFIG_TAMANEST_BOARD_LCD154
            if(dc_sent)ESP_LOGI(TAG,"[DMC] updates=%u max_draw=%u us dma=2 avg_draw=%u us lcd154",
                               dc_sent,dc_blit_peak,dc_draw_sum/dc_sent);
#else
            if(dc_sent)ESP_LOGI(TAG,"[DMC] updates=%u max_draw=%u us dma=%d avg_draw=%u us amoled216",
                               dc_sent,dc_blit_peak,dc_extra?2:1,dc_draw_sum/dc_sent);
#endif
            dc_sent=dc_blit_peak=0;display_at=now;
        }
        bool changed=battery_update();
        if(!force && !s_lcd_off_shown)dc_overlay(now,changed);
        dc_sb_update(now);
        /* RECORD GIF (2026-12-28: Digimon too): frames from the picture as sent (rate-limited inside), countdown,
         * saving; the clock and the bar show its state */
        if (s_gif_rec && !s_lcd_off_shown) gif_capture();
        gif_loop_step(now);
        if (s_clock_redraw) { s_clock_redraw = false; if (!s_lcd_off_shown && dc_zoom < 5) game_clock_draw(); }
        if (s_shotbar_redraw) { s_shotbar_redraw = false; if (!s_lcd_off_shown) dc_sb_draw(); }   /* (also the ONLINE button coming and going) */
        bool offer=__atomic_load_n(&dc_net_offer,__ATOMIC_ACQUIRE) &&
            !s_lcd_off_shown && !dc_sb_on && !s_low_exit && !s_power_req;
        s_ob_local=true;  /* (LOCAL beside it: a board-to-board battle) */
        ob_show(offer);   /* (TamaNest 2027-01-01) the ONLINE button */
        bool tap=net_touch(&online_touch,offer,now,dc_sb_on) && !host.held;
        bool shortcut=dc_net_hold(&online_touch.a,offer && !host.held,s_keys,now);
        if((tap || shortcut) && dc_net_open(d)){
            online_touch.a=0;
            force=true;
            host=(DcHostKeys){.k=s_menu_key}; hostq=(DcHostKeys){.k=s_quit_key};
            display_at=esp_timer_get_time();
            continue;
        }
        if (s_bat_pct > 8 || s_bat_chg) s_low_ack = false;
        if (s_bat_pct >= 0 && s_bat_pct <= LOW_BAT_PCT && !s_bat_chg && !s_low_ack) {
            if (!low) low = now;
            if (now - low >= 15000000) s_low_exit = true;
        } else low = 0;
        bool menu = host.held && !host.combo && now - host.start >= MENU_HOLD_MS*1000LL;
        const bool qheld = s_quit_key && s_quit_key != s_menu_key && hostq.held && !hostq.combo && hostq.second && now - hostq.start >= MENU_HOLD_MS*1000LL;
        bool at_quit = false;
#if (TL_AUTOTEST == 6 || TL_AUTOTEST == 10) && !defined(TL_TOUR_GROW)
        { static int64_t t0; static bool smp; if (!t0) { t0 = now; smp = false; }
          if (!smp && now - t0 > 5000000) { smp = true; mem_watch_sample(); }   /* (MEMORY TOUR: the quick menu look) */
          if (now - t0 > 15000000) { t0 = 0; at_quit = true; } }   /* (switching test: leave after 15 s, like C tap + hold) */
#endif
#if TL_AUTOTEST == 10 && defined(TL_TOUR_GROW)
        {   /* (2026-12-30, developer: EZGROW on the board) at 5 s the evolution timer goes to one minute as the quick menu's
             * GROW NOW does; the timer is logged every 15 s for 2.5 minutes (the tour puts the save back afterwards) */
            static int64_t t0, tl; static bool grown;
            if (!t0) { t0 = tl = now; grown = false; }
            if (!grown && now - t0 > 5000000) {
                grown = true;
                if (dc_pause(false)) {
                    const int32_t left = dmc_grow_minutes(d);
                    const bool ok = left > 1 && dmc_grow_now(d);
                    dc_set(DC_RUN);
                    ESP_LOGW(TAG, "GROWTEST %s: %ld minutes left -> %s", filename, (long)left, ok ? "GROW NOW" : left <= 1 ? "nothing to do" : "nothing changed");
                } else ESP_LOGW(TAG, "GROWTEST %s: could not pause the game", filename);
            }
            if (grown && now - tl >= 15000000) {
                tl = now;
                if (dc_pause(false)) { const int32_t left = dmc_grow_minutes(d); dc_set(DC_RUN); ESP_LOGW(TAG, "GROWTEST %s: %lld s, timer %ld", filename, (long long)((now - t0) / 1000000), (long)left); }
            }
            if (now - t0 > 150000000) { t0 = 0; at_quit = true; }
        }
#endif
        const bool quit_hold = (menu && host.second && s_quit_key == s_menu_key) || qheld || at_quit;   /* (owner 2026-12-22) C tap, then C held = save and quit, as the other games */
        if (menu && !quit_hold) {                  /* (owner 2026-12-22) the quick menu does not pause the game, as the other games */
            s_btn_mask = 0;
            s_vlcd_direct = true;
            pm_hold(s_pm_ui,true);
            if (s_lcd_off_shown) { low_power(false); panel_wake_now(); bsp_display_brightness_set(s_brightness); }
            s_lcd_off_shown = false;
            s_ui_poke = esp_timer_get_time();
            quit = dc_menu(d, save);
            dc_release_keys();
            pm_hold(s_pm_ui,false);
            s_vlcd_direct = false;
            display_at = esp_timer_get_time();
            dc_sent = dc_blit_peak = 0;
            force = true; host=(DcHostKeys){.k=s_menu_key}; hostq=(DcHostKeys){.k=s_quit_key};
            if (quit) { if (dc_state() != DC_FAULT) dc_set(DC_END); break; }
            xSemaphoreTake(s_ready_mtx, portMAX_DELAY);
            const bool dark = !dc_light;
            if (dc_has_frame) { dc_picture = true; dc_rows = 0xffu; }
            xSemaphoreGive(s_ready_mtx);
            /* (owner 2026-12-22) the toy switched its screen off while the menu was open: wake it, as the other games
             * (a press on a dark Digimon Color only lights it) */
            if (dark) { dc_wake_until = esp_timer_get_time() + 150000; ESP_LOGI(TAG, "[DMC] quick menu closed on a dark screen: waking the toy"); }
            continue;
        }
        /* (Rurounik PIX13) periodic saves wait for a timed nap's replay to finish (dc_save_ready / dc_replaying) */
        if (s_low_exit || quit_hold || (dc_save_ready(now,autosave) && !dc_radio_busy() && (!dc_replaying() || !s_lcd_off_shown))) {
            if (!dc_pause(!quit_hold && !s_low_exit)) break;
            if (quit_hold || s_low_exit) {
                s_btn_mask = 0;
                s_emu_running = false;
                s_vlcd_direct=true;
                tone_reset();
                pm_hold(s_pm_ui,true);                 /* (menus at full speed) */
                if (s_lcd_off_shown) { low_power(false); panel_wake_now(); bsp_display_brightness_set(s_brightness); }
                s_lcd_off_shown = false;
                s_ui_poke = esp_timer_get_time();
                if (quit_hold) ESP_LOGI(TAG, "[DMC] C tap + hold: save and quit");
                save_daily_backup(filename, save);
                if (dmc_save(d, save) != DMC_OK) { report_problem("a Digimon save failed"); show_error("SAVE FAILED", "CHECK SD CARD"); }
                else { db_checkpoint(d); dc_saved(d,filename); }
                quit = true;
                pm_hold(s_pm_ui,false);
                s_vlcd_direct=false;
                display_at=esp_timer_get_time();
                dc_sent=dc_blit_peak=0;
                force = true; host=(DcHostKeys){.k=s_menu_key}; hostq=(DcHostKeys){.k=s_quit_key};
                if (!quit) {
                    // Publish a complete redraw while the worker is paused.
                    // A static clock or menu may not write again for seconds.
                    if(dc_has_frame && dc_light){dc_picture=true;dc_rows=0xffu;}
                    tone_reset(); s_emu_running = true;
                }
            } else {
                save_daily_backup(filename, save);     /* (2026-12-22) first save of the day: the old one becomes a backup */
                if (dmc_save(d, save) != DMC_OK) ESP_LOGW(TAG, "[DMC] autosave failed, retry in 60 s");
                else { db_checkpoint(d); pet_write(filename); }   /* (the pet's picture + walking frames, as the other games) */
            }
            dc_wait_until=0;
            /* (every 60 s; hourly while the toy's screen is off, as the other games) */
            autosave = esp_timer_get_time() + (s_pet_asleep && s_time_warp == 1 ? SAVE_ASLEEP_S * 1000000LL : 60000000LL);
            dc_set(quit ? DC_END : DC_RUN);
        }
        /* (Rurounik PIX13) on battery with the toy dark and silent: light sleep until just before its next minute */
        if(!quit && dc_minute_sleep(false,low || host.held || host.pulse>now || dc_wake_lit,now))continue;
        {   /* (2026-12-22) asleep: look at the keys once a second, a key interrupt wakes us at once (as game_loop) */
            static int64_t last_key_t;
            if (s_keys) last_key_t = now;
            const bool slow = s_pet_asleep && !s_keys && now - last_key_t > 1000000;
            key_irq(slow);
            if (slow) { if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000))) last_key_t = esp_timer_get_time(); }
            else if (!s_lcd_off_shown) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5));
            else vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
    key_irq(false);
    net_touch(&online_touch,false,0,dc_sb_on);
    s_ob_on=false;s_ob_pressed=false;s_ob_local=false;s_lb_pressed=false;s_lb_until=0;   /* (the ONLINE button goes with the session) */
    if (dc_sb_on) { dc_sb_on = false; s_shotbar_state = 0; touch_enable(false); }
    shotbar_free();
    gif_game_end();                                /* (2026-12-28: a clip still recording is saved) */
    pm_hold(s_pm_ui,true);
    while (dc_state() != DC_DONE && dc_state() != DC_FAULT) vTaskDelay(1);
    s_emu_running = false;
    s_game_hz = 0; s_audio_mode = CL_AUDIO_ORIGINAL;
    s_btn_mask = 0; tone_reset();
    s_dmc_active=false;
    pic_game_end();                                /* (2026-12-28: the SETTINGS > PICTURE look again) */
    mem_watch_end();
    dc_has_frame=dc_show_sample=false;
    esp_lv_adapter_set_dummy_draw(s_disp,false);
    free(dc_extra); dc_extra=NULL;
    free(dc_lut);dc_lut=NULL;
    skin_shell_free();
    s_shot_at=0;s_shot_show=0;
    s_time_warp=1;s_clk_resync=false;
    if (s_lcd_off_shown) { low_power(false); panel_wake_now(); bsp_display_brightness_set(s_brightness); }
    s_lcd_off_shown = false;
    if (dc_state() == DC_FAULT) {
        ESP_LOGE(TAG, "[DMC] execution stopped at PC %06lx", (unsigned long)dmc_pc(d));
        dc_error(DMC_CORE, pen);
    }
    dmc_close(d); dc_guest = NULL;
    dc_net_return();
    s_ui_poke = esp_timer_get_time();
    if (s_low_exit) low_battery_screen();
}
