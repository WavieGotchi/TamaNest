/* M!X peripherals used by the six launch profiles. Included by tc_periph.c.
 * T8 register semantics: Epson S1C33L26 Technical Manual, T8 chapter
 * https://global.epson.com/products_and_drivers/semicon/pdf/id002163.pdf
 * Shared vectors and port assignments from the M!X firmware. */
static void itc_consider(Emu *e, uint32_t vec, uint8_t lvl);

bool tc_mix_boost;
bool tc_mix_reply_pending;
void (*tc_mix_tx)(uint8_t);
int (*tc_mix_rx)(uint8_t *);
bool tc_mix_ir_enabled(const Emu *e)
{
    return tc_is_mix(e) && (IOB(0x301170)&1) && (IOB(0x30117a)&2) && (IOB(0x300e14)&1);
}
static void mix_irqs(Emu *e)
{
    if (IOB(0x30034A) & IOB(0x300348) & 7) itc_consider(e, 16, IOB(0x300210) & 7);
    if (IOB(0x30116C) & IOB(0x30116A) & 2) itc_consider(e, 26, IOB(0x30021A) & 7);
    if (IOB(0x30117C) & IOB(0x30117A) & 2) itc_consider(e,27,IOB(0x30021B)&7);
    if (tc_mix_ir_enabled(e) && (IOB(0x300e10)&(IOB(0x300e14)>>4)&3))
        itc_consider(e,34,IOB(0x300222)&7);
    for (unsigned i = 0; i < 6; i++) {
        unsigned a = 0x301100 + 16*i;
        if (IOB(a+8) & IOB(a+9) & 1)
            itc_consider(e, 30 + (i&1), IOB(0x30021E + (i&1)) & 7);
    }
    if ((IOB(0x301304) & 2) && !e->mix_timer.adc) itc_consider(e, 32, IOB(0x300220) & 7);
    if (IOB(0x301900) & IOB(0x301904) & 1) itc_consider(e, 33, IOB(0x300221) & 7);
}

static uint8_t mix_read(Emu *e, uint32_t a)
{
    if (a==0x300e12) { IOB(0x300e10)&=~2u; itc_scan(e); }
    if (a == 0x300306) return IOB(a) | 8; /* P33 high for normal retail timing */
    if (a == 0x300302) return (IOB(a) & ~0x1Cu) | ((~e->btn_mask & 7) << 2);
    if (a == 0x301300) return (uint8_t)g_tc_bat_adc;
    if (a == 0x301301) return (uint8_t)(g_tc_bat_adc >> 8);
    /* Map the packed RTC registers to the calendar used by clock sync. */
    if (a - 0x300A00u <= 10) return IOB(0x301900 + 4*(a-0x300A00));
    return IOB(a);
}

static void mix_write(Emu *e, uint32_t a, uint8_t v)
{
    if (a - 0x300A00u <= 10) {
        a = 0x301900 + 4*(a - 0x300A00);
        if (a >= 0x301910) g_tc_rtc_wr++;
    }
    if (a==0x300e10) { IOB(a)=(IOB(a)&3)|(v&0xfc); return; }
    if (a==0x300e11) {
        if (tc_mix_ir_enabled(e) && tc_mix_tx) tc_mix_tx(v);
        IOB(0x300e10)&=~1u;
        e->mix_timer.tx_left=2600;
    }
    if (a==0x301170) {
        if (!(v&1) || (v&2)) {
            e->mix_timer.ir_timer=0; e->mix_timer.tx_left=0;
            IOB(0x300e10)=1;
        }
        v&=~2u;
    }
    /* (TamaNest 2026-12-25) 0x301194 is not here any more: it is the volume timer's control register (+4, output mode
     * bits 4-5), not a flag register - clearing on write made the game re-program the timer on every pass of its loop
     * (Sanrio's Gudetama game ran at a tenth of its speed) */
    if (a == 0x30117C || a == 0x30034A || a == 0x30116C || a == 0x301900 ||
        (a - 0x301100u < 0x60 && (a & 15) == 8)) {
        IOB(a) &= (uint8_t)~v;
        itc_scan(e);
        return;
    }
    if (a - 0x301100u < 0x60 && (a & 15) == 6 && (v & 2)) {
        e->mix_timer.t8[(a-0x301100)/16] = 0;
        v &= (uint8_t)~2;
    }
    if (a == 0x301160 && (v & 2)) e->mix_timer.sound = 0;
    if (a == 0x301190) v &= (uint8_t)~2; /* synchronous reload */
    /* The game HALTs after starting a battery conversion. Never deliver
     * the completion interrupt inside that start instruction. */
    if (a == 0x301304) {
        if (v & 2) g_tc_bat_reads++;
        e->mix_timer.adc = (v & 2) ? 2048u : 0u;
    }
    IOB(a) = v;
    if (a == 0x301304 || a == 0x300348 || a == 0x301904) itc_scan(e);
}

