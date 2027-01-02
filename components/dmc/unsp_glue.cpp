// unSP execution harness: the parts of MAME's unsp.cpp that are not ISA
// decoding (flags, stack, FR/DS registers, interrupt entry) plus the run loop.
// Semantics copied 1:1 from ref/unsp/unsp.cpp (MAME 0.289).
#include "unsp.h"
#include <cstring>
// Port to R45 AMOLED, 2026-12-21. No generated guest blocks.
#include <utility>
#define UNSP_HOT
#define SPIN_PROBE(x) ((void)0)
void unsp_device::unimplemented_opcode(uint16_t op)
{
	fault=true; std::printf("unsp: unimplemented %04X at %06X\n", op, UNSP_LPC);
}

void unsp_device::unimplemented_opcode(uint16_t op, uint16_t x)
{
	fault=true; std::printf("unsp: unimplemented %04X %04X at %06X\n", op, x, UNSP_LPC);
}

void unsp_device::unimplemented_opcode(uint16_t op, uint16_t x, uint16_t y)
{
	fault=true; std::printf("unsp: unimplemented %04X %04X %04X at %06X\n", op, x, y, UNSP_LPC);
}

void unsp_device::update_nzsc(uint32_t value, uint16_t r0, uint16_t r1)
{
	m_core->m_r[REG_SR] &= ~(UNSP_N | UNSP_Z | UNSP_S | UNSP_C);
	if (BIT(value, 16) != BIT((r0 ^ r1), 15))
		m_core->m_r[REG_SR] |= UNSP_S;
	if (BIT(value, 15))
		m_core->m_r[REG_SR] |= UNSP_N;
	if ((uint16_t)value == 0)
		m_core->m_r[REG_SR] |= UNSP_Z;
	if (BIT(value, 16))
		m_core->m_r[REG_SR] |= UNSP_C;
}

void unsp_device::update_nz(uint32_t value)
{
	m_core->m_r[REG_SR] &= ~(UNSP_N | UNSP_Z);
	if (value & 0x8000)
		m_core->m_r[REG_SR] |= UNSP_N;
	if ((uint16_t)value == 0)
		m_core->m_r[REG_SR] |= UNSP_Z;
}

void unsp_device::push(uint32_t value, uint32_t *reg)
{
	write16(*reg, (uint16_t)value);
	*reg = (uint16_t)(*reg - 1);
}

uint16_t unsp_device::pop(uint32_t *reg)
{
	*reg = (uint16_t)(*reg + 1);
	return (uint16_t)read16(*reg);
}

void unsp_device::trigger_fiq()
{
	if (!m_core->m_enable_fiq || m_core->m_fiq)
		return;

	m_core->m_fiq = 1;

	push(m_core->m_r[REG_PC], &m_core->m_r[REG_SP]);
	push(m_core->m_r[REG_SR], &m_core->m_r[REG_SP]);
	m_core->m_r[REG_PC] = read16(m_vectorbase + 0x06);
	m_core->m_r[REG_SR] = 0;
}



void unsp_device::trigger_irq(int line)
{
	if ((m_core->m_ine == 0 && m_core->m_irq == 1) || m_core->m_pri <= line || !m_core->m_enable_irq)
	{
		
		return;
	}

	m_core->m_irq = 1;

	push(m_core->m_r[REG_PC], &m_core->m_r[REG_SP]);
	push(m_core->m_r[REG_SR], &m_core->m_r[REG_SP]);
	if (m_core->m_ine)
	{
		push(get_fr(), &m_core->m_r[REG_SP]);
	}

	if (m_core->m_ine)
		m_core->m_pri = line;

	m_core->m_r[REG_PC] = read16(m_vectorbase + 0x08 + line);
	m_core->m_r[REG_SR] = 0;
}

void unsp_device::check_irqs()
{
	if (!m_core->m_sirq)
		return;

	int highest_irq = -1;
	for (int i = 0; i <= 8; i++)
	{
		if (BIT(m_core->m_sirq, i))
		{
			highest_irq = i;
			break;
		}
	}
	if (highest_irq < 0)
		return;

	if (highest_irq == UNSP_FIQ_LINE)
		trigger_fiq();
	else
		trigger_irq(highest_irq - 1);
}

void unsp_device::execute_set_input(int inputnum, int state)
{
	set_state_unsynced(inputnum, state);
}

void unsp_device::set_state_unsynced(int inputnum, int state)
{
	m_core->m_sirq &= ~(1 << inputnum);

	if (!state)
		return;

	switch (inputnum)
	{
		case UNSP_IRQ0_LINE:
		case UNSP_IRQ1_LINE:
		case UNSP_IRQ2_LINE:
		case UNSP_IRQ3_LINE:
		case UNSP_IRQ4_LINE:
		case UNSP_IRQ5_LINE:
		case UNSP_IRQ6_LINE:
		case UNSP_IRQ7_LINE:
		case UNSP_FIQ_LINE:
			m_core->m_sirq |= (1 << inputnum);
			break;
		case UNSP_BRK_LINE:
			break;
	}
}

uint16_t unsp_device::get_ds()
{
	return (m_core->m_r[REG_SR] >> 10) & 0x3f;
}

void unsp_device::set_ds(uint16_t ds)
{
	m_core->m_r[REG_SR] &= 0x03ff;
	m_core->m_r[REG_SR] |= (ds & 0x3f) << 10;
}

void unsp_device::set_fr(uint16_t fr)
{
	m_core->m_aq = BIT(fr, 14);
	const uint32_t old_bank = m_core->m_bnk;
	m_core->m_bnk = BIT(fr, 13);
	if (m_core->m_bnk != old_bank)
	{
		std::swap<uint32_t>(m_core->m_r[REG_R1], m_core->m_secbank[REG_SR1]);
		std::swap<uint32_t>(m_core->m_r[REG_R2], m_core->m_secbank[REG_SR2]);
		std::swap<uint32_t>(m_core->m_r[REG_R3], m_core->m_secbank[REG_SR3]);
		std::swap<uint32_t>(m_core->m_r[REG_R4], m_core->m_secbank[REG_SR4]);
	}
	m_core->m_fra = BIT(fr, 12);
	m_core->m_fir_move = BIT(fr, 11);
	m_core->m_sb = (fr >> 7) & 0xf;
	m_core->m_enable_fiq = BIT(fr, 6);
	m_core->m_enable_irq = BIT(fr, 5);
	m_core->m_ine = BIT(fr, 4);
	m_core->m_pri = fr & 0xf;
}

uint16_t unsp_device::get_fr()
{
	uint16_t fr = m_core->m_aq << 14;
	fr |= m_core->m_bnk << 13;
	fr |= m_core->m_fra << 12;
	fr |= m_core->m_fir_move << 11;
	fr |= m_core->m_sb << 7;
	fr |= m_core->m_enable_fiq << 6;
	fr |= m_core->m_enable_irq << 5;
	fr |= m_core->m_ine << 4;
	fr |= m_core->m_pri;
	return fr;
}

void unsp_device::execute_one(const uint16_t op)
{
	const uint16_t op0 = (op >> 12) & 15;
	const uint16_t opa = (op >> 9) & 7;
	const uint16_t op1 = (op >> 6) & 7;

	if (op0 == 0xf)
		return execute_fxxx_group(op);

	if (opa == 0x7 && op1 < 2)         // op0 == 0xf already returned above
		return execute_jumps(op);

	if (op0 == 0xe)
		return execute_exxx_group(op);

	execute_remaining(op);
}

