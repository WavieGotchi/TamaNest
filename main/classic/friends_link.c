/* Friends (E9B7AB38) local link, after Rurounik's Friends V8 (R3k, friends_v8_board.inc): when the game waits for
 * another Friends at its CONNECT screen (Exchange, Visit, BFF, Text, Special), the core stops at the native radio
 * wait (friends_bump22.h, the gate), TamaNest shows a menu (scan a new friend / connect to a known one / the kiosk),
 * and a pretend partner answers byte by byte through the game's own radio code. The game itself decides and
 * writes every result. Partners TamaNest made up are remembered in SD:/saves/friends/ (friend list journal and
 * each partner's own stock and letters), tied to the game's save so a power cut never leaves them out of step.
 *
 * Differences from Rurounik's board glue: the menus are TamaNest's own (main.c friends_link_menu), not the ROM's
 * font and character pictures; the checkpoint uses TamaNest's .sav (no sequence number: a pending partner change
 * is bound to the CRC of the save it belongs to, and dropped when the game starts from another save).
 *
 * Tasks: fl_cpu_* run in the emulator task (they read the game), fl_ui_* in the ui task (menus, files). The phase
 * hands the work over; while it is not FL_RUN / FL_IDLE the game is held still. */
#include "friends_link.h"
#include "t7/t7.h"
#include "t7/tn_6502_api.h"
#include "t7/friends_v8_local_api.h"
#include "t7/friends_v8_selector.h"
#include "t7/friends_v8_disk.h"
#include "t7/friends_v8_peer_disk.h"
#include "t7/friends_v8_policy.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include <sys/stat.h>

static const char *TAG = "TamaNest";
#ifndef FL_DIR
#define FL_DIR "/sdcard/saves/friends"
#endif

extern bool tn_friends_v8_limit(bool unlimited);

typedef struct {
    volatile int phase;
    bool on;
    fv8_list roster, checkpoint_roster;
    fv8_id profile, recipient, checkpoint_profile;
    unsigned op; bool has_recipient, valid, abort, checkpoint_valid;
    bool disk_ok, visit_settling, visit_quiet;
    uint64_t visit_quiet_since;
    fs_selector sel;
    fs_disk disk;
    fs_journal journal_work;
    fp_state peer_work;
    fv8_list live_work;
    uint8_t extra[24], extra_len, flags;
    uint32_t session_seed;
    fp_native_context native;
    fp_disk peer;
    fp_exchange exchange;
    bool peer_open, applied, has_receipt, married_native;
    uint8_t after_count, receipt[24];
    uint8_t inbox[5][34];
    bool inbox_ok;
    char err[32];
} FlDev;
static EXT_RAM_BSS_ATTR FlDev d;

/* Character pictures: read from the player's own ROM (TamaNest ships no game art, only where they are). Each is a
 * width byte, a height byte, then 2-bit pixels row by row (Rurounik found frame 0 of each character, the game's
 * graphic 0x12d + (character - 1) * 31; offsets checked in E9B7AB38). Values 0 lightest .. 3 darkest. */
static const uint32_t CHAR_AT[38] = { 0x58000, 0x586C0, 0x58D80, 0x5948E, 0x59B9C, 0x5A2AA, 0x5A9B8, 0x5B47A, 0x5BF3C, 0x5C9FE, 0x5D4C0, 0x5DF82, 0x60000, 0x60EB6, 0x61D6C, 0x62C22, 0x63AD8, 0x6498E, 0x65844, 0x666FA, 0x68000, 0x68EB6, 0x69D6C, 0x6AC22, 0x6BAD8, 0x6C98E, 0x6D844, 0x6E6FA, 0x70000, 0x70EB6, 0x71D6C, 0x72C22, 0x73AD8, 0x7498E, 0x75844, 0x766FA, 0x79C44, 0x79C44 };
static const uint8_t *s_rom; static size_t s_rom_size;
bool fl_char_size(unsigned c, int *w, int *h)
{
    if (!s_rom || c < 1 || c > 38 || CHAR_AT[c - 1] + 2 > s_rom_size) return false;
    const uint8_t *p = s_rom + CHAR_AT[c - 1];
    if (p[0] < 8 || p[0] > 24 || p[1] < 8 || p[1] > 24 || CHAR_AT[c - 1] + 2 + ((p[0] + 3) / 4) * p[1] > s_rom_size) return false;
    *w = p[0]; *h = p[1]; return true;
}
int fl_char_pixel(unsigned c, int x, int y)
{
    int w, h;
    if (!fl_char_size(c, &w, &h) || x < 0 || y < 0 || x >= w || y >= h) return -1;
    const uint8_t *p = s_rom + CHAR_AT[c - 1] + 2;
    return (p[y * ((w + 3) / 4) + x / 4] >> (6 - 2 * (x % 4))) & 3;
}

