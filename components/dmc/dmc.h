// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct Dmc Dmc;
typedef enum {
    DMC_OK, DMC_NOMEM, DMC_BIOS, DMC_IMAGE, DMC_IO, DMC_BAD_SAVE, DMC_CORE
} DmcResult;
enum { DMC_WIDTH=96, DMC_HEIGHT=96, DMC_PITCH=128, DMC_LCD_TOP=18 };
/* TamaNest 2026-12-22: the legacy Ver.1 mod starts like Ver.1; the launcher passes this fingerprint for it
 * (its 64 KiB block 0x1a hashes to DMC_MOD_BLOCK1A). */
enum { DMC_FP_V1 = 0xc0f1c9a2u, DMC_FP_MOD = 0xd6c00006u, DMC_MOD_BLOCK1A = 0xbfbd2e71u };
enum { DMC_FP_V6 = DMC_FP_MOD, DMC_V6_BLOCK1A = DMC_MOD_BLOCK1A };   /* (TamaNest: the names used in main.c; listed as DMC VER.6) */
/* FNV-1a of the first 64 KiB provided by the launcher's ROM index. */
/* Stable edition IDs. Older ROM indexes may contain aliases instead. */
enum { DMC_FP_20TH = 0x9a2854ecu, DMC_FP_20TH_JP1 = 0x9568ef59u };
/* Pass this window of an 8 MiB cartridge. Returns zero on an ambiguous
 * or unknown layout. The caller need not compute any ROM digest. */
enum { DMC_LAYOUT_OFFSET=0xA00, DMC_LAYOUT_SIZE=4096 };
uint32_t dmc_identify(const uint8_t *window, size_t size);
const char *dmc_title(uint32_t fingerprint);
/* (TamaNest 2026-12-29) false for a cartridge with its own roster (Ver. REVIVAL): no Digimon Bank */
bool dmc_bank_supported(const Dmc *d);
/* True for the Pendulum Color cartridges using mask ROM 231024A. */
bool dmc_is_penc(uint32_t fingerprint);
/* Only the emulation worker can sample the live cartridge input state. */
typedef enum { DMC_KEYS_GAME, DMC_KEYS_DEBUG, DMC_KEYS_IDLE } DmcKeyMode;
DmcKeyMode dmc_key_mode(const Dmc *d);
bool dmc_debug_screen(const Dmc *d);
/* Microseconds to native HH:MM:00, or zero outside verified sleep. */
uint32_t dmc_next_minute_us(Dmc *d);
/* Read the live day phase only on a stable home/clock page or in
 * verified standby. No writes to the timer wheel or the saved state. */
bool dmc_clock_sample(Dmc *d, int64_t *local_us);
/* Set HH:MM:SS at a safe point. Seconds since local midnight. */
bool dmc_sync_clock(Dmc *d, uint32_t seconds);
typedef struct { bool valid; uint8_t food, strength; } DmcMeters;
DmcMeters dmc_meters(const Dmc *d);
/* Read only the pet layer. 48x48 storage, packed to w*h on success. */
bool dmc_pet(Dmc *d, uint16_t *pixels, uint16_t key, uint8_t *w, uint8_t *h);
/* TamaNest 2026-12-22: whether the last dmc_pet picture was drawn mirrored (the game flips the sprite to turn it). */
bool dmc_pet_flipped(const Dmc *d);
/* TamaNest 2026-12-30 (EZGROW): minutes until the next evolution / hatching (-1: none waiting or no pet);
 * dmc_grow_now sets it to 1 minute (the cartridge then runs its own evolution check). */
int32_t dmc_grow_minutes(const Dmc *d);
bool dmc_grow_now(Dmc *d);                 /* (also ages the pet by the skipped minutes; offsets per cartridge: grow_at in dmc.cpp) */
int32_t dmc_grow_age_after(const Dmc *d);  /* the age (status page) after GROW NOW, -1 = nothing waiting */
/* TamaNest 2026-12-30: EZCARE / EZMISTAKE. dmc_mistakes: the care mistakes in the current growth stage (-1 = no pet);
 * dmc_care: hunger and strength full, running calls cancelled, a sick pet cured as the game's medicine does it (bit 0 =
 * meters were low, bit 1 = was sick; -1 = no pet). Call while the game is paused. */