UNSP_HOT bool unsp_device::spin_collapse(const uint32_t lpc)
{
	// Probe counters.  The collapse had never fired on the handset (colltot stayed
	// 0 while pc sat on 0x5251), and the three ways it can decline are
	// indistinguishable from the outside.  g_spin_calls counts entries,
	// g_spin_seen counts entries whose PC matched a loop, and the two reject
	// counters name the test that turned it down.
	SPIN_PROBE(g_spin_calls++);
	// The game spends most of its time in three countdown loops whose only
	// observable effect is that time passes:
	//
	//   0x5F35  r1 -= 01 / cmp r1, 00 / jne 5f35                8 cycles per pass
	//   0x5251  r4 = [bp+0] / cmp r4, 3e7 / ja 525a / nop /
	//           r4 = [bp+0] / r4 += 01 / [bp+0] = r4 / jmp 5251  33 cycles per pass
	//   0x5376  same shape, exit 537f                           33 cycles per pass
	//
	// We retire as many passes as the current slice allows, charge the exact
	// cycle count and leave at least one pass to the interpreter, so flags and
	// the exit path stay byte-for-byte what the slow path produces.  The slice
	// itself ends on the next timer event, so interrupt latency is unchanged.
	internal_unsp_state *const core = m_core;
	int per_pass;
	int64_t passes;
	uint32_t *counter = nullptr;

	if (lpc == 0x005F35)
	{
		SPIN_PROBE(g_spin_seen++);
		per_pass = 8;
		passes = core->m_r[1];                     // r1 counts down to zero
		counter = &core->m_r[1];
	}
	else if (lpc == 0x005251 || lpc == 0x005376)
	{
		SPIN_PROBE(g_spin_seen++);
		per_pass = 33;
		const uint32_t addr = (uint16_t)(core->m_r[REG_BP] + 0);
		const uint16_t value = read16(addr);        // [bp+0]
		SPIN_PROBE((g_spin_val = value, g_spin_bp = addr, g_spin_ic = core->m_icount));
		if (value > 0x03e7)
		{
			SPIN_PROBE(g_spin_big++);
			return false;                       // loop already finished
		}
		passes = 0x03e7 - value;                    // last pass stays interpreted
		counter = nullptr;
		if (passes > 0 && core->m_icount >= per_pass)
		{
			int64_t k = core->m_icount / per_pass;
			if (k > passes) k = passes;
			if (k > 0)
			{
				write16(addr, (uint16_t)(value + k));
				core->m_icount -= (int)(k * per_pass);
				SPIN_PROBE(g_spin_ok++);
				return true;
			}
		}
		SPIN_PROBE(g_spin_short++);
		return false;
	}
	else
	{
		return false;
	}

	if (passes <= 1 || core->m_icount < per_pass)
		return false;

	int64_t k = core->m_icount / per_pass;
	if (k > passes - 1) k = passes - 1;              // keep one pass for the interpreter
	if (k <= 0)
		return false;

	*counter = (uint16_t)(*counter - k);
	core->m_icount -= (int)(k * per_pass);
	return true;
}
inline void unsp_device::set_pc_lpc(uint32_t address)
{
	m_core->m_r[REG_SR] = (uint16_t)((m_core->m_r[REG_SR] & 0xffc0) | ((address >> 16) & 0x3f));
	m_core->m_r[REG_PC] = (uint16_t)address;
}
// ---------------------------------------------------------------------------
// Blit with a transparent colour key (0x207CA3..0x207CC4)
//
// The game draws every sprite through this word loop: read a 16 bit pixel from
// a source pointer, skip it when it equals 0x07E0 (pure green in RGB565, the
// key colour), otherwise store it at `index + bias + 0x07BA`.  Sixteen unSP
// instructions per pixel, 9216 pixels per 96x96 sprite: ~150k instructions per
// blit, which is the single biggest cost on a moving screen.
//
// The loop only touches registers and three stack slots, so the whole pass is
// reproduced here in C.  Frame layout (all bp relative, see the disassembly):
//   [bp+2]  end index      [bp+4]  destination bias   [bp+6]  current index
//   [bp+7]  source low     [bp+8]  source high (ds)   [bp+9]  scratch
// Entry expects the loop head (0x207CA3); on success we continue at 0x207CC5.
// ---------------------------------------------------------------------------
#define AOT_HLE_BLIT_ENTRY 0x207CA3u
#define AOT_HLE_BLIT_EXIT  0x207CC5u
#define AOT_HLE_BLIT_KEY   0x07E0u
#define AOT_HLE_BLIT_BIAS  0x07BAu
// Per-pixel charge measured from the interpreter's own accounting.  Every pixel
// this hook paints costs that many virtual cycles whether or not the C loop
// above spent a fraction of them, so a wide repaint is charged by area alone and
// that charge - not the SPI transfer - is what makes a full-screen move crawl.
//
// Left overridable from the build so the coefficient can be calibrated against
// the real handset without a second code path: -DC3_BLIT_CYC=58.
#ifndef C3_BLIT_CYC
#define C3_BLIT_CYC 139
#endif
#define AOT_HLE_BLIT_CYCLES_PER_PIXEL ((uint32_t)C3_BLIT_CYC)

// Runtime override: the console command "B <n>" trims the coefficient while the
// handset is running, so one image can be compared against two coefficients
// without a reflash.  Clamped where it is written, never below 8 or the pixel
// loop stops making progress against the slice budget.
uint32_t g_blit_cyc_per_px = AOT_HLE_BLIT_CYCLES_PER_PIXEL;

// Diagnostics: pixels painted by the hook.  g_blit_px_win is the running window
// the application clears once per log period; the total survives until reset.
// Together they turn "the moving screen is slow" into a number that can be
// multiplied by the coefficient and compared against the frame budget.
uint32_t g_blit_px_win = 0;
uint32_t g_blit_px_total = 0;

