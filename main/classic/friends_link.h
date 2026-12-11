/* Friends local link (after Rurounik's Friends V8): see friends_link.c */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

enum { FL_IDLE, FL_SELECT, FL_COMMAND, FL_RUN, FL_SAVE, FL_ERROR };

/* emulator task */
void fl_cpu_start(const uint8_t *rom, size_t size, bool unlimited);   /* Friends started (core ready) */
void fl_cpu_stop(void);
bool fl_set_unlimited(bool unlimited);                  /* the game's daily bump limit off / back on */
bool fl_cpu_service(uint64_t cycles, bool (*snap)(void)); /* per run piece; true = hold the game still */

/* either task */
bool fl_on(void);
int fl_phase(void);
bool fl_busy(void);                                     /* a link is on (no saves, no quick menu) */
uint32_t fl_seed(void);
const char *fl_error(void);

/* ui task */
int fl_ui_begin(void);                                  /* FL_SELECT: 0 = show the menu, 1 = handled (Text), -1 = error */
int fl_ui_rows(char *title, size_t tn, char rows[][32], uint8_t *chars, int max, char *info, size_t in);
bool fl_char_size(unsigned c, int *w, int *h);              /* character pictures, read from the player's ROM */
int fl_char_pixel(unsigned c, int x, int y);                 /* 0 lightest .. 3 darkest, -1 outside */
int fl_ui_choose(int row);                              /* 0 = next menu, 1 = done (link starts or cancelled), -1 = error */
bool fl_ui_back(void);                                  /* C; true = the menu closed (cancelled) */
void fl_ui_cancel(void);
bool fl_ui_save(uint32_t save_crc, bool (*write)(void));/* FL_SAVE: write the game's save and the partner files */
bool fl_recover(uint32_t save_crc);                     /* at game start, after the save is loaded */