int fl_phase(void) { return d.on ? d.phase : FL_IDLE; }
bool fl_on(void) { return d.on; }
bool fl_busy(void) { return d.on && (d.phase != FL_IDLE || tn_friends_local_gate_pending() || tn_friends_local_inflight()); }
uint32_t fl_seed(void) { return d.session_seed; }
const char *fl_error(void) { return d.err; }

/* ---- emulator task ---------------------------------------------------------------------------------------- */
void fl_cpu_start(const uint8_t *rom, size_t size, bool unlimited)
{
    memset(&d, 0, sizeof d);
    s_rom = rom; s_rom_size = size;
    fv8_names_load(rom, size);                     /* (the game's own sample names, from the player's ROM) */
    if (!tn_friends_v8_limit(unlimited)) { ESP_LOGW(TAG, "Friends link: daily bump limit not found - link off"); return; }
    d.on = true;
    tn_friends_local_gate_enable(true);
}
void fl_cpu_stop(void) { if (d.on) tn_friends_local_gate_enable(false); d.on = false; d.phase = FL_IDLE; }
bool fl_set_unlimited(bool unlimited) { return d.on && tn_friends_v8_limit(unlimited); }

/* true = hold the game still this piece. snap() copies the game's state for the save (cls_snapshot's work). */
bool fl_cpu_service(uint64_t cycles, bool (*snap)(void))
{
    if (!d.on) return false;
    const int p = d.phase;
    if (p == FL_IDLE && tn_friends_local_gate_pending()) {
        t7_set_buttons(0);
        d.op = 0; d.has_recipient = false;
        d.valid = tn_friends_local_snapshot(&d.roster, &d.profile, &d.recipient, &d.op, &d.has_recipient);
        d.applied = d.peer_open = d.has_receipt = d.married_native = false;
        d.abort = false; d.visit_settling = d.visit_quiet = false; d.err[0] = 0;
        d.inbox_ok = d.valid && d.op == 0x10 && tn_friends_local_inbox(d.inbox);
        memset(&d.exchange, 0, sizeof d.exchange);
        if (d.valid) {
            for (unsigned i = 0; i < FP_ITEMS; i++) d.native.inventory[i] = t7_ram_read(fp_addr(i));
            d.native.month = t7_ram_read(0x304); d.native.day = t7_ram_read(0x305);
            d.native.hour = t7_ram_read(0x306); d.native.character = t7_ram_read(0x310);
            d.native.family = t7_ram_read(0x317);
            d.native.gift_category = t7_ram_read(0x2d8); d.native.gift_item = t7_ram_read(0x2d9);
        }
        ESP_LOGI(TAG, "Friends link: the game waits for a partner (operation %02x, %s)", d.op, d.valid ? "ok" : "unreadable");
        d.phase = FL_SELECT;
        return true;
    }
    if (p == FL_SELECT || p == FL_SAVE || p == FL_ERROR) return true;
    if (p == FL_COMMAND) {
        fv8_list *live = &d.live_work; fv8_id profile, recipient; unsigned op = 0; bool has = false;
        const bool ok = !d.abort && tn_friends_local_snapshot(live, &profile, &recipient, &op, &has)
            && fs_revalidate(&d.sel, live, &profile, has ? &recipient : NULL, op)
            && tn_friends_local_commit(op, &d.sel.candidate, d.flags, d.extra, d.extra_len);
        d.applied = ok;
        ESP_LOGI(TAG, "Friends link: %s (operation %02x)", ok ? "partner connecting" : d.abort ? "cancelled" : "partner refused", ok ? op : d.op);
        if (!ok && !tn_friends_local_cancel()) { snprintf(d.err, sizeof d.err, "LINK STATE"); d.phase = FL_ERROR; return true; }
        t7_set_buttons(0);
        d.phase = FL_RUN;
        return false;
    }
    if (p == FL_RUN && !tn_friends_local_inflight() && tn_friends_local_gate_pending()) {
        /* (the game is at a connect screen again without passing home: start over there; the next ordinary save
         * keeps whatever the last link changed) */
        ESP_LOGI(TAG, "Friends link: back at a connect screen before home - new link");
        d.phase = FL_IDLE;
        return fl_cpu_service(cycles, snap);
    }
    if (p == FL_RUN && !tn_friends_local_inflight() && !tn_friends_local_gate_pending()) {
        const uint8_t main = t7_ram_read(0x22), sub = t7_ram_read(0x24);
        /* (Rurounik) checkpoint only once the game is back at a stable home / menu screen */
        const bool canceled_editor = !d.applied && ((d.op == 3 && main == 8 && sub == 5) || (d.op == 0x11 && main == 9 && sub == 3));
        if ((main == 2 && sub == 0) || (main == 8 && sub == 0) || (main == 9 && sub == 0) || canceled_editor) {
            if (d.applied && (d.op == 4 || d.op == 5)) {          /* a visit: wait for its celebration to fall quiet */
                d.visit_settling = true;
                uint8_t level = 0;
                if (t7_snd_tone_hz(&level)) { d.visit_quiet = false; return false; }
                if (!d.visit_quiet) { d.visit_quiet = true; d.visit_quiet_since = cycles; return false; }
                if (cycles - d.visit_quiet_since < 3200000ULL) return false;
                d.visit_settling = false;
            }
            t7_set_buttons(0);
            d.checkpoint_valid = tn_friends_local_roster(&d.checkpoint_roster, &d.checkpoint_profile);
            if (d.applied) {
                if (d.exchange.op) d.after_count = t7_ram_read(fp_addr(d.exchange.item));
                if (d.op == 0x11) d.has_receipt = tn_friends_local_text_receipt(d.receipt);
                if (d.op == 4 || d.op == 5) {
                    const uint8_t family = t7_ram_read(0x317);
                    d.married_native = tn_friends_local_marriage_negotiated() && d.native.family == 255 && (family == 1 || family == 2);
                }
            }
            if (!snap()) { snprintf(d.err, sizeof d.err, "SAVE COPY"); d.phase = FL_ERROR; return true; }
            d.phase = FL_SAVE;
            return true;
        } else if (d.visit_settling) d.visit_quiet = false;
    }
    return false;
}