bool unsp_device::hle_blit_key()
{
	internal_unsp_state *const core = m_core;
	const uint32_t bp = (uint32_t)core->m_r[REG_BP];

	const uint16_t end = read16((uint16_t)(bp + 2));
	uint16_t i = read16((uint16_t)(bp + 6));
	if ((uint16_t)(i - end) < 0x8000u)
		return false;                       // first compare already exits

	const uint16_t bias = read16((uint16_t)(bp + 4));
	uint32_t src = ((uint32_t)read16((uint16_t)(bp + 8)) << 16) |
	               read16((uint16_t)(bp + 7));

	// Budget: never charge more than the current slice still has left.  A
	// 96x96 sprite is 9216 pixels * 139 cycles = 1.28M cycles, i.e. 27 slices,
	// so finishing the whole loop in one gulp would blow straight through the
	// slice boundary: `consumed` would jump to millions, soc.tick() would stall
	// for tens of milliseconds and a whole frame would be swallowed.  Stopping
	// on budget keeps the per-slice cost bounded; the next slices resume the
	// same loop exactly where this one left off, which is what the interpreter
	// does one instruction at a time.
	const int32_t budget = core->m_icount > 0 ? core->m_icount : 0;
	// Snapshot the per-pixel charge once.  It is a mutable global (console "B"
	// trims it live), and reading it per pixel put a load + multiply in the
	// innermost loop of every sprite (R7 audit R7-06).  Within one hook entry it
	// cannot change, so a local is bit-for-bit equivalent.
	const uint32_t cyc_per_px = g_blit_cyc_per_px;
	if (budget < (int32_t)cyc_per_px)
		return false;                   // no room for even one pixel: interpret
	// Sprite source window.  The clip check above already decided there is work
	// to do; the source itself is read one 16 bit word per pixel out of the flash
	// window, and going through read16() costs an indirect bus call, four address
	// range compares and the SparseRom page lookup for *every* pixel.  A 2 KiB
	// page window covers 2048 consecutive sprite words, which is more than any
	// 96 pixel row, so the whole sprite is read through one host pointer with a
	// single range test per pixel.  fetch_window() returns null for pages that
	// are absent or overlaid, and the loop then falls back to read16().
	uint32_t win_base = 0xffffffffu;
	uint32_t win_mask = 0u;
	const uint16_t *win = nullptr;

	uint32_t cycles = 0;
	uint32_t pixels = 0;
	while ((uint16_t)(i - end) >= 0x8000u && (int32_t)cycles < budget)
	{
		uint16_t val;
		if (win != nullptr && (src - win_base) <= win_mask)
			val = win[src & win_mask];
		else
		{
			win = m_bus->fetch_window(src, &win_base, &win_mask);
			val = (win != nullptr) ? win[src & win_mask] : read16(src);
		}
		if (val != AOT_HLE_BLIT_KEY)
		{
			const uint32_t dst = (uint32_t)i + (uint32_t)bias + AOT_HLE_BLIT_BIAS;
			// The destination is the guest's 96 pixel row buffer, i.e. always
			// plain RAM.  Going through write16() costs a virtual call per
			// pixel (measured: the draw region runs at 260 host cycles per
			// guest instruction); the flat window is a direct array store.
			if (dst <= m_ram_limit)
				m_ram[dst] = val;
			else
				write16(dst, val);
		}
		src = (src + 1u) & 0xFFFFFFu;
		i++;
		cycles += cyc_per_px;
		if (++pixels > 0x10000u)
			return false;
	}

	g_blit_px_win += pixels;
	g_blit_px_total += pixels;
	write16((uint16_t)(bp + 6), i);
	write16((uint16_t)(bp + 7), (uint16_t)src);
	write16((uint16_t)(bp + 8), (uint16_t)(src >> 16));
	core->m_icount -= (int32_t)cycles;
	// Out of budget with pixels left: resume the loop head next slice.
	const bool finished = (uint16_t)(i - end) < 0x8000u;
	set_pc_lpc(blit_pc + (finished ? 0x22u : 0u));
	return true;
}

// ---------------------------------------------------------------------------
// LCD pixel push (0x005B41, hooked at the loop head 0x005B4A)
//
// Every LCD update goes through this routine: one 16 bit word per pass, high
// byte then low byte into SPI2 TXDATA (0x3092), i.e. big endian RGB565.  The
// loop body is fourteen guest instructions per pixel, 128 of them per row and
// 16384 for a full screen - a busy frame spends 34% of all its guest
// instructions here, more than in any other single block.
//
// The hook sits on the loop head instead of on the function entry, for three
// reasons:
//   * 0x5B41..0x5B45 is the prologue: it reads the two stack arguments and
//     pushes r1..r4.  Letting the guest run it keeps the frame byte exact, so
//     the epilogue (0x5B5D setb, 0x5B5F pop, 0x5B60 retf) still balances and
//     the 28 + 20 cycles around the loop are charged by the blocks themselves.
//   * The loop is bottom tested: r2 == 0 at the entry means 65536 pixels, not
//     zero.  At the loop head that state can simply be handed back to the
//     interpreter, while an entry hook would have to reproduce the wrap.
//   * Slicing.  If the budget runs out mid-push, an entry hook would have to
//     resume at 0x5B41 - re-reading the arguments and pushing the first pixels
//     a second time.  Resuming at the loop head is idempotent: r1/r2 already
//     carry the progress, exactly as the recompiled blocks leave them.
//
// Per pixel the pass is charged 63 cycles: 6+3+3+3+7+7+3 (0x5B4A..0x5B52)
// +7+2 (0x5B53 wait, 0x5B55 test) +2 (0x5B56 "jne 5b53" NOT taken: the FIFO
// never reports busy, spi2_misc_r() returns 0x0003 so bit 0x10 is clear and
// the test sets Z) +7+7 (the two 0x3094 reads) +2 (0x5B5B "r2 -= 1")
// +4 (0x5B5C "jne 5b4a" taken).  The last pixel of a run falls through the
// back edge and costs 2 less, which is noise over a whole row.
//
// 65 would be the figure if the FIFO wait were taken on every pixel; it is
// not, so charging 65 would make the guest clock run ~3% fast per pixel and
// every animation would play 3% slow.
//
// The FIFO wait at 0x5B53 and the two dummy reads of 0x3094 are charge-only
// here: spi2_misc_r() returns 0x0003 (bit 0x10 clear) so the wait falls through
// on its first test, and spi2_rxdata_r() has no side effect at all.
// ---------------------------------------------------------------------------
#define AOT_HLE_PUSH_ENTRY 0x005B4Au
#define AOT_HLE_PUSH_EXIT  0x005B5Du
#define AOT_HLE_PUSH_CYCLES 63u

// Same role as m_hle_blit: flip it to false (debugger, or a one line patch) to
// hand the loop back to the recompiled blocks for an A/B comparison.
bool g_hle_push_px = true;

// Pixels actually pushed by the hook, so the STAT line can prove the path is
// live (and how much work it is absorbing) instead of silently falling back.
uint32_t g_hle_push_px_win = 0;
uint32_t g_hle_push_px_total = 0;