int32_t dmc_mistakes(const Dmc *d);
bool dmc_set_mistakes(Dmc *d, unsigned v);
int dmc_care(Dmc *d);
/* PINK POOP: recolour the cartridge's poop pictures pink (on) or put them back (off). 1 = done, 0 = not for this cartridge
 * (unknown, patched, or its pictures are not held in memory). */
int dmc_pink_poop(Dmc *d, int mode);   /* 0 normal, 1 pink, 2 rainbow (TamaNest 2026-12-31) */
int dmc_poop_where(const Dmc *d, uint32_t *at);   /* (TamaNest) where the poop pictures were found, up to 4; returns how many */
int32_t dmc_clock_seconds(const Dmc *d);
const uint8_t *dmc_rom_block(const Dmc *d, unsigned i);   // TamaNest 2026-12-22: cartridge block i (64 KiB) if held in memory, else NULL   // TamaNest 2026-12-22: the game's time of day in seconds, -1 if not valid
bool dmc_motion_listening(const Dmc *d);
/* Read-only state of the physical contact debounce and native volume. */
typedef struct { uint16_t timer_ms, volume; } DmcPendulumState;
DmcPendulumState dmc_pendulum_state(const Dmc *d);
enum { DMC_SHAKE=8 }; // bit 3 drives the separate PenC pendulum contact
enum { DMC_SETTINGS=16 }; // one-shot request for the cartridge's own C menu
/* Separate discovery groups for the on-cartridge protocols. The
 * service is selected by the guest, including on PenC and Xros Wars. */
enum { DMC_PORT_OFF=0, DMC_PORT_COLOR='D', DMC_PORT_PEN='P', DMC_PORT_XROS='W', DMC_PORT_JOGRES='J',
       DMC_PORT_SINGLE='5', DMC_PORT_TAG='6', DMC_PORT_OTHER='7', DMC_PORT_COPY='8',
       DMC_PORT_D3='3', DMC_PORT_ARK='A', DMC_PORT_25='V', DMC_PACKET=16 };
static inline bool dmc_word_port(uint8_t mode) { return mode>=DMC_PORT_SINGLE && mode<=DMC_PORT_COPY; }
typedef struct { uint8_t service; bool driving, ready; } DmcPins;
DmcPins dmc_pins(const Dmc *d);
/* Exclusive access between dc_pause and resume. Reuse the existing
 * scratch checkpoint, never a file on the user's card. */
bool dmc_online_checkpoint(Dmc *d,bool undo);
bool dmc_contact_read(const Dmc *d, uint8_t service, uint8_t bytes[DMC_PACKET]);
bool dmc_contact_write(Dmc *d, uint8_t service, const uint8_t bytes[DMC_PACKET]);
bool dmc_header(uint32_t first_word, size_t size);
bool dmc_color20(const Dmc *d);
bool dmc_native_c(const Dmc *d);
bool dmc_export20(const Dmc *d,const char *path);
/* Optional retail patch diagnostic on a paused cartridge. Never used for loading. */
bool dmc_modified(const Dmc *d);
DmcResult dmc_open(Dmc **out, const char *image, const char *bios,
                   uint32_t fingerprint, void *(*allocate)(size_t), void (*release)(void *));
void dmc_close(Dmc *d);
/* A/B/C use bits 0/1/2, 1 = down. Call even with panel off. */
bool dmc_step(Dmc *d, uint32_t elapsed_us, uint8_t keys);
/* Audio events live on the output queue only. Bits 0..15 are Hz, zero is silence. */
enum { DMC_TONE_PENC = 1u << 16, DMC_TONE_SOFT = 1u << 17 };
typedef void (*DmcToneSink)(uint64_t ns, uint32_t voice);
bool dmc_step_audio(Dmc *d, uint32_t us, uint8_t keys, uint64_t origin_ns, DmcToneSink emit);
uint32_t dmc_voice(const Dmc *d);
const uint16_t *dmc_screen(const Dmc *d);
bool dmc_screen_on(const Dmc *d);
bool dmc_take_dirty(Dmc *d);
/* Physical ST7735 tile rows with pending changes. Visible Y starts at line 18. */
uint8_t dmc_take_rows(Dmc *d);
uint32_t dmc_note(const Dmc *d);
uint32_t dmc_pc(const Dmc *d);
uint32_t dmc_pages(const Dmc *d);
DmcResult dmc_save(Dmc *d, const char *path);
DmcResult dmc_resume(Dmc *d, const char *path);
void dmc_restart(Dmc *d); /* guest reset, keep guest SPI data */
#ifdef __cplusplus
}
#endif