/* ---- ui task: the partner's side (Rurounik's f8_payload) ---------------------------------------------------- */
static bool payload(void)
{
    d.extra_len = 0; d.flags = 0; d.peer_open = false;
    if (d.op == 0x30) return true;
    if (!fp_disk_open(&d.peer, FL_DIR, &d.profile, &d.sel.candidate.identity)) {
        if (d.op == 0x10) { d.extra_len = 24; fp_text_payload(esp_random(), d.inbox_ok ? d.inbox : NULL, d.extra); return true; }
        if (d.op == 0x11) return true;          /* (the letter still goes; the partner's mailbox file is unreadable) */
        return false;
    }
    if (d.sel.new_peer && d.peer.slot != -1) return false;   /* never bring an old partner back as new */
    d.peer_open = true;
    const int i = fv8_find(&d.roster, &d.sel.candidate.identity);
    const unsigned bar = i >= 0 ? d.roster.row[i].interaction : 0;
    const bool eligible = fp_compatible(&d.native, &d.sel.candidate, &d.peer.state, bar);
    const uint32_t seed = esp_random();
    switch (d.op) {
    case 2: d.extra_len = 2; return fp_plan_receive(&d.peer.state, d.native.inventory, seed, &d.exchange, d.extra);
    case 3: return fp_plan_give(&d.peer.state, d.native.inventory, d.native.gift_category, d.native.gift_item, &d.exchange);
    case 4: d.flags = eligible && bar >= 20 ? 0x10 : 0; d.extra_len = 1; d.extra[0] = eligible; return true;
    case 5: d.flags = eligible && bar >= 20 ? 0x10 : 0; d.extra_len = 3; fp_visit_payload(&d.native, eligible, bar, seed, d.extra); return true;
    case 0x10: d.extra_len = 24; fp_text_payload(seed, d.inbox_ok ? d.inbox : NULL, d.extra); return true;
    case 6: case 7: case 0x11: return true;
    default: return false;
    }
}
static bool auto_letter(void)       /* (Rurounik FIX07) Text: the game already chose the friend - no menu */
{
    fs_selector *s = &d.sel;
    if (s->op == 0x10) return fs_random_sender(s, esp_random());
    if (s->op != 0x11 || !s->has_recipient || s->known_count != 1) return false;
    fs_known(s);
    return fs_choose(s, 0) && s->state == FS_CHECK && fv8_equal(&s->recipient, &s->candidate.identity);
}
static void go_command(bool abort) { d.abort = abort; if (!abort) d.session_seed = esp_random(); d.phase = FL_COMMAND; }