// Hooked at the loop head with r1 = source pointer, r2 = pixels left.  Returns
// false when the guest has to run the pass itself: the arguments are not
// trustworthy, or the slice budget cannot afford a single pixel.
static bool hle_push_pixels(unsp_device *const d)
{
	unsp_device::internal_unsp_state *const core = d->m_core;

	// r2 is a 16 bit register, so the loop cannot run past 65536 pixels even
	// when it wraps; the bound is here to keep a corrupted state from spinning.
	const uint32_t count = (uint16_t)core->m_r[unsp_device::REG_R2];
	if (count == 0u || count > 0x10000u)
		return false;

	// Interrupts are not tested here, same policy as hle_blit_key: the pass is
	// bounded by the slice budget, and the dispatcher runs check_irqs() as soon
	// as this hook gives the loop back, so a pending interrupt is taken within
	// one slice instead of one pixel.  Bailing out on m_sirq would be tighter,
	// but a line that stays pending while the guest has interrupts masked (a
	// critical section around the whole push is common) would then disable the
	// hook for the entire frame, which is the worse failure mode.
	const int32_t budget = core->m_icount > 0 ? core->m_icount : 0;
	if (budget < (int32_t)AOT_HLE_PUSH_CYCLES)
		return false;                   // not even one pixel fits: interpret

	uint16_t src = (uint16_t)core->m_r[unsp_device::REG_R1];
	uint32_t remaining = count;
	uint32_t cycles = 0;

	// Fast path: hand the whole span to the LCD model in one call.  Two SPI2
	// TXDATA writes per pixel means an indirect call, an I/O address decode, the
	// FIFO bookkeeping and the command switch *per byte* - measured on the round-6
	// build as the largest remaining per-pixel cost of a full-screen move.  The
	// source has to sit inside the flat RAM window (the 96 word scan-line buffer
	// always does) and the span must not run past its end, so the pointer the
	// panel model receives can never read outside guest RAM.  Outside a RAMWR
	// window the callback returns false and the byte path below still runs.
	if (d->m_lcd_push != nullptr && d->m_ram != nullptr)
	{
		const uint32_t affordable = (uint32_t)budget / AOT_HLE_PUSH_CYCLES;
		uint32_t n = remaining < affordable ? remaining : affordable;
		const uint32_t room = 0x1000u - (uint32_t)src;      // words left in the window
		if (n > room)
			n = room;
		if (n != 0u && (uint32_t)src + n - 1u <= d->m_ram_limit &&
		    d->m_lcd_push(d->m_lcd_push_opaque, d->m_ram + src, n))
		{
			src = (uint16_t)(src + n);
			remaining -= n;
			cycles += n * AOT_HLE_PUSH_CYCLES;
		}
	}

	while (remaining != 0u && cycles + AOT_HLE_PUSH_CYCLES <= (uint32_t)budget)
	{
		// 0x5B4A is "r3 = [r1++]" with the ds: bit clear (opn bit 2 == 0), so
		// the address is the bare 16 bit register: no data segment base and no
		// carry into SR when the pointer wraps.  The source therefore lives
		// below 0x10000, inside the flat RAM window when it is mapped there.
		const uint16_t pixel = d->read16(src);
		// [3092] = r3 (pixel >> 8) and then [3092] = r4 (pixel).
		// spi2_txdata_w() only uses data & 0xff, so the two writes are the two
		// bytes of the word, most significant first.
		d->write16(0x3092u, (uint16_t)(pixel >> 8));
		d->write16(0x3092u, pixel);
		src++;
		remaining--;
		cycles += AOT_HLE_PUSH_CYCLES;
	}

	core->m_r[unsp_device::REG_R1] = src;
	core->m_r[unsp_device::REG_R2] = (uint16_t)remaining;
	core->m_icount -= (int32_t)cycles;
	g_hle_push_px_win += (count - remaining);
	g_hle_push_px_total += (count - remaining);

	if (remaining != 0u)
	{
		// Out of budget with pixels left: the next dispatch re-enters here
		// with r1/r2 already pointing at the rest of the buffer.
		d->set_pc_lpc(d->pendulum ? 0x5f26 : AOT_HLE_PUSH_ENTRY);
		return true;
	}

	// Flags of the final "r2 -= 1" (0x5B5B, with r2 == 1): the 16 bit add of
	// 1 + ~1 + 1 comes out as 0x10000, so C is set, N and S are clear and Z is
	// set.  Z is rewritten by the setb at 0x5B5D anyway, but N/C/S reach the
	// caller, so they have to match the interpreted pass exactly.
	d->update_nzsc(0x10000u, (uint16_t)1u, (uint16_t)~1u);
	// Continue at 0x5B5D, not at the retf: setb releases the LCD chip select
	// and pop restores r1..r4 plus SP.  The push at 0x5B45 is still sitting on
	// the stack, so jumping to 0x5B60 would leave both of them wrong.
	d->set_pc_lpc(d->pendulum ? 0x5f39 : AOT_HLE_PUSH_EXIT);
	return true;
}

// ---------------------------------------------------------------------------
// LCD constant fill: 0x005B1D..0x005B2E
//
// The block census for a redraw frame shows 0x005B1E executing 9,215 times and
// 0x005B29 9,216 -- once per pixel of the 96x96 window.  That is not the keyed
// blit the other hook covers: this loop never touches memory.  It is
//
//   0x005B1D  r4 = r2                  (count)
//   0x005B1E  r2 = r1 ror4             (4-bit shift register: result r1 >> 4)
//   0x005B1F  r2 = r2 ror4             (result r1 >> 8)
//   0x005B20  [3092] = r2              (high byte first: spi2_txdata_w uses data & 0xff)
//   0x005B22  [3092] = r1              (low byte)
//   0x005B24  nop
//   0x005B25  r2 = [3095]              (SPI status; bit 0x10 is never set here)
//   0x005B27  test r2 & 0x0010
//   0x005B28  jne 0x005B25             (falls through on the first test)
//   0x005B29  r2 = [3094]              (RX data, always 0: no side effect)
//   0x005B2B  r2 = [3094]
//   0x005B2D  r4 -= 1
//   0x005B2E  jne 0x005B1E
//
// r1 is never written inside the loop and the ror4 pair lands on r1 >> 8 for
// any incoming sb, so every iteration pushes the *same* two bytes: this is a
// constant colour fill (render_band's solid-fill path).  54 guest cycles per
// pixel of pure interpreter overhead disappears; the two write16 calls, which
// are the actual work, stay.
// ---------------------------------------------------------------------------
#define AOT_HLE_FILL_ENTRY  0x005B1Eu
#define AOT_HLE_FILL_REST   0x005B1Eu
#define AOT_HLE_FILL_EXIT   0x005B2Fu
#define AOT_HLE_FILL_CYCLES 54u

uint32_t g_hle_fill_px_win = 0;
uint32_t g_hle_fill_px_total = 0;
// Pixels that took the straight-to-panel path instead of two SPI2 register
// writes each.  If this stays at zero the LCD was never inside a RAMWR window
// when the fill loop ran, and the fast path is dead code for this game.
uint32_t g_hle_fill_fast = 0;

static bool hle_fill_span(unsp_device *const d)
{
	unsp_device::internal_unsp_state *const core = d->m_core;

	// Entered at the loop body, so r4 is the copies left.  The first pass of a
	// span runs inside the 0x005B1D block (which sets r4 = r2 and falls through);
	// every later pass re-enters here from the jne at 0x005B2E.
	const uint32_t count = (uint16_t)core->m_r[unsp_device::REG_R4];
	if (count == 0u || count > 0x10000u)
		return false;

	const int32_t budget = core->m_icount > 0 ? core->m_icount : 0;
	if (budget < (int32_t)AOT_HLE_FILL_CYCLES)
		return false;

	const uint16_t value = (uint16_t)core->m_r[unsp_device::REG_R1];
	const uint16_t high = (uint16_t)(value >> 8);
	const uint16_t low = value;

	uint32_t remaining = count;
	uint32_t cycles = 0;

	// Straight-to-panel fast path: one call paints the whole span.  Only taken
	// when the SoC says the LCD is inside a RAMWR window (the hook checks), and
	// only up to the cycle budget, because the guest is charged per pixel either
	// way and the frame remainder must stay correct.
	if (d->m_lcd_fill != nullptr)
	{
		const uint32_t affordable = (uint32_t)budget / AOT_HLE_FILL_CYCLES;
		const uint32_t n = remaining < affordable ? remaining : affordable;
		if (n != 0u && d->m_lcd_fill(d->m_lcd_fill_opaque, value, n))
		{
			remaining -= n;
			cycles += n * AOT_HLE_FILL_CYCLES;
			g_hle_fill_fast += n;
		}
	}

	while (remaining != 0u && cycles + AOT_HLE_FILL_CYCLES <= (uint32_t)budget)
	{
		d->write16(0x3092u, high);
		d->write16(0x3092u, low);
		remaining--;
		cycles += AOT_HLE_FILL_CYCLES;
	}

	core->m_r[unsp_device::REG_R4] = (uint16_t)remaining;
	core->m_icount -= (int32_t)cycles;
	g_hle_fill_px_win += (count - remaining);
	g_hle_fill_px_total += (count - remaining);

	if (remaining != 0u)
	{
		// Out of budget: re-enter at the loop body with r4 = copies left.
		d->set_pc_lpc(d->pendulum ? 0x5efa : AOT_HLE_FILL_REST);
		return true;
	}

	// Final state of the interpreted pass: r2 held the last [3094] read (the
	// RX register returns 0), the 4-bit shift register sits at the value the
	// second ror4 left behind, and the final "r4 -= 1" wrapped through 0x10000.
	core->m_r[unsp_device::REG_R2] = 0u;
	core->m_sb = ((uint32_t)value >> 4) & 0xfu;
	d->update_nzsc(0x10000u, (uint16_t)1u, (uint16_t)~1u);
	d->set_pc_lpc(d->pendulum ? 0x5f0b : AOT_HLE_FILL_EXIT);
	return true;
}