/* T8 ch.0..5 share two vectors. T16 ch.0 advances the melody sequencer.
 * Use the same periods for idle skipping and execution. */
static inline uint32_t mix_period(Emu *e, unsigned i)
{
    if (i == 7) {
        if (!(IOB(0x301170)&1)) return 0;
        uint32_t period=(1u+IOB(0x301178)+((unsigned)IOB(0x301179)<<8))<<(IOB(0x301171)&15);
        /* Only the established UART's 1-ms reply timer. Keep TX, RX,
         * button edges, sound sequencing and RTC on their own clocks. */
        if (tc_mix_reply_pending && period==30016u && tc_mix_ir_enabled(e)) return period*16u;
        return period;
    }
    if (i == 6) {
        if (!(IOB(0x301160) & 1)) return 0;
        unsigned reload = IOB(0x301168) | ((unsigned)IOB(0x301169) << 8);
        return (reload + 1u) << (IOB(0x301161) & 15);
    }
    unsigned a = 0x301100 + 16*i;
    if (!(IOB(a+6) & 1)) return 0;
    return (1u + IOB(a+2)) << (IOB(a) & 15);
}
static void mix_tick(Emu *e, uint32_t cycles)
{
    if (tc_mix_ir_enabled(e)) {
        if (cycles>=e->mix_timer.tx_left) {
            e->mix_timer.tx_left=0;
            IOB(0x300e10)|=1;
        } else e->mix_timer.tx_left-=cycles;
        if ((IOB(0x300e14)&0x20) && !(IOB(0x300e10)&2) && tc_mix_rx && tc_mix_rx(&IOB(0x300e12))) {
            tc_mix_reply_pending=false;
            IOB(0x300e10)|=2;
        }
    }
    if (e->mix_timer.adc)
        e->mix_timer.adc = cycles >= e->mix_timer.adc ? 0 : e->mix_timer.adc - cycles;
    for (unsigned i = 0; i <= 7; i++) {
        uint32_t period = mix_period(e, i);
        if (!period) continue;
        uint32_t *acc = i == 7 ? &e->mix_timer.ir_timer : i == 6 ? &e->mix_timer.sound : &e->mix_timer.t8[i];
        uint32_t n = *acc + cycles;
        if (n >= period) {
            if (i == 7) IOB(0x30117C)|=2;
            else if (i == 6) IOB(0x30116C) |= 2;
            else IOB(0x301108 + i*16) |= 1;
            n %= period;
        }
        *acc = n;
    }
    itc_scan(e);
}
static uint32_t mix_next(Emu *e)
{
    uint32_t best = e->mix_timer.adc ? e->mix_timer.adc : UINT32_MAX;
    for (unsigned i = 0; i <= 7; i++) {
        if (i == 7 ? !(IOB(0x30117A)&2) : i == 6 ? !(IOB(0x30116A) & 2) : !(IOB(0x301109 + 16*i) & 1)) continue;
        uint32_t period = mix_period(e, i);
        if (!period) continue;
        uint32_t acc = i == 7 ? e->mix_timer.ir_timer : i == 6 ? e->mix_timer.sound : e->mix_timer.t8[i];
        uint32_t delay = period > acc ? period - acc : 1;
        if (delay < best) best = delay;
    }
    if (tc_mix_ir_enabled(e) && best>2600) best=2600;
    return best;
}

static uint32_t mix_tone(Emu *e)
{
    if (!(IOB(0x301180) & 1)) return 0;
    uint32_t a = IOB(0x301186) | (IOB(0x301187) << 8);
    uint32_t b = IOB(0x301188) | (IOB(0x301189) << 8);
    /* Compare A sets the duty edge, B is the reload. A >= B never
     * toggles the pin. In particular 2000/1000 is a rest, not 937 Hz. */
    if (!a || a>=b) return 0;
    uint32_t hz = (mclk(e) >> (IOB(0x301181) & 15)) / (1 + b);
    return hz >= 20 && hz <= 12000 ? hz : 0;
}