int fl_ui_begin(void)
{
    mkdir("/sdcard/saves", 0777); mkdir(FL_DIR, 0777);
    d.disk_ok = d.valid && fs_disk_open(&d.disk, FL_DIR, &d.profile);
    if (d.disk_ok) {
        fs_journal *next = &d.journal_work;
        d.disk_ok = fs_journal_reconcile(next, &d.disk.journal, &d.roster);
        if (d.disk_ok && next->sequence != d.disk.journal.sequence) d.disk_ok = fs_disk_commit(&d.disk, FL_DIR, next);
    }
    if (fs_text(d.op)) {
        fv8_meta *meta = &d.journal_work.meta;
        if (d.disk_ok) *meta = d.disk.journal.meta; else { memset(meta, 0, sizeof *meta); meta->profile = d.profile; }
        const bool ok = d.valid && fs_begin(&d.sel, &d.roster, meta, &d.profile, d.has_recipient ? &d.recipient : NULL, d.op, esp_random())
            && auto_letter() && payload();
        ESP_LOGI(TAG, "Friends link: letter %s", ok ? "goes through the game's radio" : "cancelled (no partner for it)");
        go_command(!ok);
        return 1;
    }
    if (!d.disk_ok || !fs_begin(&d.sel, &d.roster, &d.disk.journal.meta, &d.profile, d.has_recipient ? &d.recipient : NULL, d.op, esp_random())) {
        snprintf(d.err, sizeof d.err, d.valid ? "FRIEND FILES" : "GAME STATE");
        return -1;
    }
    return 0;
}
void fl_ui_cancel(void) { go_command(true); }

static void name_of(char out[9], const fv8_id *id) { fs_name(out, id); for (int i = 7; i >= 0 && out[i] == ' '; i--) out[i] = 0; }
static const char *op_title(unsigned op)
{
    return op <= 3 ? "EXCHANGE" : op <= 5 ? "VISIT" : op <= 7 ? "BFF" : op == 0x10 ? "TEXT" : op == 0x11 ? "TEXT" : "SPECIAL";
}
static const char *stage_name(unsigned c)
{
    static const char *const S[] = { "", "BABY", "CHILD", "TEEN", "ADULT" };
    return c < 39 && fv8_characters[c].stage <= 4 ? S[fv8_characters[c].stage] : "";
}
/* the current menu: title, rows (n returned), chars[row] = character picture (0 none). A row with a picture has two
 * lines (name, then level / age). FS_KNOWN lists every known friend (no pages). */
