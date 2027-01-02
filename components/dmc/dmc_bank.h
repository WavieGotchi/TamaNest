// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "dmc.h"
#ifdef __cplusplus
extern "C" {
#endif

// Immutable edition numbers, independent of SD paths, display names or order in the launcher.
// Preserve the non-retail Ver.1 variant as ID 18 in existing saves.
enum { DB_MOD = 18, DB_PENC8 = 19, DB_PENC9 = 20, DB_20TH = 21, DB_EDITIONS = DB_20TH, DB_20_COUNT = 147, DB_WORDS = 23, DB_SIDE = 48, DB_PIXELS = 48*48, DB_EMPTY = 65535 };
typedef struct {
    uint8_t edition, count;
    uint16_t words[DB_WORDS]; // complete native backup record only, species first
} DbPet;
typedef struct {
    DbPet backup;
    uint64_t album[3], observed[3];
    uint8_t slot;
    bool readable, ready, has_album;
} DbInfo;
typedef struct { uint16_t frame[2][DB_PIXELS]; } DbArt;

const char *dmc_bank_name(unsigned edition);
unsigned dmc_bank_count(unsigned edition);
bool dmc_bank_valid(const DbPet *pet);
// Only call with the worker stopped. Portraits come from the ROM's sprite index.
DbInfo dmc_bank_info(Dmc *d);
bool dmc_bank_art(Dmc *d, unsigned species, DbArt *art);
bool dmc_bank_select20(Dmc *d,unsigned slot);
uint64_t dmc_bank_seen(const Dmc *d,unsigned part);
void dmc_bank_ack(Dmc *d);
// Prepare in the existing checkpoint scratch space. Never touch the live guest before commit.
size_t dmc_bank_size(void);
size_t dmc_bank_size20(void);
size_t dmc_bank_image_size(const void *image);
const void *dmc_bank_prepare(Dmc *d, const DbPet *pet, bool to_rom);
// Replace an occupied backup in one snapshot. Both records are required.
const void *dmc_bank_prepare_swap(Dmc *d, const DbPet *outgoing, const DbPet *incoming);
bool dmc_bank_apply(Dmc *d, const void *prepared);
#ifdef __cplusplus
}
#endif