// 0x005F8B / 0x005F8E: the mask-ROM 32x32->32 multiply helper.  Every "idx*12"
// and "w*row" in the renderer goes through it; a full-screen redraw calls it
// about 2,157 times, which is 45% of that frame's guest instructions by count.
// The body is a handful of 16-bit multiplies over four stack words, so it has no
// I/O and no side effects outside r1/r2 - exactly the shape worth lifting out of
// the generic ALU dispatch.
//
// The stack layout was measured rather than guessed (emu/digicore.exe --bp 207A4C,
// which showed [0FB0]=0x000C, [0FB1]=0, [0FB2]=idx, [0FB3]=0 for a request of
// idx*12): entry SP=S, "push r5" stores BP at [S] and leaves SP=S-1, so the
// helper's r5 (= SP+1) is S and the arguments sit at [S+3]..[S+6].
// Only the arithmetic is replaced; the push above and the pops at 0x005F9B/9C
// still run as guest code, so the stack is left exactly as it was.
#define AOT_HLE_MUL_ENTRY  0x005F8Bu
#define AOT_HLE_MUL_RESUME 0x005F9Bu
#define AOT_HLE_MUL_CYCLES 94u

bool g_hle_mul32 = true;
uint32_t g_hle_mul_win = 0;
uint32_t g_hle_mul_total = 0;

static bool hle_mul32(unsp_device *const d)
{
	unsp_device::internal_unsp_state *const core = d->m_core;

	const int32_t budget = core->m_icount > 0 ? core->m_icount : 0;
	if (budget < (int32_t)AOT_HLE_MUL_CYCLES)
		return false;

	const uint16_t sp = (uint16_t)core->m_r[unsp_device::REG_SP];
	const uint16_t bp = (uint16_t)core->m_r[unsp_device::REG_BP];

	// "push r5 / r5 = r0 + 1", both from the 0x005F8B block.
	d->write16(sp, bp);
	core->m_r[unsp_device::REG_SP] = (uint16_t)(sp - 1u);

	const uint16_t a_lo = d->read16((uint16_t)(sp + 3u));
	const uint16_t a_hi = d->read16((uint16_t)(sp + 4u));
	const uint16_t b_lo = d->read16((uint16_t)(sp + 5u));
	const uint16_t b_hi = d->read16((uint16_t)(sp + 6u));

	// a_lo*b_lo is unsigned; the two cross terms are signed 16x16 and only their
	// low halves reach the high word, because the guest accumulates them with
	// plain 16-bit adds that drop the carry (see aot_b005F96 / aot_b005F9A).
	const uint32_t p = (uint32_t)a_lo * (uint32_t)b_lo;
	uint16_t hi = (uint16_t)(p >> 16);
	hi = (uint16_t)(hi + (uint16_t)((int32_t)(int16_t)a_lo * (int32_t)(int16_t)b_hi));
	hi = (uint16_t)(hi + (uint16_t)((int32_t)(int16_t)a_hi * (int32_t)(int16_t)b_lo));

	core->m_r[unsp_device::REG_R1] = (uint16_t)p;
	core->m_r[unsp_device::REG_R2] = hi;
	core->m_icount -= (int32_t)AOT_HLE_MUL_CYCLES;
	g_hle_mul_win++;
	g_hle_mul_total++;

	// Resume at the "pop r5" so BP comes back from the word pushed above.
	d->set_pc_lpc(d->pendulum ? 0x63df : AOT_HLE_MUL_RESUME);
	return true;
}

// ---------------------------------------------------------------------------
// render_band, the sprite record loop
// ---------------------------------------------------------------------------
// 0x2079FC..0x207D29 is `render_band(y0, h)`.  It walks the scan lines and, per
// line, walks the sprite record table at 0x0608 (12 words each, count in
// ds:[0x07B8]).  The per-record body 0x207A3E..0x207D0F culls, clips, then does
// either a solid fill or a keyed blit into the 96 word line buffer at 0x07BA.
// 0x207D15 pushes that buffer to the panel.
//
// Hooking 0x207A35 (the record-loop condition) is the cheap seam: consume every
// remaining record for this line here, leave [bp+1] equal to the record count,
// and let the original code take its own "done" branch into 0x207D15.  The
// ST7735 window command and the 0x005B41 bulk write stay untouched, and all the
// work below is pure RAM arithmetic.
#define AOT_HLE_BAND_LOOP 0x207A35u
#define AOT_HLE_BAND_REC  0x0608u   // sprite record table
#define AOT_HLE_BAND_NREC 0x07B8u   // record count
#define AOT_HLE_BAND_LINE 0x07BAu   // 96 word line buffer
#define AOT_HLE_BAND_KEY  0x07E0u   // transparent colour
#define AOT_HLE_BAND_CYC  520u      // guest cycles charged per record consumed

bool g_hle_render_band = true;
uint32_t g_hle_band_recs = 0;
uint32_t g_hle_band_calls = 0;      // entered the hook
uint32_t g_hle_band_bail = 0;       // ...and returned false
uint32_t g_hle_band_flip = 0;       // lines handed back because a record is flipped

static inline int16_t hle_s16(uint16_t v)
{
	return (int16_t)v;
}