int fl_ui_rows(char *title, size_t tn, char rows[][32], uint8_t *chars, int max, char *info, size_t in)
{
    fs_selector *s = &d.sel;
    int n = 0;
    if (info) info[0] = 0;
    memset(chars, 0, (size_t)max);
    snprintf(title, tn, "%s", op_title(s->op));
    switch (s->state) {
    case FS_ROOT:
        if (fs_kiosk(s->op)) { snprintf(rows[n++], 32, "VIRTUAL KIOSK"); }
        else { snprintf(rows[n++], 32, "SCAN NEW FRIEND"); snprintf(rows[n++], 32, "KNOWN FRIENDS"); }
        snprintf(rows[n++], 32, "CANCEL");
        if (info) snprintf(info, in, "%u OF 20", (unsigned)s->list.count);
        break;
    case FS_CANDIDATE: {
        char nm[9]; name_of(nm, &s->candidate.identity);
        snprintf(title, tn, "NEW FRIEND");
        chars[n] = s->candidate.character;
        snprintf(rows[n++], 32, "MEET %s\n%s %s", nm, stage_name(s->candidate.character), s->candidate.gender ? "GIRL" : "BOY");
        snprintf(rows[n++], 32, "SCAN AGAIN"); snprintf(rows[n++], 32, "CANCEL");
        break; }
    case FS_KNOWN:
        snprintf(title, tn, "KNOWN FRIENDS");
        for (unsigned j = 0; j < s->known_count && n < max - 1; j++) {
            const fv8_record *r = &s->list.row[s->known[j]];
            char nm[9]; name_of(nm, &r->identity);
            chars[n] = r->character;
            snprintf(rows[n++], 32, "%s\nFRIENDS %u/20", nm, (unsigned)r->interaction);
        }
        snprintf(rows[n++], 32, "BACK");
        break;
    case FS_FULL: snprintf(title, tn, "LIST FULL"); snprintf(rows[n++], 32, "BACK"); if (info) snprintf(info, in, "20 OF 20"); break;
    case FS_EMPTY: snprintf(title, tn, "NO FRIENDS"); snprintf(rows[n++], 32, "BACK"); break;
    default: break;
    }
    return n;
}
/* a row chosen: 0 = next menu, 1 = partner chosen (the link starts), -1 = error (fl_error) */
static int checked(void)
{
    if (!payload()) { snprintf(d.err, sizeof d.err, d.op == 2 || d.op == 3 ? "NO GIFT" : "FRIEND FILES"); return -1; }
    if (d.sel.new_peer) {
        fs_journal *next = &d.journal_work;
        if (!fs_journal_prepare(next, &d.disk.journal, &d.roster, &d.sel.candidate) || !fs_disk_commit(&d.disk, FL_DIR, next)) {
            snprintf(d.err, sizeof d.err, "FRIEND FILES"); return -1;
        }
    }
    char nm[9]; name_of(nm, &d.sel.candidate.identity);
    ESP_LOGI(TAG, "Friends link: partner %s (%s)", d.op == 0x30 ? "kiosk" : nm, d.sel.new_peer ? "new" : "known");
    go_command(false);
    return 1;
}
int fl_ui_choose(int row)
{
    fs_selector *s = &d.sel;
    if (s->state == FS_KNOWN) {                    /* (our list shows them all: no pages) */
        if (row >= 0 && row < s->known_count) {
            const fv8_record *r = &s->list.row[s->known[row]];
            s->candidate = (fv8_candidate){ .identity = r->identity, .character = r->character };
            s->new_peer = false; s->state = FS_CHECK;
            return checked();
        }
        fs_root(s); return 0;
    }
    if (!fs_choose(s, (unsigned)row)) return 0;
    if (s->state == FS_KIOSK) fs_choose(s, 0);    /* (VIRTUAL KIOSK connects at once: no second CONNECT step) */
    if (s->state == FS_ABORT) { go_command(true); return 1; }
    if (s->state == FS_CHECK) return checked();
    return 0;
}
/* C: one level back; true = the menu closed (link cancelled) */
bool fl_ui_back(void)
{
    fs_back(&d.sel);
    if (d.sel.state == FS_ABORT) { go_command(true); return true; }
    return false;
}