static bool hle_render_band(unsp_device *const d)
{
	unsp_device::internal_unsp_state *const core = d->m_core;
	uint32_t *const r = core->m_r;
	const uint32_t budget = core->m_icount > 0 ? (uint32_t)core->m_icount : 0u;

	// The scan-line buffer is written through the flat RAM window below; without
	// it (no SoC attached) hand the line back to the guest rather than crash.
	if (d->m_ram == nullptr)
		return false;

	const uint16_t bp = (uint16_t)r[unsp_device::REG_BP];
	const uint16_t y = d->read16((uint32_t)bp);
	const uint16_t count = d->read16(AOT_HLE_BAND_NREC);
	uint16_t idx = d->read16((uint32_t)bp + 1u);
	g_hle_band_calls++;
	if (idx >= count)
	{
		g_hle_band_bail++;
		return false;                   // nothing left, let the guest finish
	}

	// The horizontally flipped blit has never executed in any trace we have of
	// this cartridge, and forcing the flag from the console is not a usable test
	// (the game rewrites the record table every frame, so two redraws never share
	// a state).  Rather than ship an unverified branch, hand any line that uses
	// it back to the guest: correct, just not accelerated.
	for (uint16_t i = idx; i < count; i++)
	{
		if (d->read16(AOT_HLE_BAND_REC + (uint32_t)i * 12u + 0x0Bu) != 0u)
		{
			g_hle_band_flip++;
			return false;
		}
	}

	uint32_t spent = 0;
	unsigned done = 0;

	for (; idx < count; idx++)
	{
		if (spent + AOT_HLE_BAND_CYC > budget)
			break;

		const uint32_t rec = AOT_HLE_BAND_REC + (uint32_t)idx * 12u;
		const uint16_t gfx = d->read16(rec + 0u);
		const uint16_t ry0 = d->read16(rec + 3u);
		const uint16_t w = d->read16(rec + 4u);
		const uint16_t x0 = d->read16(rec + 2u);
		const uint16_t x1 = d->read16(rec + 9u);
		const uint16_t ry1 = d->read16(rec + 0x0Au);

		if (d->read16(rec + 8u) != 1u) continue;   // disabled
		if (ry0 > y) continue;                     // starts below this line
		if (ry1 < y) continue;                     // ended above this line
		if (hle_s16(x1) < 0) continue;             // fully off the left edge
		if (hle_s16(x0) > 0x5f) continue;          // fully off the right edge

		// Clip, exactly as 0x207AE1..0x207BE9 computes it.
		uint16_t cnt, srcskip, bias;
		if (hle_s16(x0) < 0)
		{
			const uint16_t over = (uint16_t)(-(int32_t)hle_s16(x0));
			cnt = (uint16_t)(w - over);
			srcskip = over;
			bias = 0;
		}
		else if (hle_s16(x1) > 0x5f)
		{
			cnt = (uint16_t)(96u - x0);
			srcskip = 0;
			bias = x0;
		}
		else
		{
			cnt = w;
			srcskip = 0;
			bias = x0;
		}
		if (cnt > 0x5fu) cnt = 0x60u;

		if (cnt != 0)
		{
			const uint16_t row = (uint16_t)(y - ry0);

			// The scan-line buffer at 0x07BA is plain guest RAM and the flat window
			// covers it, so both the fill and the blit write it through m_ram[]
			// instead of the bus.  dst + 0..95 always stays inside 0x1000.
			uint16_t *const line = d->m_ram + AOT_HLE_BAND_LINE;

			if (gfx == 0xFFFEu)
			{
				const uint16_t v = d->read16(rec + 1u);
				for (uint16_t i = 0; i < cnt; i++)
					line[bias + i] = v;
			}
			else
			{
				// src = rec[7]:rec[6] + w*row, then skip the clipped left part.
				uint32_t src = ((uint32_t)d->read16(rec + 7u) << 16) | d->read16(rec + 6u);
				src += (uint32_t)w * (uint32_t)row;
				// One page window per record: the sprite row is cnt <= 96
				// consecutive words, and a 2 KiB window covers it whole.  Without
				// it every pixel pays an indirect bus call plus the SparseRom page
				// lookup (see hle_blit_key).
				uint32_t win_base = 0xffffffffu;
				uint32_t win_mask = 0u;
				const uint16_t *win = nullptr;
				auto px_at = [&](uint32_t a) -> uint16_t {
					if (win != nullptr && (a - win_base) <= win_mask)
						return win[a & win_mask];
					win = d->m_bus->fetch_window(a, &win_base, &win_mask);
					return (win != nullptr) ? win[a & win_mask] : d->read16(a);
				};
				if (d->read16(rec + 0x0Bu) != 0)   // horizontally flipped
				{
					src += (uint32_t)w - 1u;
					src -= srcskip;
					for (uint16_t i = 0; i < cnt; i++, src--)
					{
						const uint16_t px = px_at(src);
						if (px != AOT_HLE_BAND_KEY)
							line[bias + i] = px;
					}
				}
				else
				{
					src += srcskip;
					for (uint16_t i = 0; i < cnt; i++, src++)
					{
						const uint16_t px = px_at(src);
						if (px != AOT_HLE_BAND_KEY)
							line[bias + i] = px;
					}
				}
			}
		}

		spent += AOT_HLE_BAND_CYC;
		done++;
	}

	if (done == 0)
	{
		g_hle_band_bail++;
		return false;
	}

	d->write16((uint32_t)bp + 1u, idx);
	core->m_icount -= (int32_t)spent;
	g_hle_band_recs += done;

	// Re-enter the loop condition so the guest itself decides to push the line.
	d->set_pc_lpc(d->band_pc);
	return true;
}
#include "gpce4.h"
// Walk the visible slice once per sprite. Contiguous ROM spans stop before
// each cache sector (also covers transitions to a different page or NOR).
// Do not hold an evictable pointer across the next ptr() call.
static inline void color_span(const SparseRom &rom,uint16_t *dst,uint32_t off,
                              unsigned count,bool reverse){
    while(count){
        unsigned n=(4096u-(off&4095u))/2;
        if(n>count)n=count;
        auto src=rom.ptr(off);
        if(src){
            for(unsigned k=0;k<n;k++){
                uint16_t px;
                std::memcpy(&px,src+k*2,2);
                if(px!=0x07e0)dst[reverse?count-1-k:k]=px;
            }
        } else {
            std::memset(dst+(reverse?count-n:0),0,n*sizeof(*dst));
        }
        if(!reverse)dst+=n;
        count-=n;
        off+=2*n;
    }
}
// Frontmost last. Visible ST7735 rows are 18..113. Keep addresses in
// bytes in the compositor, including for the two word-indexed families.
static void paint(Gpce4 &soc,unsigned kind,unsigned y,unsigned height){
    if(y>=96 || height>96-y) return;
    auto &lcd=soc.lcd;
    unsigned n=soc.ram[0x7b8];
    if(n>36)n=36;
    for(unsigned j=0;j<n;j++){
        auto p=soc.ram+0x608+j*12;
        if(p[8]!=1)continue;
        int x0=int16_t(p[2]),y0=int16_t(p[3]),width=p[4],h=p[5];
        int l=x0<0?0:x0,r=x0+width>96?96:x0+width;
        int u=y0<int(y)?int(y):y0,v=y0+h>int(y+height)?int(y+height):y0+h;
        if(l>=r || u>=v)continue;
        uint32_t addr=p[6]|(uint32_t(p[7])<<16);
        // Color 20th tags a word address with bit 30 for a 16x16 tile
        // expanded to 48x48. Clip in screen space before mirroring/scaling.
        const bool small=kind==0 && (addr&0x40000000u);
        if(small) addr&=~0x40000000u;
        if(kind==1 || kind==2) addr*=2;
        else if(kind!=3) addr=(addr-0x200000u)*2u;
        bool flip=p[11]!=0;
        int skip=flip?width-(r-x0):l-x0;
        uint32_t row=(addr&~1u)+2u*(unsigned(u-y0)*width+skip);
        for(int sy=u;sy<v;sy++,row+=width*2u){
            auto dst=lcd.fb+(sy+18)*128+l;
            if(p[0]==0xfffe){
                for(int k=0;k<r-l;k++)dst[k]=p[1];
            } else if(small){
                const uint32_t line=addr+32*((sy-y0)/3);
                for(int x=l;x<r;x++){
                    unsigned col=unsigned(flip?width-1-(x-x0):x-x0)/3;
                    uint16_t px=soc.m_flash->read16(line+2*col);
                    if(px!=0x07e0) dst[x-l]=px;
                }
            } else color_span(*soc.m_flash,dst,row,r-l,flip);
        }
    }
    lcd.m_px_writes+=96*height;
    // Preserve accumulated bands until the whole update is ready.
    for(unsigned tile=(y+18)>>4;tile<=(y+height+17)>>4;tile++)
        lcd.m_dirty[tile]|=0x3f;
}