/* ---- ui task: the checkpoint (game state copied in FL_SAVE by the emulator task) ----------------------------- */
#define PEND_BYTES FP_TX_BYTES
static bool pend_path(char *out, const fv8_id *profile) { return fp_path(out, FL_DIR, profile, NULL, 0); }
/* stage the partner's change, bound to the CRC of the save about to be written */
static bool pend_write(const fp_state *next, uint32_t save_crc)
{
    char path[FS_PATH_CAP]; static EXT_RAM_BSS_ATTR uint8_t b[PEND_BYTES];
    if (!pend_path(path, &next->profile)) return false;
    memset(b, 0, sizeof b);
    memcpy(b, "FVP1", 4); fs_wr32(b + 4, 1); fs_wr32(b + 8, save_crc);
    if (!fp_pack(b + 12, next)) return false;
    fs_wr32(b + PEND_BYTES - 4, fv8_crc(b, PEND_BYTES - 4));
    char tmp[FS_PATH_CAP + 8]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!fp_write_bytes(tmp, b, sizeof b)) return false;
    unlink(path);
    return rename(tmp, path) == 0;
}
/* a staged change whose save is the one in use: apply it; any other: drop it (that save was never written) */
static bool apply_pending(const fv8_id *id, uint32_t save_crc)
{
    char path[FS_PATH_CAP]; static EXT_RAM_BSS_ATTR uint8_t b[PEND_BYTES];
    if (!pend_path(path, id)) return true;
    const int r = fp_read_bytes(path, b, sizeof b);
    if (r == 0) return true;
    bool ok = true;
    if (r == 1) {
        fv8_id peer; memcpy(&peer, b + 12 + 22, 10);
        static EXT_RAM_BSS_ATTR fp_state proposed;
        const bool good = !memcmp(b, "FVP1", 4) && fs_rd32(b + PEND_BYTES - 4) == fv8_crc(b, PEND_BYTES - 4)
                          && fp_unpack(&proposed, b + 12, FP_PACKED, id, &peer);
        if (good && fs_rd32(b + 8) == save_crc) { ok = fp_disk_commit(FL_DIR, &proposed); ESP_LOGI(TAG, "Friends link: partner change applied (%s)", ok ? "ok" : "FAILED"); }
        else ESP_LOGI(TAG, "Friends link: an unfinished partner change dropped (its save was not written)");
    }
    if (ok) unlink(path);
    return ok;
}
/* at game start (ui task, emulator not running yet): settle a link a power cut interrupted */
bool fl_recover(uint32_t save_crc)
{
    if (!d.on) return true;
    static EXT_RAM_BSS_ATTR fv8_list list; fv8_id id;
    if (!tn_friends_local_roster(&list, &id)) return true;      /* (no pet with a name yet) */
    mkdir("/sdcard/saves", 0777); mkdir(FL_DIR, 0777);
    const bool ok = apply_pending(&id, save_crc);
    static EXT_RAM_BSS_ATTR fs_disk dk; static EXT_RAM_BSS_ATTR fs_journal next;
    if (fs_disk_open(&dk, FL_DIR, &id) && fs_journal_reconcile(&next, &dk.journal, &list) && next.sequence != dk.journal.sequence)
        fs_disk_commit(&dk, FL_DIR, &next);                       /* (the journal follows the game's own friend list) */
    return ok;
}
/* FL_SAVE: write(crc) writes the save (main.c save_write_snap); returns false on an error (phase FL_ERROR) */
bool fl_ui_save(uint32_t save_crc, bool (*write)(void))
{
    bool ok = d.checkpoint_valid, staged = false;
    if (ok && d.applied && d.peer_open && fv8_find(&d.checkpoint_roster, &d.peer.state.peer) >= 0) {
        fp_state *next = &d.peer_work; *next = d.peer.state; bool changed = false;
        if (d.exchange.op) {
            changed = fp_commit_exchange(next, &d.exchange, d.after_count);
            if (!changed && d.after_count != d.exchange.before) ok = false;
        } else if (d.has_receipt) changed = fp_receive_message(next, d.receipt, next->seq);
        else if (d.married_native) changed = fp_marriage_complete(next, next->seq, true);
        if (ok && changed) { ok = pend_write(next, save_crc); staged = ok; }
    }
    if (ok) ok = write();
    if (ok && staged) ok = apply_pending(&d.checkpoint_profile, save_crc);
    if (ok && d.disk_ok && d.checkpoint_valid && fv8_equal(&d.checkpoint_profile, &d.disk.journal.meta.profile)) {
        fs_journal *next = &d.journal_work;
        ok = fs_journal_reconcile(next, &d.disk.journal, &d.checkpoint_roster) && fs_disk_commit(&d.disk, FL_DIR, next);
    }
    ESP_LOGI(TAG, "Friends link: game saved after the link (operation %02x): %s", d.op, ok ? "ok" : "FAILED");
    if (!ok) snprintf(d.err, sizeof d.err, "SAVING");
    d.phase = ok ? FL_IDLE : FL_ERROR;
    return ok;
}