bool unsp_device::cable_call(uint16_t target){
    // The 20th and 1997 routines bit-bang *one* word. Keep the native
    // record builder, opponent validation, rolls, checksums and results.
    if(target!=0xe3e7 && target!=0xe469 && target!=0xe45f) return false;
    auto &g=*static_cast<Gpce4*>(m_bus);
    auto &w=cable;
    auto r=m_core->m_r;
    if(target==0xe3e7){
        w.tx=uint16_t(r[REG_R1]); w.role=uint8_t(g.ram[0xf25]);
        w.hold=12000; // visible across the longest 5 ms worker slice
        ++w.seq;
        r[REG_R1]=r[REG_R2]=0;
    } else {
        if(!w.waiting){w.waiting=true; w.timeout=1500000;}
        if(!w.incoming && w.timeout){
            add_lpc(-1); // retry this CALL, never step over a missing word
            m_core->m_icount=-1;
            return true;
        }
        r[REG_R1]=w.incoming?w.rx:0;
        r[REG_R2]=w.incoming;
        r[REG_R3]=0;
        g.m_port_in[1]|=8;
        w.incoming=w.waiting=false;
    }
    add_lpc(1);
    return true;
}

// The clock animation repeatedly rebuilds glyph records and shifts
// existing records (including disabled ones). Use the cartridge's own
// dimensions and offset table. Slot 35 is the last slot before the count.
bool unsp_device::sprite_numbered(unsigned delta){
    auto &soc=*static_cast<Gpce4*>(m_bus);
    auto sp=m_core->m_r[REG_SP]&65535;
    unsigned slot=read16(sp+1);
    if(slot>=36 || soc.m_spi_bank!=0 || sp>0xffa)return false;
    auto p=soc.ram+0x608+12*slot;
    auto &count=soc.ram[0x7b8];
    if(delta==0x97e){
        // The mod selects different artwork tables for the two partners.
        // Let its own resolver fill the descriptor, then batch the drawing.
        if(soc.m_flash->extra) return false;
        const auto id=read16(sp+2);
        const unsigned base=blit_pc-0x97e;
        if(id>read16(base+11))return false;
        const uint32_t dims=0x200000u+read16(base+0x5c)+id*2u;
        const uint32_t table=0x80000+id*4u;
        uint16_t lo=soc.m_flash->read16(table),hi=soc.m_flash->read16(table+2);
        const uint32_t offset=lo|(uint32_t(hi)<<16);
        if((offset&1) || offset>=0x380000)return false;
        const uint32_t words=0x240000u+(offset>>1);
        p[0]=id; p[2]=read16(sp+3); p[3]=read16(sp+4);
        p[4]=read16(dims); p[5]=read16(dims+1);
        p[6]=uint16_t(words); p[7]=uint16_t(words>>16); p[8]=read16(sp+5);
        if(count<=slot)count=uint16_t(slot+1);
        soc.ram[0x7ba]=lo; soc.ram[0x7bb]=hi;
    } else {
        if(slot>=count)return false;
        const bool relative=delta==0x6ef;
        p[2]=uint16_t((relative?p[2]:0)+read16(sp+2));
        p[3]=uint16_t((relative?p[3]:0)+read16(sp+3));
    }
    p[9]=uint16_t(p[2]+p[4]-1); p[10]=uint16_t(p[3]+p[5]-1);
    soc.ram[0x7b9]=1;
    return true;
}

bool unsp_device::draw_numbered(){
    auto &soc=*static_cast<Gpce4*>(m_bus);
    auto sp=m_core->m_r[REG_SP]&65535;
    unsigned y=read16(sp+1),height=read16(sp+2),n=soc.ram[0x7b8];
    // Anything outside the verified three windows stays on the original
    // bus path. This also allows resuming mid-loop from an older save.
    if(!((y==24 && height==48) || ((y==0 || y==72) && height==24)) ||
       !n || n>36 || soc.m_spi_bank!=0)return false;
    for(unsigned j=0;j<n;j++){
        const auto p=soc.ram+0x608+j*12;
        if(p[8]!=1 || p[0]==0xfffe)continue;
        unsigned hi=p[7];
        if(soc.m_flash->extra && p[4]==48 && p[5]==48) hi&=~0x4000u;
        if(hi<0x20 || hi>=0x40 || p[11]>1)return false;
    }
    paint(soc,0,y,height);
    auto &lcd=soc.lcd;
    std::memcpy(soc.ram+0x7ba,lcd.fb+(y+height+17)*128,96*sizeof(uint16_t));
    lcd.m_posx=lcd.m_posminx=0; lcd.m_posmaxx=95;
    lcd.m_posy=lcd.m_posminy=int(y)+18; lcd.m_posmaxy=int(y+height)+17;
    lcd.m_command=0x2c; lcd.m_commandstep=int(2*96*height);
    lcd.m_pixellatch=soc.ram[0x7ba+95];
    return true;
}

// The pairs use the same services with different table layouts.
// DMC 1 Monster Hunter, 2 Godzilla, 3 Xros Wars. PenC 4 Godzilla, 5 Saiyu/Toho, 6 Celestial/Astral.
uint16_t unsp_device::relocate_ram(uint16_t v) const {
    const bool x=callset==3;
    if(pendulum){
        if(!callset)return v;
        if(callset==5)return v>=0xd21 && v<=0xd3f ? v+5 : v;
        // PenC 8/9 keep the large display buffer, but each partner is one
        // word shorter. The debug and shake timers form a separate block.
        if((v>=0x85e && v<=0x861) || (v>=0xca0 && v<=0xcdf))
            return v+(callset==6 ? 0x5e : 0x68);
        if(v>=0xd21 && v<=0xd3f)return v+(callset==6 ? 0x68 : 0x73);
        return v;
    }
    // Xros separates the 0/1/2 volume setting from the forced alert flag.
    if(x && v==0xc96) return 0xd18;
    if(x && v==0xc97) return 0xd17;
    if(v>=0x850 && v<=0x853) return v-0x850+tick_addr;
    // The "one minute per second" test flag moves with the power
    // variables, not with the clock. Godzilla otherwise reads 0xffff.
    if(v>=0xd03 && v<=0xd14) return v+(x?0xad:callset==2?0x1b:9);
    if(x && v>=0xcb4 && v<=0xcc9) return v+0x82;
    if(v>=0xc8c && v<=0xcc9) return v+(x?0x81:callset==2?0x15:9)+(v==0xc92);
    return v;
}
bool unsp_device::collab_call(uint16_t &v) {
    const bool x=callset==3;
    auto sp=m_core->m_r[REG_SP]&65535;
    if(pendulum){
        const bool bytes=penc_byte_sprites();
        if(v==(bytes ? 0x4f9a : 0x4e8f)){
            paint(*static_cast<Gpce4*>(m_bus),bytes ? 3 : 1,read16(sp+1),read16(sp+2));
            return true;
        }
        if(bytes && v==0x4e8f){v=0x49db;return false;}
        if(bytes && v>=0x539d)v-=0x15f;
        return false;
    }
    if((!x&&v==0x4e80)||(x&&v==0x4f91)){
        paint(*static_cast<Gpce4*>(m_bus),callset,read16(sp+1),read16(sp+2));
        return true;
    }
    if(x&&v==0x4e86){v=0x49cc;return false;}
    if(v<0x4e80) v-=x?6:0;
    else if(x){
        if(v==0x582f) v=0x55a9;
        else if(v==0x63b6){
            uint64_t arg=0; for(unsigned i=0;i<4;i++) arg|=uint64_t(read16(sp+i+1))<<(16*i);
            unsigned bits=read16(sp+5);
            m_core->m_r[REG_R1]=bits<64?(arg>>bits)&65535u:0;
            return true;
        }
        else if(v>=0x63ec) v-=0x568;
        else if(v==0x58e2) v=0x564d;
        else if(v==0x5932) v=0x5181;
        else if(v==0x59a6) v=0x51f5;
        else if(v>=0x5dca) v-=0x532;
        else v-=0x514;
    } else v-=0x3af;
    return false;
}


bool unsp_device::fast_wait(){
    // Only the tick ISR can release this loop. Batch complete iterations
    // up to the next event. m_icount is inclusive, so the final partial
    // iteration always starts in the interpreter, including CALL's stack.
    auto &s=*m_core;
    // Traced from one loop head to the next with the tick word zero.
    constexpr unsigned cycles=326;
    if (m_ram[tick_addr] || s.m_sirq || s.m_icount<int(cycles)) return false;
    unsigned n=unsigned(s.m_icount)/cycles;
    auto u=[this](int i){return uint32_t(m_ram[i]) | (uint32_t(m_ram[i+1])<<16);};
    uint32_t a=u(0x602), b=u(0x604), c=u(0x606), d=u(0x600);
    for(unsigned k=0;k<n;k++){
        uint32_t t=a^(a<<11);
        a=b; b=c; c=d; d=d^(d>>19)^t^(t>>8);
    }
    auto put=[this](int i, uint32_t v){m_ram[i]=uint16_t(v);m_ram[i+1]=uint16_t(v>>16);};
    put(0x602,a); put(0x604,b); put(0x606,c); put(0x600,d);
    s.m_icount-=int(n*cycles);
    return true;
}

// Save dispatcher work inside the final, incomplete wait iteration. These
// straight-line blocks are identical across the eight verified images.
// At an IRQ boundary or with insufficient budget execute the original
// instructions. Include the temporary stack words, shift buffer and NZ flags.
bool unsp_device::wait_block(uint32_t off){
    auto &s=*m_core;
    auto r=s.m_r;
    const unsigned bp=r[REG_BP];
    if(s.m_sirq || bp<0xe00 || bp>0xffd || static_cast<Gpce4*>(m_bus)->m_spi_bank)return false;
    switch(off){
        case 4: {
            if(s.m_icount<53)return false;
            uint32_t a=m_ram[0x602] | (uint32_t(m_ram[0x603])<<16);
            uint32_t t=a^(a<<11);
            r[REG_R2]=0x603;
            r[REG_R3]=m_ram[bp]=uint16_t(t);
            r[REG_R4]=m_ram[bp+1]=uint16_t(t>>16);
            r[REG_SR]&=0xff;
            update_nz(r[REG_R4]);
            r[REG_PC]+=15;
            s.m_icount-=54;
            return true;
        }
        case 0x13: case 0x1d: case 0x27: {
            if(s.m_icount<35)return false;
            const unsigned dst=off==0x13 ? 0x602 : off==0x1d ? 0x604 : 0x606;
            const unsigned src=dst==0x606 ? 0x600 : dst+2;
            r[REG_R2]=m_ram[dst]=m_ram[src];
            r[REG_R3]=m_ram[dst+1]=m_ram[src+1];
            r[REG_R4]=dst+1;
            r[REG_SR]&=0xff;
            r[REG_PC]+=10;
            s.m_icount-=36;
            return true;
        }
        case 0x31: {
            if(s.m_icount<112)return false;
            uint32_t t=m_ram[bp] | (uint32_t(m_ram[bp+1])<<16);
            uint32_t d=m_ram[0x600] | (uint32_t(m_ram[0x601])<<16);
            const uint32_t v=d^(d>>19)^t^(t>>8);
            m_ram[bp+2]=uint16_t(t^(t>>8));
            s.m_sb=((d>>15)&14u)|((t>>7)&1u);
            r[REG_R1]=m_ram[0x600]=uint16_t(v);
            r[REG_R2]=uint16_t(d>>16);
            r[REG_R3]=m_ram[0x601]=uint16_t(v>>16);
            r[REG_R4]=0x601;
            r[REG_SR]&=0xff;
            r[REG_PC]+=29;
            s.m_icount-=113;
            return true;
        }
        default:return false;
    }
}

// 221017A and 231024A sequencer service. The idle path only establishes a stack
// frame and branches to its epilogue. All active playback stays native.
bool unsp_device::silent_service(){
    auto &s=*m_core;auto r=s.m_r;
    const unsigned sp=r[REG_SP];
    if(s.m_sirq || s.m_icount<32 || sp<0xe00 || sp>0xfff ||
       m_ram[pendulum ? relocate_ram(0xca1) : callset ? relocate_ram(0xc8c) : 0xc8c])return false;
    m_ram[sp]=uint16_t(r[REG_BP]);
    r[REG_SP]=sp-3;
    r[REG_BP]=sp-2;
    r[REG_R4]=0;
    r[REG_SR]=UNSP_Z|UNSP_C;
    r[REG_PC]=pendulum ? 0x5607 : 0x54e6;
    s.m_icount-=33;
    return true;
}

// The ROM samples the hardware and caches it in RAM. Report a fitted
// jumper and connected charger at the two native command handlers only.
// PC has already advanced past the indirect load. Leave the battery icon,
// link pins, LOAD/RESET, real RAM, flash, timers and key decoder alone.
uint16_t unsp_device::debug_read(uint32_t address,uint16_t value) const {
    const uint32_t here=pc();
    if(address==debug_jumper && (here+50==debug_idle || here+41==debug_status))
        return value|1u;
    if(address==debug_power && (here+12==debug_idle || here+18==debug_status ||
        here==debug_idle+23 || here==debug_status+23))
        return 5;
    return value;
}

void unsp_device::execute_run(){
    auto *s=m_core;
    while(s->m_icount>=0 && !fault){
        const auto p=pc();
        // Native sleep polls for the 2 Hz clock or a physical key.
        if(p==(pendulum ? 0x596du : 0x5312u) && !(read16(0x3054)&1) && (read16(0x3000)|(pendulum ? 2u : 0u))==0xffff){s->m_icount=-1; break;}
#ifdef DMC_TRACE
        if(m_insn_hook) m_insn_hook(m_insn_hook_opaque,p);
#endif
        if(accelerate && (p==wait_pc || p<0x10000u || p-random_pc<0x32u || p==band_pc || p==blit_pc)){
            bool hit=false;
            if(p==wait_pc && wait_pc) hit=fast_wait();
            else if(p-random_pc<0x32u && random_pc) hit=wait_block(p-random_pc);
            else if(p==band_pc && band_pc) hit=hle_render_band(this);
            else if(p==blit_pc && blit_pc) hit=hle_blit_key();
            else if(pendulum){
                // Internal ROM 231024A has its own entry points.
                switch(p){
                    case 0x54fc: hit=silent_service();break;
                    case 0x5f26: hit=hle_push_pixels(this);break;
                    case 0x5efa: hit=hle_fill_span(this);break;
                    case 0x63cf: hit=hle_mul32(this);break;
                    case 0x58ac: case 0x59d1: hit=spin_collapse(0x5251);break;
                    case 0x6379: hit=spin_collapse(0x5f35);break;
                }
            }else switch(p){
                case 0x53db: hit=silent_service();break;
                case 0x5251: case 0x5376: case 0x5f35: hit=spin_collapse(p); break;
                case 0x5b4a: hit=hle_push_pixels(this);break;
                case 0x5b1e: hit=hle_fill_span(this);break;
                case 0x5f8b: hit=hle_mul32(this);break;
            }
            if(hit){if(s->m_sirq) check_irqs();continue;}
        }
        const uint16_t op=fetch16(p);
        add_lpc(1);
        int before=s->m_icount;
        execute_one(op);
        if(before==s->m_icount) s->m_icount-=2;
#if defined(DMC_TEST) || defined(DMC_TRACE)
        m_insn_count++;
#endif
        if(op!=0x9a98 && s->m_sirq) check_irqs();
    }
}
